// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Core/PGXBuildPlanGenerator.h"
#include "Core/PGXScaffoldPathUtils.h"
#include "Templates/PGXBuiltInTemplates.h"
#include "PGXScaffoldEditor.h"
#include "Logging/PGXLogMacros.h"
#include "Misc/Paths.h"

namespace
{
int32 GetActionTypeSortRank(const EPGXScaffoldActionType Type)
{
	switch (Type)
	{
	case EPGXScaffoldActionType::CreateFolder:    return 0;
	case EPGXScaffoldActionType::CreateDataAsset: return 1;
	case EPGXScaffoldActionType::CreateBlueprint: return 2;
	default:                                      return 3;
	}
}
} // namespace

FPGXScaffoldBuildPlan FPGXBuildPlanGenerator::Generate(
	const TArray<FPGXScaffoldTemplateItem>& Items,
	const TMap<FString, FString>& Variables,
	const FString& ContentDir,
	FName TemplateId)
{
	FPGXScaffoldBuildPlan Plan;
	Plan.TemplateId = TemplateId;
	Plan.Variables = Variables;

	if (Items.IsEmpty())
	{
		return Plan;
	}

	if (ContentDir.TrimStartAndEnd().IsEmpty())
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: ContentDir is empty; aborting plan generation"));
		return Plan;
	}

	const int32 NumItems = Items.Num();
	TMap<FName, int32> IdToIndex;
	TArray<FString> CleanRelativePaths;
	TArray<FString> NormalizedAbsPaths;
	CleanRelativePaths.SetNum(NumItems);
	NormalizedAbsPaths.SetNum(NumItems);

	// 1. Validate unique ItemIds, resolve paths safely via FPGXEditorPathGuard
	for (int32 Index = 0; Index < NumItems; ++Index)
	{
		const FPGXScaffoldTemplateItem& Item = Items[Index];
		if (!Item.ItemId.IsNone())
		{
			if (IdToIndex.Contains(Item.ItemId))
			{
				PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Duplicate ItemId '%s'; aborting plan generation"),
					*Item.ItemId.ToString());
				return Plan;
			}
			IdToIndex.Add(Item.ItemId, Index);
		}

		const FString ResolvedRel = ResolveVariables(Item.RelativePath, Variables);
		FString CleanRel;
		FString PathError;
		if (!PGX::Scaffold::PathUtils::TryValidateAndNormalizeSubPath(ResolvedRel, CleanRel, &PathError))
		{
			PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Unsafe relative path '%s' for item '%s': %s"),
				*ResolvedRel, *Item.ItemId.ToString(), *PathError);
			return Plan;
		}

		FString NormalizedAbs;
		FString PackageFolder;
		FString AssetName;
		FString LongPackageName;
		const FString CandidateAbs = FPaths::Combine(ContentDir, CleanRel);
		if (!PGX::Scaffold::PathUtils::TryConvertToSafeContentPackage(
			CandidateAbs, ContentDir, NormalizedAbs, PackageFolder, AssetName, LongPackageName, &PathError))
		{
			PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Output path escaped content root for item '%s': %s"),
				*Item.ItemId.ToString(), *PathError);
			return Plan;
		}

		CleanRelativePaths[Index] = MoveTemp(CleanRel);
		NormalizedAbsPaths[Index] = MoveTemp(NormalizedAbs);
	}

	// 2. Build dependency DAG (ParentItemId, DependsOn, and folder prefix ancestors)
	TArray<TSet<int32>> Adjacency;
	Adjacency.SetNum(NumItems);
	TArray<int32> InDegree;
	InDegree.Init(0, NumItems);

	auto AddEdge = [&](int32 FromIdx, int32 ToIdx)
	{
		if (FromIdx == ToIdx)
		{
			return;
		}
		if (!Adjacency[FromIdx].Contains(ToIdx))
		{
			Adjacency[FromIdx].Add(ToIdx);
			++InDegree[ToIdx];
		}
	};

	for (int32 Index = 0; Index < NumItems; ++Index)
	{
		const FPGXScaffoldTemplateItem& Item = Items[Index];

		if (!Item.ParentItemId.IsNone())
		{
			if (const int32* ParentIdx = IdToIndex.Find(Item.ParentItemId))
			{
				if (*ParentIdx == Index)
				{
					PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Self-parent cycle on item '%s'"),
						*Item.ItemId.ToString());
					return Plan;
				}
				AddEdge(*ParentIdx, Index);
			}
		}

		for (const FName& DepId : Item.DependsOn)
		{
			if (DepId.IsNone())
			{
				continue;
			}
			const int32* DepIdx = IdToIndex.Find(DepId);
			if (!DepIdx)
			{
				PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Item '%s' depends on missing item '%s'"),
					*Item.ItemId.ToString(), *DepId.ToString());
				return Plan;
			}
			if (*DepIdx == Index)
			{
				PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Self-dependency cycle on item '%s'"),
					*Item.ItemId.ToString());
				return Plan;
			}
			AddEdge(*DepIdx, Index);
		}
	}

	// Path-prefix edges: folder U must precede any child path V under U/
	for (int32 U = 0; U < NumItems; ++U)
	{
		if (Items[U].ActionType != EPGXScaffoldActionType::CreateFolder)
		{
			continue;
		}
		const FString Prefix = CleanRelativePaths[U] + TEXT("/");
		for (int32 V = 0; V < NumItems; ++V)
		{
			if (U != V && CleanRelativePaths[V].StartsWith(Prefix, ESearchCase::IgnoreCase))
			{
				AddEdge(U, V);
			}
		}
	}

	// 3. Kahn topological sort with deterministic priority (ActionTypeRank, ExecutionOrder, OriginalIndex)
	TArray<int32> ReadyQueue;
	ReadyQueue.Reserve(NumItems);
	for (int32 Index = 0; Index < NumItems; ++Index)
	{
		if (InDegree[Index] == 0)
		{
			ReadyQueue.Add(Index);
		}
	}

	TArray<int32> SortedIndices;
	SortedIndices.Reserve(NumItems);

	while (ReadyQueue.Num() > 0)
	{
		int32 BestSlot = 0;
		for (int32 Slot = 1; Slot < ReadyQueue.Num(); ++Slot)
		{
			const int32 CandidateIdx = ReadyQueue[Slot];
			const int32 CurrentBestIdx = ReadyQueue[BestSlot];

			const int32 CandRank = GetActionTypeSortRank(Items[CandidateIdx].ActionType);
			const int32 BestRank = GetActionTypeSortRank(Items[CurrentBestIdx].ActionType);
			const bool bBetter =
				(CandRank != BestRank) ? (CandRank < BestRank) :
				(Items[CandidateIdx].ExecutionOrder != Items[CurrentBestIdx].ExecutionOrder) ? (Items[CandidateIdx].ExecutionOrder < Items[CurrentBestIdx].ExecutionOrder) :
				(CandidateIdx < CurrentBestIdx);

			if (bBetter)
			{
				BestSlot = Slot;
			}
		}

		const int32 ChosenIdx = ReadyQueue[BestSlot];
		ReadyQueue.RemoveAtSwap(BestSlot);
		SortedIndices.Add(ChosenIdx);

		for (const int32 Neighbor : Adjacency[ChosenIdx])
		{
			--InDegree[Neighbor];
			if (InDegree[Neighbor] == 0)
			{
				ReadyQueue.Add(Neighbor);
			}
		}
	}

	if (SortedIndices.Num() != NumItems)
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Dependency cycle detected in scaffold items; aborting plan generation"));
		return Plan;
	}

	// 4. Emit sorted steps
	int32 FoldersCount = 0;
	int32 DataAssetsCount = 0;
	int32 BlueprintsCount = 0;

	for (int32 StepIdx = 0; StepIdx < SortedIndices.Num(); ++StepIdx)
	{
		const FPGXScaffoldTemplateItem& Item = Items[SortedIndices[StepIdx]];

		FPGXScaffoldPlanStep Step;
		Step.StepIndex = StepIdx;
		Step.ItemId = Item.ItemId;
		Step.ActionType = Item.ActionType;
		Step.AbsolutePath = NormalizedAbsPaths[SortedIndices[StepIdx]];

		const FString RawDisplay = Item.DisplayName.ToString();
		Step.DisplayName = RawDisplay.Contains(TEXT("{"))
			? FText::FromString(ResolveVariables(RawDisplay, Variables))
			: Item.DisplayName;

		FName EffectiveAssetClass = Item.AssetClassName;
		FPGXBuiltInTemplates::ResolveTemplateItemAssetClass(TemplateId, Item.ItemId, Variables, EffectiveAssetClass);
		Step.AssetClassName = EffectiveAssetClass;

		Step.ParentClassPath = Item.ParentClassPath.Contains(TEXT("{"))
			? ResolveVariables(Item.ParentClassPath, Variables)
			: Item.ParentClassPath;

		Plan.Steps.Add(MoveTemp(Step));

		switch (Item.ActionType)
		{
		case EPGXScaffoldActionType::CreateFolder:    ++FoldersCount; break;
		case EPGXScaffoldActionType::CreateDataAsset: ++DataAssetsCount; break;
		case EPGXScaffoldActionType::CreateBlueprint: ++BlueprintsCount; break;
		default: break;
		}
	}

	PGX_LOG_INFO(LogPGXScaffold, TEXT("FPGXBuildPlanGenerator: Generated plan '%s' — %d steps (%d folders, %d DAs, %d BPs)"),
		*Plan.PlanId.ToString(), Plan.Steps.Num(), FoldersCount, DataAssetsCount, BlueprintsCount);

	return Plan;
}

FString FPGXBuildPlanGenerator::ResolveVariables(const FString& Path, const TMap<FString, FString>& Variables)
{
	return PGX::Scaffold::PathUtils::ResolveVariablesSinglePass(Path, Variables);
}

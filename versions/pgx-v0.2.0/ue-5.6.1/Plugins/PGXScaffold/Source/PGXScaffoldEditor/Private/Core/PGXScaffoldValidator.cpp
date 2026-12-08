// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Core/PGXScaffoldValidator.h"
#include "Core/PGXScaffoldPathUtils.h"
#include "Templates/PGXBuiltInTemplates.h"
#include "PGXScaffoldEditor.h"
#include "Logging/PGXLogMacros.h"
#include "Engine/DataAsset.h"
#include "HAL/FileManager.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"

#define LOCTEXT_NAMESPACE "PGXScaffoldValidator"

namespace
{
UClass* TryResolveScaffoldClassForValidation(const FString& ClassIdentifier)
{
	FString Cleaned = ClassIdentifier.TrimStartAndEnd();
	if (Cleaned.IsEmpty() || Cleaned == TEXT("None"))
	{
		return nullptr;
	}

	if (Cleaned.StartsWith(TEXT("/Script/")))
	{
		if (UClass* Found = FindObject<UClass>(nullptr, *Cleaned))
		{
			return Found;
		}
		return LoadObject<UClass>(nullptr, *Cleaned);
	}

	if (Cleaned.Len() > 1 && (Cleaned[0] == TEXT('U') || Cleaned[0] == TEXT('A')))
	{
		Cleaned.RightChopInline(1);
	}

	return FindFirstObject<UClass>(*Cleaned, EFindFirstObjectOptions::ExactClass | EFindFirstObjectOptions::NativeFirst);
}
} // namespace

TArray<FPGXScaffoldValidationResult> FPGXScaffoldValidator::Validate(
	const TArray<FPGXScaffoldTemplateItem>& Items,
	const TMap<FString, FString>& Variables,
	const FPGXScaffoldProjectInfo& ProjectInfo,
	FName TemplateId)
{
	TArray<FPGXScaffoldValidationResult> Results;
	bHasErrors = false;

	if (Items.IsEmpty())
	{
		FPGXScaffoldValidationResult EmptyErr;
		EmptyErr.Severity = EPGXScaffoldSeverity::Error;
		EmptyErr.Message = LOCTEXT("NoItemsSelected", "No scaffold items selected.");
		EmptyErr.Suggestion = LOCTEXT("NoItemsSelectedSuggestion", "Select at least one item in the template tree before validating.");
		Results.Add(EmptyErr);
		bHasErrors = true;
		return Results;
	}

	ValidateVariables(Items, Variables, Results);
	ValidatePaths(Items, Variables, ProjectInfo, TemplateId, Results);
	ValidateDuplicates(Items, Variables, Results);
	ValidateDependencies(Items, Results);

	// EN: Check if any result is Error or Fatal
	// ES: Verificar si algun resultado es Error o Fatal
	for (const auto& R : Results)
	{
		if (R.Severity == EPGXScaffoldSeverity::Error || R.Severity == EPGXScaffoldSeverity::Fatal)
		{
			bHasErrors = true;
			break;
		}
	}

	if (Results.Num() == 0)
	{
		FPGXScaffoldValidationResult Ok;
		Ok.Severity = EPGXScaffoldSeverity::Info;
		Ok.Message = LOCTEXT("ValidationPassed", "All checks passed. Ready to generate plan.");
		Results.Add(Ok);
	}

	PGX_LOG_INFO(LogPGXScaffold, TEXT("FPGXScaffoldValidator: Validation complete — %d findings, HasErrors=%s"),
		Results.Num(), bHasErrors ? TEXT("true") : TEXT("false"));

	return Results;
}

void FPGXScaffoldValidator::ValidateVariables(
	const TArray<FPGXScaffoldTemplateItem>& Items,
	const TMap<FString, FString>& Variables,
	TArray<FPGXScaffoldValidationResult>& OutResults)
{
	// EN: Inspect {Variable} placeholders across paths, display names, and class paths
	// ES: Inspeccionar marcadores {Variable} en rutas, nombres y rutas de clase
	TArray<FString> RequiredVars;
	for (const auto& Item : Items)
	{
		auto InspectString = [&](const FString& Text, const TCHAR* FieldLabel)
		{
			FString SyntaxError;
			if (!PGX::Scaffold::PathUtils::InspectTemplateVariables(Text, RequiredVars, SyntaxError))
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Error;
				R.ItemId = Item.ItemId;
				R.Message = FText::Format(
					LOCTEXT("MalformedVarSyntax", "Malformed variable syntax in {0} for '{1}': {2}"),
					FText::FromString(FieldLabel), FText::FromName(Item.ItemId), FText::FromString(SyntaxError));
				R.Suggestion = LOCTEXT("MalformedVarSuggestion", "Ensure placeholders use well-formed {VarName} syntax.");
				OutResults.Add(R);
			}
		};

		InspectString(Item.RelativePath, TEXT("RelativePath"));
		InspectString(Item.DisplayName.ToString(), TEXT("DisplayName"));
		InspectString(Item.ParentClassPath, TEXT("ParentClassPath"));
	}

	for (const FString& VarName : RequiredVars)
	{
		const FString* ExactValue = nullptr;
		for (const TPair<FString, FString>& Pair : Variables)
		{
			if (Pair.Key.Equals(VarName, ESearchCase::CaseSensitive))
			{
				ExactValue = &Pair.Value;
				break;
			}
		}

		if (!ExactValue || ExactValue->TrimStartAndEnd().IsEmpty())
		{
			FPGXScaffoldValidationResult R;
			R.Severity = EPGXScaffoldSeverity::Error;
			R.Message = FText::Format(LOCTEXT("VarMissing", "Variable '{0}' is required but empty"),
				FText::FromString(VarName));
			R.Suggestion = FText::Format(LOCTEXT("VarMissingSuggestion", "Enter a non-empty value for '{0}' in the configuration panel"),
				FText::FromString(VarName));
			OutResults.Add(R);
		}
	}
}

void FPGXScaffoldValidator::ValidatePaths(
	const TArray<FPGXScaffoldTemplateItem>& Items,
	const TMap<FString, FString>& Variables,
	const FPGXScaffoldProjectInfo& ProjectInfo,
	FName TemplateId,
	TArray<FPGXScaffoldValidationResult>& OutResults)
{
	if (ProjectInfo.ContentDir.TrimStartAndEnd().IsEmpty())
	{
		FPGXScaffoldValidationResult R;
		R.Severity = EPGXScaffoldSeverity::Error;
		R.Message = LOCTEXT("MissingContentDir", "Project ContentDir is empty.");
		OutResults.Add(R);
		return;
	}

	for (const auto& Item : Items)
	{
		const FString ResolvedPath = ResolveVariables(Item.RelativePath, Variables);

		FString CleanRel;
		FString PathErr;
		if (!PGX::Scaffold::PathUtils::TryValidateAndNormalizeSubPath(ResolvedPath, CleanRel, &PathErr))
		{
			FPGXScaffoldValidationResult R;
			R.Severity = EPGXScaffoldSeverity::Error;
			R.ItemId = Item.ItemId;
			R.Message = FText::Format(LOCTEXT("InvalidSubPath", "Invalid scaffold path '{0}' for '{1}': {2}"),
				FText::FromString(ResolvedPath), FText::FromName(Item.ItemId), FText::FromString(PathErr));
			R.Suggestion = LOCTEXT("InvalidSubPathSuggestion", "Use only valid Content-relative alphanumeric/underscore folder and asset segments without spaces, dots, or traversal.");
			OutResults.Add(R);
			continue;
		}

		FString NormAbsPath;
		FString PkgFolder;
		FString AssetName;
		FString LongPkgName;
		const FString CandidateAbs = FPaths::Combine(ProjectInfo.ContentDir, CleanRel);
		if (!PGX::Scaffold::PathUtils::TryConvertToSafeContentPackage(
			CandidateAbs, ProjectInfo.ContentDir, NormAbsPath, PkgFolder, AssetName, LongPkgName, &PathErr))
		{
			FPGXScaffoldValidationResult R;
			R.Severity = EPGXScaffoldSeverity::Error;
			R.ItemId = Item.ItemId;
			R.Message = FText::Format(LOCTEXT("UnsafeTargetPath", "Unsafe target path '{0}' for '{1}': {2}"),
				FText::FromString(ResolvedPath), FText::FromName(Item.ItemId), FText::FromString(PathErr));
			R.Suggestion = LOCTEXT("UnsafeTargetPathSuggestion", "Ensure target remains strictly inside ProjectContentDir.");
			OutResults.Add(R);
			continue;
		}

		// EN: Check idempotent existing folder / asset state
		// ES: Verificar estado existente idempotente de carpeta / asset
		if (Item.ActionType == EPGXScaffoldActionType::CreateFolder)
		{
			if (IFileManager::Get().DirectoryExists(*NormAbsPath))
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Info;
				R.ItemId = Item.ItemId;
				R.Message = FText::Format(LOCTEXT("FolderExists", "Folder already exists: {0} (will be skipped)"),
					FText::FromString(CleanRel));
				OutResults.Add(R);
			}
		}
		else if (Item.ActionType == EPGXScaffoldActionType::CreateDataAsset)
		{
			FName EffectiveClass = Item.AssetClassName;
			FPGXBuiltInTemplates::ResolveTemplateItemAssetClass(TemplateId, Item.ItemId, Variables, EffectiveClass);

			UClass* AssetClass = TryResolveScaffoldClassForValidation(EffectiveClass.ToString());
			if (!AssetClass || AssetClass->HasAnyClassFlags(CLASS_Abstract) || !AssetClass->IsChildOf(UDataAsset::StaticClass()))
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Error;
				R.ItemId = Item.ItemId;
				R.Message = FText::Format(LOCTEXT("InvalidDataAssetClass", "DataAsset class '{0}' for '{1}' could not be resolved to a concrete UDataAsset subclass"),
					FText::FromName(EffectiveClass), FText::FromName(Item.ItemId));
				R.Suggestion = LOCTEXT("InvalidDataAssetClassSuggestion", "Verify the owning PGX module is loaded and the /Script/Module.Class path is valid.");
				OutResults.Add(R);
			}

			const bool bExistsInInfo = ProjectInfo.ExistingAssets.ContainsByPredicate([&CleanRel](const FString& ExistingRel)
			{
				return PGX::Scaffold::PathUtils::NormalizeRelativeAssetKey(ExistingRel).Equals(CleanRel, ESearchCase::IgnoreCase);
			});
			const bool bExistsOnDisk = IFileManager::Get().FileExists(*(NormAbsPath + TEXT(".uasset")));

			if (bExistsInInfo || bExistsOnDisk)
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Warning;
				R.ItemId = Item.ItemId;
				R.Message = FText::Format(LOCTEXT("AssetExists", "Asset '{0}' already exists (will be skipped)"),
					FText::FromString(CleanRel));
				OutResults.Add(R);
			}
		}
		else if (Item.ActionType == EPGXScaffoldActionType::CreateBlueprint)
		{
			const FString ResolvedParent = Item.ParentClassPath.Contains(TEXT("{"))
				? ResolveVariables(Item.ParentClassPath, Variables)
				: Item.ParentClassPath;

			UClass* ParentClass = TryResolveScaffoldClassForValidation(ResolvedParent);
			if (!ParentClass || !FKismetEditorUtilities::CanCreateBlueprintOfClass(ParentClass))
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Error;
				R.ItemId = Item.ItemId;
				R.Message = FText::Format(LOCTEXT("InvalidBPParentClass", "Blueprint parent class '{0}' for '{1}' is invalid or cannot be subclassed as a Blueprint"),
					FText::FromString(ResolvedParent), FText::FromName(Item.ItemId));
				R.Suggestion = LOCTEXT("InvalidBPParentClassSuggestion", "Provide a valid Blueprintable /Script/Module.Class parent path.");
				OutResults.Add(R);
			}

			const bool bExistsInInfo = ProjectInfo.ExistingAssets.ContainsByPredicate([&CleanRel](const FString& ExistingRel)
			{
				return PGX::Scaffold::PathUtils::NormalizeRelativeAssetKey(ExistingRel).Equals(CleanRel, ESearchCase::IgnoreCase);
			});
			const bool bExistsOnDisk = IFileManager::Get().FileExists(*(NormAbsPath + TEXT(".uasset")));

			if (bExistsInInfo || bExistsOnDisk)
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Warning;
				R.ItemId = Item.ItemId;
				R.Message = FText::Format(LOCTEXT("AssetExists", "Asset '{0}' already exists (will be skipped)"),
					FText::FromString(CleanRel));
				OutResults.Add(R);
			}
		}
	}
}

void FPGXScaffoldValidator::ValidateDuplicates(
	const TArray<FPGXScaffoldTemplateItem>& Items,
	const TMap<FString, FString>& Variables,
	TArray<FPGXScaffoldValidationResult>& OutResults)
{
	// EN: Check duplicate ItemIds and normalized duplicate paths within selection
	// ES: Verificar ItemIds duplicados y rutas normalizadas duplicadas en la seleccion
	TMap<FName, int32> IdCounts;
	TMap<FString, int32> PathCounts;
	TMap<FString, FString> DisplaySamples;

	for (const auto& Item : Items)
	{
		if (!Item.ItemId.IsNone())
		{
			IdCounts.FindOrAdd(Item.ItemId, 0)++;
		}

		const FString Resolved = ResolveVariables(Item.RelativePath, Variables);
		const FString Normalized = PGX::Scaffold::PathUtils::NormalizeRelativeAssetKey(Resolved).ToLower();
		if (!Normalized.IsEmpty())
		{
			PathCounts.FindOrAdd(Normalized, 0)++;
			if (!DisplaySamples.Contains(Normalized))
			{
				DisplaySamples.Add(Normalized, Resolved);
			}
		}
	}

	for (const auto& Pair : IdCounts)
	{
		if (Pair.Value > 1)
		{
			FPGXScaffoldValidationResult R;
			R.Severity = EPGXScaffoldSeverity::Error;
			R.ItemId = Pair.Key;
			R.Message = FText::Format(LOCTEXT("DuplicateItemId", "Duplicate ItemId in template selection: {0} ({1} occurrences)"),
				FText::FromName(Pair.Key), FText::AsNumber(Pair.Value));
			OutResults.Add(R);
		}
	}

	for (const auto& Pair : PathCounts)
	{
		if (Pair.Value > 1)
		{
			const FString& Sample = DisplaySamples.Contains(Pair.Key) ? DisplaySamples[Pair.Key] : Pair.Key;
			FPGXScaffoldValidationResult R;
			R.Severity = EPGXScaffoldSeverity::Error;
			R.Message = FText::Format(LOCTEXT("DuplicatePath", "Duplicate path in template: {0} ({1} occurrences)"),
				FText::FromString(Sample), FText::AsNumber(Pair.Value));
			OutResults.Add(R);
		}
	}
}

void FPGXScaffoldValidator::ValidateDependencies(
	const TArray<FPGXScaffoldTemplateItem>& Items,
	TArray<FPGXScaffoldValidationResult>& OutResults)
{
	// EN: Build set of selected ItemIds and adjacency list for cycle checks
	// ES: Construir set de ItemIds seleccionados y adyacencia para deteccion de ciclos
	TMap<FName, int32> SelectedIndexById;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		if (!Items[Index].ItemId.IsNone() && !SelectedIndexById.Contains(Items[Index].ItemId))
		{
			SelectedIndexById.Add(Items[Index].ItemId, Index);
		}
	}

	TArray<TArray<int32>> Dependents;
	Dependents.SetNum(Items.Num());

	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const FPGXScaffoldTemplateItem& Item = Items[Index];

		if (!Item.ParentItemId.IsNone())
		{
			if (const int32* ParentIdx = SelectedIndexById.Find(Item.ParentItemId))
			{
				Dependents[*ParentIdx].AddUnique(Index);
			}
		}

		for (const FName& DepId : Item.DependsOn)
		{
			if (DepId.IsNone())
			{
				continue;
			}
			const int32* DepIdx = SelectedIndexById.Find(DepId);
			if (!DepIdx)
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Error;
				R.ItemId = Item.ItemId;
				R.Message = FText::Format(LOCTEXT("MissingDep", "Item '{0}' depends on '{1}' which is not selected"),
					FText::FromName(Item.ItemId), FText::FromName(DepId));
				R.Suggestion = LOCTEXT("MissingDepSuggestion", "Select the required dependency item in the tree");
				OutResults.Add(R);
			}
			else
			{
				Dependents[*DepIdx].AddUnique(Index);
			}
		}
	}

	// DFS 3-color cycle detection (0=unvisited, 1=visiting, 2=visited)
	TArray<uint8> State;
	State.Init(0, Items.Num());
	bool bCycleReported = false;

	TFunction<void(int32)> Visit = [&](int32 NodeIdx)
	{
		if (bCycleReported)
		{
			return;
		}
		State[NodeIdx] = 1;
		for (const int32 NextIdx : Dependents[NodeIdx])
		{
			if (State[NextIdx] == 1)
			{
				FPGXScaffoldValidationResult R;
				R.Severity = EPGXScaffoldSeverity::Error;
				R.ItemId = Items[NextIdx].ItemId;
				R.Message = FText::Format(LOCTEXT("DependencyCycle", "Dependency cycle detected involving item '{0}'"),
					FText::FromName(Items[NextIdx].ItemId));
				R.Suggestion = LOCTEXT("DependencyCycleSuggestion", "Break the circular ParentItemId / DependsOn relationship in the template.");
				OutResults.Add(R);
				bCycleReported = true;
				return;
			}
			if (State[NextIdx] == 0)
			{
				Visit(NextIdx);
			}
		}
		State[NodeIdx] = 2;
	};

	for (int32 Index = 0; Index < Items.Num() && !bCycleReported; ++Index)
	{
		if (State[Index] == 0)
		{
			Visit(Index);
		}
	}
}

FString FPGXScaffoldValidator::ResolveVariables(const FString& Path, const TMap<FString, FString>& Variables)
{
	return PGX::Scaffold::PathUtils::ResolveVariablesSinglePass(Path, Variables);
}

#undef LOCTEXT_NAMESPACE

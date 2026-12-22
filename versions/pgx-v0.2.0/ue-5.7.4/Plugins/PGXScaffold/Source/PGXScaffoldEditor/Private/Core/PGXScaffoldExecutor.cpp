// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Core/PGXScaffoldExecutor.h"
#include "Core/PGXScaffoldPathUtils.h"
#include "PGXScaffoldEditor.h"
#include "Logging/PGXLogMacros.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Factories/DataAssetFactory.h"
#include "Engine/DataAsset.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Editor.h"
#include "ObjectTools.h"
#include "ScopedTransaction.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"
#include "Misc/PackageName.h"
#include "ISourceControlModule.h"
#include "SourceControlHelpers.h"
#include "Utils/PGXEditorPathGuard.h"

#define LOCTEXT_NAMESPACE "PGXScaffoldExecutor"

namespace
{
UClass* ResolveScaffoldClass(const FString& RawClassIdentifier)
{
	FString Cleaned = RawClassIdentifier.TrimStartAndEnd();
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

	// Short class names (e.g. UPrimaryDataAsset, UPGXSaveConfig)
	static const TCHAR* ScriptPackages[] = {
		TEXT("/Script/PGXCoreRuntime"),
		TEXT("/Script/Engine"),
		TEXT("/Script/PGXGameFlowRuntime"),
		TEXT("/Script/PGXSaveRuntime"),
		TEXT("/Script/PGXAudioRuntime"),
		TEXT("/Script/PGXLoadingRuntime"),
		TEXT("/Script/PGXPSORuntime"),
		TEXT("/Script/PGXMGOSRuntime"),
		TEXT("/Script/PGXTradeRuntime"),
	};

	const FString Unprefixed = (Cleaned.Len() > 1 && (Cleaned[0] == TEXT('U') || Cleaned[0] == TEXT('A')))
		? Cleaned.Mid(1)
		: Cleaned;

	for (const TCHAR* Pkg : ScriptPackages)
	{
		const FString Candidate = FString::Printf(TEXT("%s.%s"), Pkg, *Unprefixed);
		if (UClass* Found = FindObject<UClass>(nullptr, *Candidate))
		{
			return Found;
		}
		if (UClass* Loaded = LoadObject<UClass>(nullptr, *Candidate))
		{
			return Loaded;
		}
	}

	return FindFirstObject<UClass>(*Unprefixed, EFindFirstObjectOptions::ExactClass | EFindFirstObjectOptions::NativeFirst);
}

bool DoesAssetExistByPackageOrDisk(const FString& LongPackageName, const FString& AssetName, const FString& DiskPath)
{
	if (FPackageName::DoesPackageExist(LongPackageName))
	{
		return true;
	}

	if (FindPackage(nullptr, *LongPackageName) != nullptr)
	{
		return true;
	}

	if (IFileManager::Get().FileExists(*DiskPath))
	{
		return true;
	}

	if (FAssetRegistryModule* ARModule = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
	{
		const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *LongPackageName, *AssetName);
		if (ARModule->Get().GetAssetByObjectPath(FSoftObjectPath(ObjectPath)).IsValid())
		{
			return true;
		}
	}

	return false;
}
} // namespace

FPGXScaffoldExecutionResult FPGXScaffoldExecutor::Execute(
	FPGXScaffoldBuildPlan& Plan,
	const FPGXScaffoldProgressDelegate& ProgressCallback,
	const FString& ContentRootOverride)
{
	FExecutionTrackState TrackState;
	const bool bUseProjectContentRoot = ContentRootOverride.TrimStartAndEnd().IsEmpty();
	TrackState.ContentRoot = bUseProjectContentRoot
		? FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())
		: FPaths::ConvertRelativePathToFull(ContentRootOverride);
	FPaths::NormalizeDirectoryName(TrackState.ContentRoot);
	TrackState.WriteAuthorizationRoot = bUseProjectContentRoot
		? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir())
		: TrackState.ContentRoot;
	FPaths::NormalizeDirectoryName(TrackState.WriteAuthorizationRoot);

	FPGXScaffoldExecutionResult Result;
	Result.Status = EPGXScaffoldOperationStatus::Executing;

	if (bUseProjectContentRoot)
	{
		FString GuardedContentRoot;
		FString RootError;
		if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
			TrackState.ContentRoot,
			TrackState.WriteAuthorizationRoot,
			GuardedContentRoot,
			&RootError))
		{
			PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXScaffoldExecutor: Project content root rejected by path guard: %s"), *RootError);
			Result.Status = EPGXScaffoldOperationStatus::Failed;
			Result.Plan = Plan;
			return Result;
		}
		TrackState.ContentRoot = GuardedContentRoot;
	}

	const double StartTime = FPlatformTime::Seconds();
	const int32 TotalSteps = Plan.Steps.Num();

	if (TotalSteps == 0)
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXScaffoldExecutor: Cannot execute empty build plan '%s'"), *Plan.PlanId.ToString());
		Result.Status = EPGXScaffoldOperationStatus::Failed;
		Result.Plan = Plan;

		FPGXScaffoldLogEntry EmptyEntry;
		EmptyEntry.Timestamp = FDateTime::Now();
		EmptyEntry.StepIndex = -1;
		EmptyEntry.Status = EPGXScaffoldStepStatus::Failed;
		EmptyEntry.Message = TEXT("FAIL: Build plan has no steps");
		Result.LogEntries.Add(MoveTemp(EmptyEntry));
		return Result;
	}

	PGX_LOG_INFO(LogPGXScaffold, TEXT("FPGXScaffoldExecutor: Starting execution — %d steps, template '%s'"),
		TotalSteps, *Plan.TemplateId.ToString());

	// EN: Wrap everything in a single transaction for Ctrl+Z / error rollback
	// ES: Envolver todo en una sola transaccion para rollback con Ctrl+Z o fallo
	FScopedTransaction Transaction(FText::Format(
		LOCTEXT("ScaffoldTransaction", "PGX Scaffold: {0}"),
		FText::FromName(Plan.TemplateId)));

	for (int32 i = 0; i < TotalSteps; ++i)
	{
		FPGXScaffoldPlanStep& Step = Plan.Steps[i];
		Step.Status = EPGXScaffoldStepStatus::InProgress;

		if (ProgressCallback.IsBound())
		{
			ProgressCallback.Execute(i, TotalSteps);
		}

		const EStepOutcome Outcome = ExecuteStep(Step, Result.LogEntries, TrackState);
		if (Outcome == EStepOutcome::Completed)
		{
			Result.CompletedSteps++;
		}
		else if (Outcome == EStepOutcome::Skipped)
		{
			Result.SkippedSteps++;
		}
		else
		{
			Result.FailedSteps++;
			PGX_LOG_ERROR(LogPGXScaffold, TEXT("FPGXScaffoldExecutor: Step %d FAILED — aborting and rolling back"), i);
			Result.Status = EPGXScaffoldOperationStatus::Failed;

			// EN: Mark remaining steps as skipped (do not inflate completed/failed counts)
			// ES: Marcar pasos restantes como omitidos
			for (int32 j = i + 1; j < TotalSteps; ++j)
			{
				Plan.Steps[j].Status = EPGXScaffoldStepStatus::Skipped;
				Result.SkippedSteps++;

				FPGXScaffoldLogEntry SkipEntry;
				SkipEntry.Timestamp = FDateTime::Now();
				SkipEntry.StepIndex = Plan.Steps[j].StepIndex;
				SkipEntry.Status = EPGXScaffoldStepStatus::Skipped;
				SkipEntry.DurationMs = 0.0;
				SkipEntry.Message = FString::Printf(TEXT("[%d] SKIP: %s (aborted due to prior failure)"),
					Plan.Steps[j].StepIndex, *Plan.Steps[j].AbsolutePath);
				Result.LogEntries.Add(MoveTemp(SkipEntry));
			}

			RollbackCreated(Transaction, TrackState);
			break;
		}
	}

	if (Result.Status != EPGXScaffoldOperationStatus::Failed)
	{
		Result.Status = EPGXScaffoldOperationStatus::Completed;
	}

	Result.TotalDurationMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;
	Result.Plan = Plan;

	// EN: Final progress callback
	// ES: Callback final de progreso
	if (ProgressCallback.IsBound())
	{
		ProgressCallback.Execute(TotalSteps, TotalSteps);
	}

	PGX_LOG_INFO(LogPGXScaffold, TEXT("FPGXScaffoldExecutor: Execution %s — %d completed, %d skipped, %d failed (%.1fms)"),
		Result.Status == EPGXScaffoldOperationStatus::Completed ? TEXT("COMPLETED") : TEXT("FAILED"),
		Result.CompletedSteps, Result.SkippedSteps, Result.FailedSteps, Result.TotalDurationMs);

	return Result;
}

FPGXScaffoldExecutor::EStepOutcome FPGXScaffoldExecutor::ExecuteStep(
	FPGXScaffoldPlanStep& Step,
	TArray<FPGXScaffoldLogEntry>& LogEntries,
	FExecutionTrackState& TrackState)
{
	const double StepStart = FPlatformTime::Seconds();

	FString NormAbsPath;
	FString PackageFolder;
	FString AssetName;
	FString LongPackageName;
	FString PathError;

	EStepOutcome Outcome = EStepOutcome::Failed;
	if (!PGX::Scaffold::PathUtils::TryConvertToSafeContentPackage(
		Step.AbsolutePath,
		TrackState.ContentRoot,
		NormAbsPath,
		PackageFolder,
		AssetName,
		LongPackageName,
		&PathError))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Step %d rejected by path guard (%s): %s"),
			Step.StepIndex, *Step.AbsolutePath, *PathError);
		Step.Status = EPGXScaffoldStepStatus::Failed;
		Outcome = EStepOutcome::Failed;
	}
	else
	{
		FString RevalidatedAbsPath;
		if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
			NormAbsPath,
			TrackState.WriteAuthorizationRoot,
			RevalidatedAbsPath,
			&PathError))
		{
			PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Step %d physical path rejected before execution (%s): %s"),
				Step.StepIndex, *NormAbsPath, *PathError);
			Step.Status = EPGXScaffoldStepStatus::Failed;
			Outcome = EStepOutcome::Failed;
		}
		else
		{
			NormAbsPath = RevalidatedAbsPath;
			const FString DiskPath = FPaths::Combine(
				FPaths::GetPath(NormAbsPath),
				AssetName + FPackageName::GetAssetPackageExtension());

			switch (Step.ActionType)
			{
			case EPGXScaffoldActionType::CreateFolder:
				Outcome = ExecuteCreateFolder(Step, NormAbsPath, TrackState);
				break;
			case EPGXScaffoldActionType::CreateDataAsset:
				Outcome = ExecuteCreateDataAsset(Step, PackageFolder, AssetName, LongPackageName, DiskPath, TrackState);
				break;
			case EPGXScaffoldActionType::CreateBlueprint:
				Outcome = ExecuteCreateBlueprint(Step, PackageFolder, AssetName, LongPackageName, DiskPath, TrackState);
				break;
			default:
				Outcome = EStepOutcome::Failed;
				break;
			}
		}
	}

	switch (Outcome)
	{
	case EStepOutcome::Completed:
		Step.Status = EPGXScaffoldStepStatus::Completed;
		break;
	case EStepOutcome::Skipped:
		Step.Status = EPGXScaffoldStepStatus::Skipped;
		break;
	case EStepOutcome::Failed:
	default:
		Step.Status = EPGXScaffoldStepStatus::Failed;
		break;
	}

	FPGXScaffoldLogEntry Entry;
	Entry.Timestamp = FDateTime::Now();
	Entry.StepIndex = Step.StepIndex;
	Entry.Status = Step.Status;
	Entry.DurationMs = (FPlatformTime::Seconds() - StepStart) * 1000.0;
	Entry.Message = FString::Printf(TEXT("[%d] %s: %s"),
		Step.StepIndex,
		(Outcome == EStepOutcome::Completed) ? TEXT("OK") : (Outcome == EStepOutcome::Skipped ? TEXT("SKIP") : TEXT("FAIL")),
		*Step.AbsolutePath);
	LogEntries.Add(MoveTemp(Entry));

	return Outcome;
}

FPGXScaffoldExecutor::EStepOutcome FPGXScaffoldExecutor::ExecuteCreateFolder(
	FPGXScaffoldPlanStep& Step,
	const FString& NormalizedAbsPath,
	FExecutionTrackState& TrackState)
{
	// EN: Idempotent — skip if already exists
	// ES: Idempotente — omitir si ya existe
	if (IFileManager::Get().DirectoryExists(*NormalizedAbsPath))
	{
		return EStepOutcome::Skipped;
	}

	const FString RootPrefix = TrackState.ContentRoot + TEXT("/");
	if (!NormalizedAbsPath.StartsWith(RootPrefix, ESearchCase::IgnoreCase))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Folder escaped root during execution: %s"), *NormalizedAbsPath);
		return EStepOutcome::Failed;
	}

	const FString RelPart = NormalizedAbsPath.Mid(RootPrefix.Len());
	TArray<FString> Segments;
	RelPart.ParseIntoArray(Segments, TEXT("/"), true);

	// Create segment-by-segment so every newly created intermediate directory is recorded for rollback
	FString Cursor = TrackState.ContentRoot;
	for (const FString& Segment : Segments)
	{
		Cursor = FPaths::Combine(Cursor, Segment);
		FString GuardedCursor;
		FString PathError;
		if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
			Cursor,
			TrackState.WriteAuthorizationRoot,
			GuardedCursor,
			&PathError))
		{
			PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Folder path became unsafe before creation (%s): %s"), *Cursor, *PathError);
			return EStepOutcome::Failed;
		}
		Cursor = GuardedCursor;

		if (!IFileManager::Get().DirectoryExists(*Cursor))
		{
			if (!IFileManager::Get().MakeDirectory(*Cursor, /*Tree=*/false))
			{
				PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Failed to create folder: %s"), *Cursor);
				return EStepOutcome::Failed;
			}
			TrackState.CreatedFolders.Add(Cursor);
		}
	}

	PGX_LOG_VERBOSE(LogPGXScaffold, TEXT("  Created folder: %s"), *NormalizedAbsPath);
	return EStepOutcome::Completed;
}

FPGXScaffoldExecutor::EStepOutcome FPGXScaffoldExecutor::ExecuteCreateDataAsset(
	FPGXScaffoldPlanStep& Step,
	const FString& PackageFolder,
	const FString& AssetName,
	const FString& LongPackageName,
	const FString& DiskPath,
	FExecutionTrackState& TrackState)
{
	FString GuardedDiskPath;
	FString PathError;
	if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
		DiskPath,
		TrackState.WriteAuthorizationRoot,
		GuardedDiskPath,
		&PathError))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  DataAsset disk path rejected by path guard (%s): %s"), *DiskPath, *PathError);
		return EStepOutcome::Failed;
	}

	if (DoesAssetExistByPackageOrDisk(LongPackageName, AssetName, GuardedDiskPath))
	{
		return EStepOutcome::Skipped;
	}

	UClass* AssetClass = ResolveScaffoldClass(Step.AssetClassName.ToString());
	if (!IsValid(AssetClass) || AssetClass->HasAnyClassFlags(CLASS_Abstract) || !AssetClass->IsChildOf(UDataAsset::StaticClass()))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Cannot resolve concrete UDataAsset subclass '%s' for DataAsset '%s'"),
			*Step.AssetClassName.ToString(), *AssetName);
		return EStepOutcome::Failed;
	}

	// Ensure containing folder exists and record any newly created intermediates for rollback
	const FString ParentFolderDisk = FPaths::GetPath(GuardedDiskPath);
	if (!ParentFolderDisk.IsEmpty() && !IFileManager::Get().DirectoryExists(*ParentFolderDisk))
	{
		FPGXScaffoldPlanStep FolderScratch;
		if (ExecuteCreateFolder(FolderScratch, ParentFolderDisk, TrackState) == EStepOutcome::Failed)
		{
			return EStepOutcome::Failed;
		}
	}

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();

	TStrongObjectPtr<UDataAssetFactory> Factory(NewObject<UDataAssetFactory>());
	Factory->DataAssetClass = AssetClass;

	UObject* NewAsset = AssetTools.CreateAsset(AssetName, PackageFolder, AssetClass, Factory.Get());
	if (!IsValid(NewAsset))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Failed to create DataAsset: %s"), *AssetName);
		return EStepOutcome::Failed;
	}

	UPackage* Package = NewAsset->GetOutermost();
	if (!IsValid(Package))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  DataAsset '%s' has invalid outer package"), *AssetName);
		return EStepOutcome::Failed;
	}

	TrackState.CreatedObjects.Add(NewAsset);
	TrackState.CreatedLongPackageNames.Add(Package->GetName());
	TrackState.CreatedAssetDiskPaths.Add(GuardedDiskPath);

	Package->MarkPackageDirty();

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.Error = GError;

	FString RevalidatedDiskPath;
	if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
		GuardedDiskPath,
		TrackState.WriteAuthorizationRoot,
		RevalidatedDiskPath,
		&PathError))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  DataAsset disk path became unsafe before save: %s"), *PathError);
		return EStepOutcome::Failed;
	}

	if (!UPackage::SavePackage(Package, NewAsset, *RevalidatedDiskPath, SaveArgs))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Failed to save DataAsset package to disk: %s"), *RevalidatedDiskPath);
		return EStepOutcome::Failed;
	}

	MarkForSourceControl(RevalidatedDiskPath);
	PGX_LOG_VERBOSE(LogPGXScaffold, TEXT("  Created DataAsset: %s (%s)"), *AssetName, *AssetClass->GetName());
	return EStepOutcome::Completed;
}

FPGXScaffoldExecutor::EStepOutcome FPGXScaffoldExecutor::ExecuteCreateBlueprint(
	FPGXScaffoldPlanStep& Step,
	const FString& PackageFolder,
	const FString& AssetName,
	const FString& LongPackageName,
	const FString& DiskPath,
	FExecutionTrackState& TrackState)
{
	FString GuardedDiskPath;
	FString PathError;
	if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
		DiskPath,
		TrackState.WriteAuthorizationRoot,
		GuardedDiskPath,
		&PathError))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Blueprint disk path rejected by path guard (%s): %s"), *DiskPath, *PathError);
		return EStepOutcome::Failed;
	}

	if (DoesAssetExistByPackageOrDisk(LongPackageName, AssetName, GuardedDiskPath))
	{
		return EStepOutcome::Skipped;
	}

	if (Step.ParentClassPath.TrimStartAndEnd().IsEmpty())
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  ParentClassPath is empty for Blueprint '%s'"), *AssetName);
		return EStepOutcome::Failed;
	}

	UClass* ParentClass = ResolveScaffoldClass(Step.ParentClassPath);
	if (!IsValid(ParentClass) || !FKismetEditorUtilities::CanCreateBlueprintOfClass(ParentClass))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Invalid or non-Blueprintable parent class '%s' for Blueprint '%s'"),
			*Step.ParentClassPath, *AssetName);
		return EStepOutcome::Failed;
	}

	const FString ParentFolderDisk = FPaths::GetPath(GuardedDiskPath);
	if (!ParentFolderDisk.IsEmpty() && !IFileManager::Get().DirectoryExists(*ParentFolderDisk))
	{
		FPGXScaffoldPlanStep FolderScratch;
		if (ExecuteCreateFolder(FolderScratch, ParentFolderDisk, TrackState) == EStepOutcome::Failed)
		{
			return EStepOutcome::Failed;
		}
	}

	UPackage* Package = CreatePackage(*LongPackageName);
	if (!IsValid(Package))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Failed to create package for Blueprint: %s"), *LongPackageName);
		return EStepOutcome::Failed;
	}

	UBlueprint* NewBP = FKismetEditorUtilities::CreateBlueprint(
		ParentClass,
		Package,
		FName(*AssetName),
		BPTYPE_Normal,
		UBlueprint::StaticClass(),
		UBlueprintGeneratedClass::StaticClass());

	if (!IsValid(NewBP))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Failed to create Blueprint: %s"), *AssetName);
		return EStepOutcome::Failed;
	}

	FAssetRegistryModule::AssetCreated(NewBP);
	Package->MarkPackageDirty();

	TrackState.CreatedObjects.Add(NewBP);
	TrackState.CreatedLongPackageNames.Add(Package->GetName());
	TrackState.CreatedAssetDiskPaths.Add(GuardedDiskPath);

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.Error = GError;

	FString RevalidatedDiskPath;
	if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
		GuardedDiskPath,
		TrackState.WriteAuthorizationRoot,
		RevalidatedDiskPath,
		&PathError))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Blueprint disk path became unsafe before save: %s"), *PathError);
		return EStepOutcome::Failed;
	}

	if (!UPackage::SavePackage(Package, NewBP, *RevalidatedDiskPath, SaveArgs))
	{
		PGX_LOG_ERROR(LogPGXScaffold, TEXT("  Failed to save Blueprint package to disk: %s"), *RevalidatedDiskPath);
		return EStepOutcome::Failed;
	}

	MarkForSourceControl(RevalidatedDiskPath);
	PGX_LOG_VERBOSE(LogPGXScaffold, TEXT("  Created Blueprint: %s (parent: %s)"), *AssetName, *ParentClass->GetName());
	return EStepOutcome::Completed;
}

// ============================================================================
// F1: Source Control Integration
// ============================================================================

void FPGXScaffoldExecutor::MarkForSourceControl(const FString& FilePath)
{
	// EN: Best-effort, silent — if SC is not enabled, nothing happens
	// ES: Best-effort, silencioso — si SC no esta habilitado, no pasa nada
	ISourceControlModule* SCModule = ISourceControlModule::GetPtr();
	if (!SCModule || !SCModule->IsEnabled() || !SCModule->GetProvider().IsAvailable())
	{
		return;
	}
	USourceControlHelpers::MarkFileForAdd(FilePath, /*bSilent=*/true);
	PGX_LOG_VERBOSE(LogPGXScaffold, TEXT("  Marked for source control: %s"), *FilePath);
}

// ============================================================================
// Transactional Rollback
// ============================================================================

void FPGXScaffoldExecutor::RollbackCreated(FScopedTransaction& Transaction, FExecutionTrackState& TrackState)
{
	Transaction.Cancel();

	const int32 TotalItems = TrackState.CreatedObjects.Num() + TrackState.CreatedFolders.Num();
	if (TotalItems == 0 && TrackState.CreatedAssetDiskPaths.IsEmpty())
	{
		return;
	}

	PGX_LOG_WARNING(LogPGXScaffold, TEXT("FPGXScaffoldExecutor: Rolling back %d created assets and %d folders..."),
		TrackState.CreatedObjects.Num(), TrackState.CreatedFolders.Num());

	// 1. Best-effort source control revert
	if (!TrackState.CreatedAssetDiskPaths.IsEmpty())
	{
		ISourceControlModule* SCModule = ISourceControlModule::GetPtr();
		if (SCModule && SCModule->IsEnabled() && SCModule->GetProvider().IsAvailable())
		{
			USourceControlHelpers::RevertFiles(TrackState.CreatedAssetDiskPaths, /*bSilent=*/true);
		}
	}

	// 2. Delete newly created in-memory assets and their .uasset files on disk
	if (!TrackState.CreatedObjects.IsEmpty())
	{
		UAssetEditorSubsystem* AssetEditorSub = (GEditor && !IsRunningCommandlet())
			? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()
			: nullptr;

		TArray<UObject*> ObjectsToDelete;
		for (const TWeakObjectPtr<UObject>& WeakObj : TrackState.CreatedObjects)
		{
			if (UObject* Obj = WeakObj.Get())
			{
				if (AssetEditorSub)
				{
					AssetEditorSub->CloseAllEditorsForAsset(Obj);
				}
				ObjectsToDelete.Add(Obj);
			}
		}

		if (!ObjectsToDelete.IsEmpty())
		{
			ObjectTools::ForceDeleteObjects(ObjectsToDelete, /*bShowConfirmation=*/false);
		}
	}

	for (const FString& DiskPath : TrackState.CreatedAssetDiskPaths)
	{
		FString NormDiskPath;
		if (FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(DiskPath, TrackState.WriteAuthorizationRoot, NormDiskPath, nullptr, false) &&
			IFileManager::Get().FileExists(*NormDiskPath))
		{
			IFileManager::Get().Delete(*NormDiskPath, /*RequireExists=*/false, /*EvenReadOnly=*/true);
		}
	}

	// 3. Delete newly created folders in reverse order (only if empty and under root)
	for (int32 i = TrackState.CreatedFolders.Num() - 1; i >= 0; --i)
	{
		const FString& DirPath = TrackState.CreatedFolders[i];
		FString NormDirPath;
		if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(DirPath, TrackState.WriteAuthorizationRoot, NormDirPath, nullptr, false))
		{
			continue;
		}

		if (IFileManager::Get().DirectoryExists(*NormDirPath))
		{
			TArray<FString> Entries;
			IFileManager::Get().FindFilesRecursive(Entries, *NormDirPath, TEXT("*"), true, true);
			if (Entries.IsEmpty())
			{
				IFileManager::Get().DeleteDirectory(*NormDirPath, false, false);
				PGX_LOG_VERBOSE(LogPGXScaffold, TEXT("  Rolled back empty folder: %s"), *NormDirPath);
			}
			else
			{
				PGX_LOG_VERBOSE(LogPGXScaffold, TEXT("  Skipped folder rollback (not empty): %s"), *NormDirPath);
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE

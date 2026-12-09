// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
// EN: Tutorial action executor — asset/folder creation, navigation, cleanup.
// ES: Ejecutor de acciones de tutorial — creacion de assets/carpetas, navegacion, limpieza.

#include "PGXTutorialActionExecutor.h"
#include "Logging/PGXLogMacros.h"
#include "PGXTutorialTypes.h"
#include "Utils/PGXEditorPathGuard.h"

#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Engine/DataAsset.h"
#include "Factories/DataAssetFactory.h"
#include "Framework/Application/SlateApplication.h"
#include "Subsystems/EditorAssetSubsystem.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "IContentBrowserSingleton.h"
#include "ContentBrowserModule.h"
#include "ObjectTools.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogPGXTutorialAction, Log, All);

// EN: Static tracking arrays / ES: Arrays estaticos de tracking
TArray<FString> FPGXTutorialActionExecutor::CreatedAssetPaths;
TArray<FString> FPGXTutorialActionExecutor::CreatedFolderPaths;
FString FPGXTutorialActionExecutor::CurrentTutorialRoot;

namespace
{
bool CanUseInteractiveEditorUI()
{
	return !IsRunningCommandlet()
		&& FSlateApplication::IsInitialized()
		&& FApp::CanEverRender()
		&& !FParse::Param(FCommandLine::Get(), TEXT("NullRHI"));
}

bool IsPackagePathStrictlyUnderRoot(const FString& PackageOrObjectPath, const FString& RootPrefix)
{
	if (RootPrefix.IsEmpty())
	{
		return false;
	}

	const FString PackagePath = PackageOrObjectPath.Contains(TEXT("."))
		? FPackageName::ObjectPathToPackageName(PackageOrObjectPath)
		: PackageOrObjectPath;

	return FPGXEditorPathGuard::IsPackageUnderPrefix(PackagePath, RootPrefix);
}

bool TryCreateTrackedFolderHierarchy(
	UEditorAssetSubsystem* AssetSub,
	const FString& TargetFolderPath,
	const FString& AllowedRoot,
	TArray<FString>& InOutCreatedFolders,
	FString& OutError)
{
	if (!AssetSub)
	{
		OutError = TEXT("EditorAssetSubsystem not available");
		return false;
	}

	if (!FPGXEditorPathGuard::IsPackageUnderPrefix(TargetFolderPath, AllowedRoot, &OutError))
	{
		return false;
	}

	if (AssetSub->DoesDirectoryExist(TargetFolderPath))
	{
		return true;
	}

	// Ensure AllowedRoot exists first (tracking it only if we created it), then step down segments
	TArray<FString> FoldersToEnsure;
	FoldersToEnsure.Add(AllowedRoot);
	if (TargetFolderPath.Len() > AllowedRoot.Len() + 1)
	{
		const FString SubPart = TargetFolderPath.Mid(AllowedRoot.Len() + 1);
		TArray<FString> Segments;
		SubPart.ParseIntoArray(Segments, TEXT("/"), true);
		FString Cursor = AllowedRoot;
		for (const FString& Seg : Segments)
		{
			Cursor = Cursor / Seg;
			FoldersToEnsure.Add(Cursor);
		}
	}

	for (const FString& Folder : FoldersToEnsure)
	{
		if (!AssetSub->DoesDirectoryExist(Folder))
		{
			if (!AssetSub->MakeDirectory(Folder))
			{
				OutError = FString::Printf(TEXT("Failed to create folder: %s"), *Folder);
				return false;
			}
			InOutCreatedFolders.AddUnique(Folder);
		}
	}

	return true;
}
} // namespace

// ============================================================================
// Public API
// ============================================================================

bool FPGXTutorialActionExecutor::NormalizeTutorialBasePath(
	const FString& RawPath,
	FString& OutNormalizedPath,
	FString* OutError)
{
	OutNormalizedPath.Reset();

	FString Candidate = RawPath;
	Candidate.ReplaceInline(TEXT("\\"), TEXT("/"));
	Candidate.TrimStartAndEndInline();
	while (Candidate.EndsWith(TEXT("/")))
	{
		Candidate.LeftChopInline(1);
	}

	if (Candidate.IsEmpty())
	{
		if (OutError)
		{
			*OutError = TEXT("Tutorial base path cannot be empty");
		}
		return false;
	}

	// Must live under a dedicated subfolder of /Game/, never /Game root itself
	if (!Candidate.StartsWith(TEXT("/Game/")))
	{
		if (OutError)
		{
			*OutError = TEXT("Tutorial base path must reside in a subfolder under /Game/");
		}
		return false;
	}

	for (int32 i = 0; i < Candidate.Len(); ++i)
	{
		const TCHAR Ch = Candidate[i];
		if (FChar::IsWhitespace(Ch) || Ch == TEXT('.'))
		{
			if (OutError)
			{
				*OutError = TEXT("Tutorial base path cannot contain spaces or dots");
			}
			return false;
		}
	}

	if (!FPGXEditorPathGuard::ValidateLongPackagePath(Candidate, OutError))
	{
		return false;
	}

	// Verify subfolder segments are safe filenames as well
	TArray<FString> Segments;
	Candidate.Mid(6).ParseIntoArray(Segments, TEXT("/"), true);
	if (Segments.IsEmpty())
	{
		if (OutError)
		{
			*OutError = TEXT("Tutorial base path must specify a sandbox folder under /Game/");
		}
		return false;
	}

	for (const FString& Segment : Segments)
	{
		if (!FPGXEditorPathGuard::IsSafeFileName(Segment, OutError))
		{
			return false;
		}
	}

	OutNormalizedPath = MoveTemp(Candidate);
	return true;
}

FPGXTutorialActionResult FPGXTutorialActionExecutor::Execute(const FPGXTutorialStep& Step, const FString& BasePath)
{
	FString CleanBase;
	FString PathError;
	if (!NormalizeTutorialBasePath(BasePath, CleanBase, &PathError))
	{
		PGX_LOG_WARNING(LogPGXTutorialAction, TEXT("Rejected invalid tutorial base path '%s': %s"), *BasePath, *PathError);
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "InvalidBasePath", "Invalid base path: {0}"),
			FText::FromString(PathError)) };
	}

	// Anchor CurrentTutorialRoot to validated BasePath BEFORE executing actions
	CurrentTutorialRoot = CleanBase;

	if (Step.Action == EPGXTutorialAction::None || Step.Action == EPGXTutorialAction::ConfigBasePath)
	{
		return { true, FText::GetEmpty() };
	}

	FString CleanActionPath = Step.ActionPath;
	CleanActionPath.ReplaceInline(TEXT("\\"), TEXT("/"));
	CleanActionPath.TrimStartAndEndInline();
	while (CleanActionPath.StartsWith(TEXT("/")))
	{
		CleanActionPath.RightChopInline(1);
	}
	while (CleanActionPath.EndsWith(TEXT("/")))
	{
		CleanActionPath.LeftChopInline(1);
	}

	const FString FullPath = CleanActionPath.IsEmpty()
		? CleanBase
		: (CleanBase / CleanActionPath);

	if (!FPGXEditorPathGuard::IsPackageUnderPrefix(FullPath, CleanBase, &PathError))
	{
		PGX_LOG_WARNING(LogPGXTutorialAction, TEXT("Rejected unsafe tutorial step path '%s': %s"), *FullPath, *PathError);
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "UnsafeStepPath", "Unsafe path rejected: {0}"),
			FText::FromString(PathError)) };
	}

	switch (Step.Action)
	{
	case EPGXTutorialAction::CreateFolder:
		return CreateFolder(FullPath);

	case EPGXTutorialAction::CreateAsset:
		return CreateDataAsset(FullPath, Step.AssetClass, Step.AssetName);

	case EPGXTutorialAction::OpenAsset:
		return OpenAsset(FullPath, Step.AssetName);

	case EPGXTutorialAction::NavigateCB:
		return NavigateContentBrowser(FullPath);

	default:
		return { false, NSLOCTEXT("PGXTutorialAction", "UnknownAction", "Unknown action type") };
	}
}

bool FPGXTutorialActionExecutor::HasCreatedAssets()
{
	return CreatedAssetPaths.Num() > 0 || CreatedFolderPaths.Num() > 0;
}

void FPGXTutorialActionExecutor::ResetTracking()
{
	CreatedAssetPaths.Empty();
	CreatedFolderPaths.Empty();
	CurrentTutorialRoot.Empty();
}

int32 FPGXTutorialActionExecutor::GetCreatedAssetCount()
{
	return CreatedAssetPaths.Num();
}

int32 FPGXTutorialActionExecutor::GetCreatedFolderCount()
{
	return CreatedFolderPaths.Num();
}

// ============================================================================
// Action implementations
// ============================================================================

FPGXTutorialActionResult FPGXTutorialActionExecutor::CreateFolder(const FString& FullPath)
{
	UEditorAssetSubsystem* AssetSub = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
	if (!AssetSub)
	{
		return { false, NSLOCTEXT("PGXTutorialAction", "NoEditorSubsystem", "Editor subsystem not available") };
	}

	if (AssetSub->DoesDirectoryExist(FullPath))
	{
		PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Directory already exists: %s"), *FullPath);
		return { true, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "FolderExists", "Folder already exists: {0}"),
			FText::FromString(FullPath)) };
	}

	FString CreateError;
	if (TryCreateTrackedFolderHierarchy(AssetSub, FullPath, CurrentTutorialRoot, CreatedFolderPaths, CreateError))
	{
		PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Created directory: %s"), *FullPath);
		return { true, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "FolderCreated", "Folder created: {0}"),
			FText::FromString(FullPath)) };
	}

	PGX_LOG_WARNING(LogPGXTutorialAction, TEXT("Failed to create directory %s: %s"), *FullPath, *CreateError);
	return { false, FText::Format(
		NSLOCTEXT("PGXTutorialAction", "FolderFailed", "Failed to create folder: {0}"),
		FText::FromString(FullPath)) };
}

FPGXTutorialActionResult FPGXTutorialActionExecutor::CreateDataAsset(
	const FString& FolderPath, const FString& AssetClassName, const FString& AssetName)
{
	UEditorAssetSubsystem* AssetSub = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
	if (!AssetSub)
	{
		return { false, NSLOCTEXT("PGXTutorialAction", "NoEditorSubsystem", "Editor subsystem not available") };
	}

	FString NameError;
	const FString FullAssetPackagePath = FolderPath / AssetName;
	if (!FPGXEditorPathGuard::IsSafeFileName(AssetName, &NameError) ||
		!FPGXEditorPathGuard::IsPackageUnderPrefix(FullAssetPackagePath, CurrentTutorialRoot, &NameError))
	{
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "InvalidAssetName", "Invalid asset target '{0}': {1}"),
			FText::FromString(AssetName), FText::FromString(NameError)) };
	}

	// EN: Resolve and validate target class BEFORE creating folders on disk
	// ES: Resolver y validar la clase objetivo ANTES de crear carpetas en disco
	UClass* TargetClass = FindObject<UClass>(nullptr, *AssetClassName);
	if (!TargetClass)
	{
		TargetClass = LoadObject<UClass>(nullptr, *AssetClassName);
	}
	if (!IsValid(TargetClass) || TargetClass->HasAnyClassFlags(CLASS_Abstract))
	{
		PGX_LOG_ERROR(LogPGXTutorialAction, TEXT("Class not found or abstract: %s"), *AssetClassName);
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "ClassNotFound", "Class not available: {0}"),
			FText::FromString(AssetClassName)) };
	}

	// EN: Check if asset already exists — just open it (do NOT add pre-existing asset to CreatedAssetPaths)
	// ES: Si ya existe, solo abrirlo (NO agregar asset preexistente a CreatedAssetPaths)
	if (AssetSub->DoesAssetExist(FullAssetPackagePath))
	{
		UObject* Existing = AssetSub->LoadAsset(FullAssetPackagePath);
		UAssetEditorSubsystem* EditorSub = (CanUseInteractiveEditorUI() && GEditor) ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
		if (IsValid(Existing) && EditorSub)
		{
			EditorSub->OpenEditorForAsset(Existing);
		}
		PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Asset already exists, opened: %s"), *FullAssetPackagePath);
		return { true, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "AssetExists", "Asset already exists (opened): {0}"),
			FText::FromString(FullAssetPackagePath)) };
	}

	FString FolderError;
	if (!TryCreateTrackedFolderHierarchy(AssetSub, FolderPath, CurrentTutorialRoot, CreatedFolderPaths, FolderError))
	{
		PGX_LOG_WARNING(LogPGXTutorialAction, TEXT("Could not prepare asset folder %s: %s"), *FolderPath, *FolderError);
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "FolderFailed", "Failed to create folder: {0}"),
			FText::FromString(FolderPath)) };
	}

	// EN: Create via IAssetTools with strong factory reference
	// ES: Crear via IAssetTools con referencia fuerte al factory
	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();

	TStrongObjectPtr<UDataAssetFactory> DAFactory;
	UFactory* Factory = nullptr;
	if (TargetClass->IsChildOf(UDataAsset::StaticClass()))
	{
		DAFactory.Reset(NewObject<UDataAssetFactory>());
		DAFactory->DataAssetClass = TargetClass;
		Factory = DAFactory.Get();
	}

	UObject* CreatedAsset = AssetTools.CreateAsset(AssetName, FolderPath, TargetClass, Factory);
	if (!IsValid(CreatedAsset))
	{
		PGX_LOG_ERROR(LogPGXTutorialAction, TEXT("Failed to create asset: %s at %s"), *AssetName, *FolderPath);
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "CreateFailed", "Failed to create: {0}"),
			FText::FromString(AssetName)) };
	}

	const FString CreatedPackageName = CreatedAsset->GetOutermost()
		? CreatedAsset->GetOutermost()->GetName()
		: FullAssetPackagePath;
	CreatedAssetPaths.AddUnique(CreatedPackageName);
	PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Created asset: %s"), *CreatedPackageName);

	// EN: Save asset to disk so cleanup and OpenAsset operate deterministically
	// ES: Guardar asset a disco para que la limpieza y OpenAsset operen deterministicamente
	const bool bSaved = AssetSub->SaveLoadedAsset(CreatedAsset, /*bOnlyIfIsDirty=*/false);
	if (!bSaved)
	{
		PGX_LOG_WARNING(LogPGXTutorialAction, TEXT("Asset created in memory but failed to save: %s"), *CreatedPackageName);
	}

	// EN: Open in editor when interactive Slate editor is available
	// ES: Abrir en editor cuando el editor Slate interactivo este disponible
	bool bOpened = false;
	UAssetEditorSubsystem* EditorSub = (CanUseInteractiveEditorUI() && GEditor)
		? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()
		: nullptr;
	if (EditorSub)
	{
		bOpened = EditorSub->OpenEditorForAsset(CreatedAsset);
	}

	return { true, bOpened
		? FText::Format(NSLOCTEXT("PGXTutorialAction", "AssetCreated", "Created and opened: {0}"), FText::FromString(CreatedPackageName))
		: FText::Format(NSLOCTEXT("PGXTutorialAction", "AssetCreatedNoOpen", "Created asset: {0}"), FText::FromString(CreatedPackageName)) };
}

FPGXTutorialActionResult FPGXTutorialActionExecutor::OpenAsset(const FString& FolderPath, const FString& AssetName)
{
	FString NameError;
	const FString FullAssetPackagePath = FolderPath / AssetName;
	if (!FPGXEditorPathGuard::IsSafeFileName(AssetName, &NameError) ||
		!FPGXEditorPathGuard::IsPackageUnderPrefix(FullAssetPackagePath, CurrentTutorialRoot, &NameError))
	{
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "InvalidAssetName", "Invalid asset target '{0}': {1}"),
			FText::FromString(AssetName), FText::FromString(NameError)) };
	}

	UEditorAssetSubsystem* AssetSub = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
	const FString FullObjectPath = FString::Printf(TEXT("%s.%s"), *FullAssetPackagePath, *AssetName);
	UObject* Asset = AssetSub ? AssetSub->LoadAsset(FullAssetPackagePath) : LoadObject<UObject>(nullptr, *FullObjectPath);
	if (!IsValid(Asset))
	{
		PGX_LOG_WARNING(LogPGXTutorialAction, TEXT("Asset not found: %s"), *FullAssetPackagePath);
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "AssetNotFound", "Asset not found: {0}"),
			FText::FromString(FullAssetPackagePath)) };
	}

	UAssetEditorSubsystem* EditorSub = (CanUseInteractiveEditorUI() && GEditor) ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!EditorSub)
	{
		return { false, NSLOCTEXT("PGXTutorialAction", "NoAssetEditorSub", "AssetEditorSubsystem not available") };
	}

	const bool bOpened = EditorSub->OpenEditorForAsset(Asset);
	if (!bOpened)
	{
		return { false, FText::Format(
			NSLOCTEXT("PGXTutorialAction", "OpenFailed", "Could not open asset editor: {0}"),
			FText::FromString(FullAssetPackagePath)) };
	}

	PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Opened asset: %s"), *FullAssetPackagePath);
	return { true, FText::Format(
		NSLOCTEXT("PGXTutorialAction", "AssetOpened", "Opened: {0}"),
		FText::FromString(FullAssetPackagePath)) };
}

FPGXTutorialActionResult FPGXTutorialActionExecutor::NavigateContentBrowser(const FString& FullPath)
{
	if (!CanUseInteractiveEditorUI())
	{
		return { false, NSLOCTEXT("PGXTutorialAction", "CBUnavailableHeadless", "Content Browser unavailable in commandlet/headless mode") };
	}

	FContentBrowserModule& CBModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	IContentBrowserSingleton& CB = CBModule.Get();

	TArray<FString> Folders;
	Folders.Add(FullPath);
	CB.SyncBrowserToFolders(Folders, /*bAllowLockedBrowsers=*/ false);

	PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Navigated Content Browser to: %s"), *FullPath);
	return { true, FText::Format(
		NSLOCTEXT("PGXTutorialAction", "CBNavigated", "Content Browser: {0}"),
		FText::FromString(FullPath)) };
}

// ============================================================================
// Cleanup (Safe tracked-asset-only + verified-empty-folder deletion)
// ============================================================================

FPGXTutorialActionResult FPGXTutorialActionExecutor::CleanupTutorialAssets()
{
	int32 DeletedAssets = 0;
	int32 FailedDeletes = 0;
	const int32 TotalAssets = CreatedAssetPaths.Num();

	UEditorAssetSubsystem* AssetSub = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
	UAssetEditorSubsystem* EditorSub = (!IsRunningCommandlet() && GEditor) ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;

	TArray<FString> RemainingAssets;

	// EN: Delete ONLY tracked assets strictly confined under CurrentTutorialRoot
	// ES: Borrar UNICAMENTE assets trackeados estrictamente confinados bajo CurrentTutorialRoot
	for (int32 i = CreatedAssetPaths.Num() - 1; i >= 0; --i)
	{
		const FString& TrackedPath = CreatedAssetPaths[i];
		if (!IsPackagePathStrictlyUnderRoot(TrackedPath, CurrentTutorialRoot))
		{
			PGX_LOG_WARNING(LogPGXTutorialAction,
				TEXT("Refused asset delete outside tutorial root: %s (current root=%s)"),
				*TrackedPath, *CurrentTutorialRoot);
			RemainingAssets.Add(TrackedPath);
			FailedDeletes++;
			continue;
		}

		const FString PackageName = TrackedPath.Contains(TEXT("."))
			? FPackageName::ObjectPathToPackageName(TrackedPath)
			: TrackedPath;
		const FString ShortName = FPackageName::GetShortName(PackageName);
		const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackageName, *ShortName);

		UObject* Asset = AssetSub ? AssetSub->LoadAsset(PackageName) : LoadObject<UObject>(nullptr, *ObjectPath);
		if (IsValid(Asset))
		{
			if (EditorSub)
			{
				EditorSub->CloseAllEditorsForAsset(Asset);
			}

			bool bDeleted = false;
			if (AssetSub && AssetSub->DeleteAsset(PackageName))
			{
				bDeleted = true;
			}
			else
			{
				TArray<UObject*> ToDelete;
				ToDelete.Add(Asset);
				bDeleted = (ObjectTools::DeleteObjects(ToDelete, /*bShowConfirmation=*/ false) > 0);
			}

			if (bDeleted && (!AssetSub || !AssetSub->DoesAssetExist(PackageName)))
			{
				DeletedAssets++;
			}
			else
			{
				RemainingAssets.Add(TrackedPath);
				FailedDeletes++;
			}
		}
		else if (AssetSub && AssetSub->DoesAssetExist(PackageName))
		{
			if (AssetSub->DeleteAsset(PackageName))
			{
				DeletedAssets++;
			}
			else
			{
				RemainingAssets.Add(TrackedPath);
				FailedDeletes++;
			}
		}
		// Else already absent — drop from tracking without failing
	}

	// EN: Delete tracked folders deepest-first ONLY when genuinely empty (NEVER recursive DeleteDirectory)
	// ES: Borrar carpetas trackeadas de mas profunda a mas superficial SOLO si estan vacias (NUNCA recursivo)
	int32 DeletedFolders = 0;
	TArray<FString> RemainingFolders;

	CreatedFolderPaths.Sort([](const FString& A, const FString& B)
	{
		return A.Len() > B.Len();
	});

	for (const FString& FolderPath : CreatedFolderPaths)
	{
		if (!IsPackagePathStrictlyUnderRoot(FolderPath, CurrentTutorialRoot))
		{
			PGX_LOG_WARNING(LogPGXTutorialAction,
				TEXT("Refused folder delete outside tutorial root: %s (current root=%s)"),
				*FolderPath, *CurrentTutorialRoot);
			RemainingFolders.Add(FolderPath);
			FailedDeletes++;
			continue;
		}

		FString DiskPath;
		const bool bHasDiskPath = FPackageName::TryConvertLongPackageNameToFilename(FolderPath, DiskPath);
		const bool bExistsInAssets = AssetSub ? AssetSub->DoesDirectoryExist(FolderPath) : false;
		const bool bExistsOnDisk = bHasDiskPath && IFileManager::Get().DirectoryExists(*DiskPath);

		if (!bExistsInAssets && !bExistsOnDisk)
		{
			continue;
		}

		const TArray<FString> RemainingFolderAssets = AssetSub
			? AssetSub->ListAssets(FolderPath, /*bRecursive=*/true, /*bIncludeFolder=*/true)
			: TArray<FString>();

		TArray<FString> DiskEntries;
		if (bExistsOnDisk)
		{
			IFileManager::Get().FindFilesRecursive(DiskEntries, *DiskPath, TEXT("*"), true, true);
		}

		if (!RemainingFolderAssets.IsEmpty() || !DiskEntries.IsEmpty())
		{
			PGX_LOG_WARNING(LogPGXTutorialAction,
				TEXT("Skipped deleting non-empty folder: %s (%d assets, %d disk entries)"),
				*FolderPath, RemainingFolderAssets.Num(), DiskEntries.Num());
			RemainingFolders.Add(FolderPath);
			FailedDeletes++;
			continue;
		}

		bool bFolderRemoved = false;
		if (AssetSub && bExistsInAssets)
		{
			bFolderRemoved = AssetSub->DeleteDirectory(FolderPath);
		}
		if (bExistsOnDisk && IFileManager::Get().DirectoryExists(*DiskPath))
		{
			// Non-recursive delete after verifying empty
			bFolderRemoved = IFileManager::Get().DeleteDirectory(*DiskPath, false, false) || bFolderRemoved;
		}

		if (bFolderRemoved)
		{
			DeletedFolders++;
			PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Deleted empty folder: %s"), *FolderPath);
		}
		else
		{
			RemainingFolders.Add(FolderPath);
			FailedDeletes++;
		}
	}

	CreatedAssetPaths = MoveTemp(RemainingAssets);
	CreatedFolderPaths = MoveTemp(RemainingFolders);
	if (CreatedAssetPaths.IsEmpty() && CreatedFolderPaths.IsEmpty())
	{
		CurrentTutorialRoot.Empty();
	}

	PGX_LOG_INFO(LogPGXTutorialAction, TEXT("Cleanup: deleted %d/%d assets, %d folders (%d failures)"),
		DeletedAssets, TotalAssets, DeletedFolders, FailedDeletes);

	const bool bAllClean = (FailedDeletes == 0);
	return { bAllClean, FText::Format(
		bAllClean
			? NSLOCTEXT("PGXTutorialAction", "CleanupDone", "Cleaned up {0} assets, {1} folders")
			: NSLOCTEXT("PGXTutorialAction", "CleanupPartial", "Cleaned up {0} assets, {1} folders ({2} skipped/retained)"),
		FText::AsNumber(DeletedAssets), FText::AsNumber(DeletedFolders), FText::AsNumber(FailedDeletes)) };
}

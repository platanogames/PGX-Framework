// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXChangelistStore.h"
#include "Logging/PGXLogMacros.h"
#include "PGXVersionControlEditor.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString NormalizeTrackedFilePath(const FString& InRawPath)
	{
		FString Normalized = InRawPath.TrimStartAndEnd();
		Normalized.ReplaceInline(TEXT("\\"), TEXT("/"));
		FPaths::CollapseRelativeDirectories(Normalized);
		return Normalized;
	}
}

FPGXChangelistStore::FPGXChangelistStore()
{
}

FPGXChangelistStore::FPGXChangelistStore(const FString& InSavePathOverride)
	: SavePathOverride(InSavePathOverride)
{
}

FString FPGXChangelistStore::GetSavePath() const
{
	if (!SavePathOverride.IsEmpty())
	{
		return SavePathOverride;
	}
	return FPaths::ProjectSavedDir() / TEXT("PGX") / TEXT("changelists.json");
}

bool FPGXChangelistStore::ValidateAndResolveSavePath(const FString& RawPath, FString& OutGuardedPath, FString& OutError) const
{
	if (RawPath.IsEmpty())
	{
		OutError = TEXT("Changelist save path is empty");
		return false;
	}

	if (RawPath.Contains(TEXT("..")))
	{
		OutError = TEXT("Changelist save path contains disallowed traversal sequence '..'");
		return false;
	}

	const FString Candidate = FPaths::IsRelative(RawPath)
		? FPaths::Combine(FPaths::ProjectDir(), RawPath)
		: RawPath;

	FString DummyError;
	if (FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
		Candidate,
		FPaths::ProjectDir(),
		OutGuardedPath,
		&DummyError))
	{
		return true;
	}

	OutError = DummyError.IsEmpty()
		? TEXT("Changelist save path escapes allowed project workspace directories")
		: DummyError;
	return false;
}

void FPGXChangelistStore::SetLastOperationResult(
	EPGXVersionControlOperationStatus InStatus,
	const FString& InMessage,
	const FString& InContextPath)
{
	LastOperationResult.Status = InStatus;
	LastOperationResult.Message = InMessage;
	LastOperationResult.ContextPath = InContextPath;
}

bool FPGXChangelistStore::TryLoadFromPath(
	const FString& FilePath,
	bool bBackupOnFailure,
	EPGXVersionControlOperationStatus& OutFailureStatus,
	FString& OutFailureMsg)
{
	auto QuarantineCorruptFile = [this](const FString& RawSourcePath) -> bool
	{
		FString GuardedSourcePath;
		FString GuardedCorruptPath;
		FString GuardError;
		const FString RawCorruptPath = FString::Printf(
			TEXT("%s.corrupt.%s"),
			*RawSourcePath,
			*FGuid::NewGuid().ToString(EGuidFormats::Digits));

		if (!ValidateAndResolveSavePath(RawSourcePath, GuardedSourcePath, GuardError)
			|| !ValidateAndResolveSavePath(RawCorruptPath, GuardedCorruptPath, GuardError))
		{
			return false;
		}

		return FPlatformFileManager::Get().GetPlatformFile().MoveFile(*GuardedCorruptPath, *GuardedSourcePath);
	};

	FString JsonString;
	if (!FFileHelper::LoadFileToString(JsonString, *FilePath))
	{
		OutFailureStatus = EPGXVersionControlOperationStatus::JsonParseFailed;
		OutFailureMsg = FString::Printf(TEXT("Cannot read file %s"), *FilePath);
		return false;
	}

	TSharedPtr<FJsonObject> RootObj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		if (bBackupOnFailure)
		{
			QuarantineCorruptFile(FilePath);
		}
		OutFailureStatus = EPGXVersionControlOperationStatus::JsonParseFailed;
		OutFailureMsg = TEXT("Failed to parse changelist JSON");
		return false;
	}

	double VersionNumber = 0.0;
	if (!RootObj->TryGetNumberField(TEXT("version"), VersionNumber) || static_cast<int32>(VersionNumber) != JsonVersion)
	{
		if (bBackupOnFailure)
		{
			QuarantineCorruptFile(FilePath);
		}
		OutFailureStatus = EPGXVersionControlOperationStatus::VersionMismatch;
		OutFailureMsg = FString::Printf(TEXT("Changelist JSON version mismatch (expected %d)"), JsonVersion);
		return false;
	}

	TArray<FPGXChangelist> LoadedChangelists;
	TSet<FGuid> SeenGuids;
	TSet<FString> SeenFiles;
	bool bFoundDefault = false;

	const TArray<TSharedPtr<FJsonValue>>* CLArray = nullptr;
	if (RootObj->TryGetArrayField(TEXT("changelists"), CLArray) && CLArray)
	{
		for (const TSharedPtr<FJsonValue>& Val : *CLArray)
		{
			if (!Val.IsValid() || Val->Type != EJson::Object)
			{
				continue;
			}
			const TSharedPtr<FJsonObject>& CLObj = Val->AsObject();
			if (!CLObj.IsValid())
			{
				continue;
			}

			FPGXChangelist CL;
			FString GuidStr;
			if (!CLObj->TryGetStringField(TEXT("guid"), GuidStr) || !FGuid::Parse(GuidStr, CL.Guid) || !CL.Guid.IsValid() || SeenGuids.Contains(CL.Guid))
			{
				CL.Guid = FGuid::NewGuid();
			}
			SeenGuids.Add(CL.Guid);

			CLObj->TryGetStringField(TEXT("display_name"), CL.DisplayName);
			CL.DisplayName = CL.DisplayName.TrimStartAndEnd();
			if (CL.DisplayName.IsEmpty())
			{
				CL.DisplayName = TEXT("Unnamed");
			}

			CLObj->TryGetStringField(TEXT("description"), CL.Description);

			bool bRawIsDefault = false;
			if (CLObj->TryGetBoolField(TEXT("is_default"), bRawIsDefault) && bRawIsDefault && !bFoundDefault)
			{
				CL.bIsDefault = true;
				bFoundDefault = true;
			}

			FString CreatedStr;
			if (!CLObj->TryGetStringField(TEXT("created_at"), CreatedStr) || !FDateTime::ParseIso8601(*CreatedStr, CL.CreatedAt))
			{
				CL.CreatedAt = FDateTime::UtcNow();
			}

			FString ModifiedStr;
			if (!CLObj->TryGetStringField(TEXT("modified_at"), ModifiedStr) || !FDateTime::ParseIso8601(*ModifiedStr, CL.ModifiedAt))
			{
				CL.ModifiedAt = CL.CreatedAt;
			}

			const TArray<TSharedPtr<FJsonValue>>* FilesArray = nullptr;
			if (CLObj->TryGetArrayField(TEXT("files"), FilesArray) && FilesArray)
			{
				for (const TSharedPtr<FJsonValue>& FileVal : *FilesArray)
				{
					FString RawFilePath;
					if (FileVal.IsValid() && FileVal->TryGetString(RawFilePath))
					{
						const FString NormalizedFile = NormalizeTrackedFilePath(RawFilePath);
						if (!NormalizedFile.IsEmpty() && !SeenFiles.Contains(NormalizedFile))
						{
							SeenFiles.Add(NormalizedFile);
							CL.FilePaths.Add(NormalizedFile);
						}
					}
				}
			}

			LoadedChangelists.Add(MoveTemp(CL));
		}
	}

	Changelists = MoveTemp(LoadedChangelists);
	EnsureDefaultChangelist();
	return true;
}

void FPGXChangelistStore::Load()
{
	FScopeLock Lock(&CriticalSection);

	FString GuardedPath;
	FString GuardError;
	if (!ValidateAndResolveSavePath(GetSavePath(), GuardedPath, GuardError))
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Rejected save path '%s': %s"), *GetSavePath(), *GuardError);
		Changelists.Empty();
		EnsureDefaultChangelist();
		bDirty = false;
		SetLastOperationResult(EPGXVersionControlOperationStatus::PathValidationFailed, GuardError, GetSavePath());
		return;
	}

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	const FString BackupPath = GuardedPath + TEXT(".bak");

	if (!PlatformFile.FileExists(*GuardedPath))
	{
		if (PlatformFile.FileExists(*BackupPath))
		{
			EPGXVersionControlOperationStatus BakFailStatus = EPGXVersionControlOperationStatus::JsonParseFailed;
			FString BakFailMsg;
			if (TryLoadFromPath(BackupPath, false, BakFailStatus, BakFailMsg))
			{
				bDirty = false;
				SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Changelists recovered from backup"), BackupPath);
				PGX_LOG_WARNING(LogPGXVersionControl, TEXT("ChangelistStore: Main store missing — recovered %d changelists from backup %s"),
					Changelists.Num(), *BackupPath);
				return;
			}
		}

		PGX_LOG_INFO(LogPGXVersionControl, TEXT("ChangelistStore: No saved file found at %s — creating default."), *GuardedPath);
		Changelists.Empty();
		EnsureDefaultChangelist();
		bDirty = false;
		SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Initialized default changelist"), GuardedPath);
		return;
	}

	EPGXVersionControlOperationStatus FailStatus = EPGXVersionControlOperationStatus::JsonParseFailed;
	FString FailMsg;
	if (!TryLoadFromPath(GuardedPath, true, FailStatus, FailMsg))
	{
		PGX_LOG_WARNING(LogPGXVersionControl, TEXT("ChangelistStore: %s — resetting in-memory state to Default."), *FailMsg);
		Changelists.Empty();
		EnsureDefaultChangelist();
		bDirty = false;
		SetLastOperationResult(FailStatus, FailMsg, GuardedPath);
		return;
	}

	bDirty = false;
	SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Changelists loaded"), GuardedPath);
	PGX_LOG_INFO(LogPGXVersionControl, TEXT("ChangelistStore: Loaded %d changelists from disk."), Changelists.Num());
}

void FPGXChangelistStore::Save()
{
	SaveWithResult();
}

void FPGXChangelistStore::SaveIfDirty()
{
	{
		FScopeLock Lock(&CriticalSection);
		if (!bDirty)
		{
			return;
		}
	}
	SaveWithResult();
}

FPGXVersionControlOperationResult FPGXChangelistStore::SaveWithResult()
{
	FScopeLock Lock(&CriticalSection);

	FString FinalPath;
	FString GuardError;
	if (!ValidateAndResolveSavePath(GetSavePath(), FinalPath, GuardError))
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Rejected save path '%s': %s"), *GetSavePath(), *GuardError);
		SetLastOperationResult(EPGXVersionControlOperationStatus::PathValidationFailed, GuardError, GetSavePath());
		return LastOperationResult;
	}

	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	RootObj->SetNumberField(TEXT("version"), JsonVersion);

	TArray<TSharedPtr<FJsonValue>> CLArray;
	for (const FPGXChangelist& CL : Changelists)
	{
		TSharedRef<FJsonObject> CLObj = MakeShared<FJsonObject>();
		CLObj->SetStringField(TEXT("guid"), CL.Guid.ToString());
		CLObj->SetStringField(TEXT("display_name"), CL.DisplayName);
		CLObj->SetStringField(TEXT("description"), CL.Description);
		CLObj->SetBoolField(TEXT("is_default"), CL.bIsDefault);
		CLObj->SetStringField(TEXT("created_at"), CL.CreatedAt.ToIso8601());
		CLObj->SetStringField(TEXT("modified_at"), CL.ModifiedAt.ToIso8601());

		TArray<TSharedPtr<FJsonValue>> FilesArray;
		for (const FString& Path : CL.FilePaths)
		{
			FilesArray.Add(MakeShared<FJsonValueString>(Path));
		}
		CLObj->SetArrayField(TEXT("files"), FilesArray);

		CLArray.Add(MakeShared<FJsonValueObject>(CLObj));
	}
	RootObj->SetArrayField(TEXT("changelists"), CLArray);

	FString JsonString;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JsonString);
	if (!FJsonSerializer::Serialize(RootObj, Writer) || JsonString.IsEmpty())
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Failed to serialize changelist JSON for %s."), *FinalPath);
		SetLastOperationResult(EPGXVersionControlOperationStatus::SerializeFailed, TEXT("Failed to serialize changelist JSON"), FinalPath);
		return LastOperationResult;
	}

	// EN: Atomic write — unique .tmp suffix avoids collision across concurrent saves
	// ES: Escritura atomica — sufijo .tmp unico evita colisiones entre guardados concurrentes
	FString TmpPath = FString::Printf(TEXT("%s.%s.tmp"), *FinalPath, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString BackupPath = FinalPath + TEXT(".bak");

	auto RevalidateWriteArtifacts = [this, &FinalPath, &TmpPath, &BackupPath, &GuardError]() -> bool
	{
		FString CheckedFinalPath;
		FString CheckedTmpPath;
		FString CheckedBackupPath;
		if (!ValidateAndResolveSavePath(FinalPath, CheckedFinalPath, GuardError)
			|| !ValidateAndResolveSavePath(TmpPath, CheckedTmpPath, GuardError)
			|| !ValidateAndResolveSavePath(BackupPath, CheckedBackupPath, GuardError))
		{
			return false;
		}

		FinalPath = MoveTemp(CheckedFinalPath);
		TmpPath = MoveTemp(CheckedTmpPath);
		BackupPath = MoveTemp(CheckedBackupPath);
		return true;
	};

	if (!RevalidateWriteArtifacts())
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Write artifact path rejected before directory creation: %s"), *GuardError);
		SetLastOperationResult(EPGXVersionControlOperationStatus::PathValidationFailed, GuardError, FinalPath);
		return LastOperationResult;
	}

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	PlatformFile.CreateDirectoryTree(*FPaths::GetPath(FinalPath));
	if (!RevalidateWriteArtifacts())
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Write artifact path became unsafe before temporary write: %s"), *GuardError);
		SetLastOperationResult(EPGXVersionControlOperationStatus::PathValidationFailed, GuardError, FinalPath);
		return LastOperationResult;
	}

	if (!FFileHelper::SaveStringToFile(JsonString, *TmpPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Failed to write temporary file %s."), *TmpPath);
		SetLastOperationResult(EPGXVersionControlOperationStatus::TempWriteFailed, TEXT("Failed to write temporary changelist file"), TmpPath);
		return LastOperationResult;
	}

	if (!RevalidateWriteArtifacts())
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Write artifact path became unsafe before atomic replace: %s"), *GuardError);
		SetLastOperationResult(EPGXVersionControlOperationStatus::PathValidationFailed, GuardError, FinalPath);
		return LastOperationResult;
	}

	bool bBackupCreated = false;
	if (PlatformFile.FileExists(*FinalPath))
	{
		PlatformFile.DeleteFile(*BackupPath);
		if (!PlatformFile.MoveFile(*BackupPath, *FinalPath))
		{
			PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Failed to create backup before atomic replace: %s"), *BackupPath);
			PlatformFile.DeleteFile(*TmpPath);
			SetLastOperationResult(EPGXVersionControlOperationStatus::BackupCreateFailed, TEXT("Failed to create backup before atomic replace"), BackupPath);
			return LastOperationResult;
		}
		bBackupCreated = true;
	}

	if (!PlatformFile.MoveFile(*FinalPath, *TmpPath))
	{
		PGX_LOG_ERROR(LogPGXVersionControl, TEXT("ChangelistStore: Atomic replace failed for %s."), *FinalPath);
		if (bBackupCreated)
		{
			PlatformFile.MoveFile(*FinalPath, *BackupPath);
		}
		PlatformFile.DeleteFile(*TmpPath);
		SetLastOperationResult(EPGXVersionControlOperationStatus::AtomicReplaceFailed, TEXT("Atomic replace failed; previous file restored when backup existed"), FinalPath);
		return LastOperationResult;
	}

	if (bBackupCreated)
	{
		PlatformFile.DeleteFile(*BackupPath);
	}

	bDirty = false;
	PGX_LOG_INFO(LogPGXVersionControl, TEXT("ChangelistStore: Saved %d changelists to disk."), Changelists.Num());
	SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Changelists saved"), FinalPath);
	return LastOperationResult;
}

TArray<FPGXChangelist> FPGXChangelistStore::GetChangelistsSnapshot() const
{
	FScopeLock Lock(&CriticalSection);
	return Changelists;
}

bool FPGXChangelistStore::TryGetChangelist(const FGuid& InGuid, FPGXChangelist& OutChangelist) const
{
	FScopeLock Lock(&CriticalSection);
	if (const FPGXChangelist* Found = FindChangelist(InGuid))
	{
		OutChangelist = *Found;
		return true;
	}
	return false;
}

FPGXVersionControlOperationResult FPGXChangelistStore::GetLastOperationResult() const
{
	FScopeLock Lock(&CriticalSection);
	return LastOperationResult;
}

const FPGXChangelist* FPGXChangelistStore::FindChangelist(const FGuid& InGuid) const
{
	return Changelists.FindByPredicate([&InGuid](const FPGXChangelist& CL) { return CL.Guid == InGuid; });
}

FPGXChangelist* FPGXChangelistStore::FindChangelistMutable(const FGuid& InGuid)
{
	return Changelists.FindByPredicate([&InGuid](const FPGXChangelist& CL) { return CL.Guid == InGuid; });
}

FGuid FPGXChangelistStore::CreateChangelist(const FString& InName, const FString& InDescription)
{
	const FString TrimmedName = InName.TrimStartAndEnd();
	FGuid CreatedGuid;

	{
		FScopeLock Lock(&CriticalSection);

		if (TrimmedName.IsEmpty())
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::EmptyName, TEXT("Changelist name is empty"));
			return FGuid();
		}

		FPGXChangelist CL;
		CL.Guid = FGuid::NewGuid();
		CreatedGuid = CL.Guid;
		CL.DisplayName = TrimmedName;
		CL.Description = InDescription;
		CL.bIsDefault = false;
		CL.CreatedAt = FDateTime::UtcNow();
		CL.ModifiedAt = CL.CreatedAt;

		Changelists.Add(MoveTemp(CL));
		bDirty = true;
		SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Changelist created"));
	}

	OnChangelistsChanged.Broadcast();
	return CreatedGuid;
}

bool FPGXChangelistStore::DeleteChangelist(const FGuid& InGuid)
{
	{
		FScopeLock Lock(&CriticalSection);

		const int32 Idx = Changelists.IndexOfByPredicate([&InGuid](const FPGXChangelist& CL) { return CL.Guid == InGuid; });
		if (Idx == INDEX_NONE)
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::InvalidChangelist, TEXT("Changelist not found"));
			return false;
		}
		if (Changelists[Idx].bIsDefault)
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::DefaultChangelistProtected, TEXT("Default changelist cannot be deleted"));
			return false;
		}

		// EN: Move orphaned files to default CL / ES: Mover archivos huerfanos al CL por defecto
		FPGXChangelist* DefaultCL = Changelists.FindByPredicate([](const FPGXChangelist& CL) { return CL.bIsDefault; });
		if (DefaultCL)
		{
			for (const FString& Path : Changelists[Idx].FilePaths)
			{
				DefaultCL->FilePaths.AddUnique(Path);
			}
			DefaultCL->ModifiedAt = FDateTime::UtcNow();
		}

		Changelists.RemoveAt(Idx);
		bDirty = true;
		SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Changelist deleted"));
	}

	OnChangelistsChanged.Broadcast();
	return true;
}

bool FPGXChangelistStore::RenameChangelist(const FGuid& InGuid, const FString& InNewName)
{
	const FString TrimmedName = InNewName.TrimStartAndEnd();
	{
		FScopeLock Lock(&CriticalSection);

		FPGXChangelist* CL = FindChangelistMutable(InGuid);
		if (!CL)
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::InvalidChangelist, TEXT("Changelist not found"));
			return false;
		}
		if (TrimmedName.IsEmpty())
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::EmptyName, TEXT("Changelist name is empty"));
			return false;
		}

		CL->DisplayName = TrimmedName;
		CL->ModifiedAt = FDateTime::UtcNow();
		bDirty = true;
		SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Changelist renamed"));
	}

	OnChangelistsChanged.Broadcast();
	return true;
}

bool FPGXChangelistStore::SetChangelistDescription(const FGuid& InGuid, const FString& InDescription)
{
	{
		FScopeLock Lock(&CriticalSection);

		FPGXChangelist* CL = FindChangelistMutable(InGuid);
		if (!CL)
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::InvalidChangelist, TEXT("Changelist not found"));
			return false;
		}

		CL->Description = InDescription;
		CL->ModifiedAt = FDateTime::UtcNow();
		bDirty = true;
		SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Changelist description updated"));
	}

	OnChangelistsChanged.Broadcast();
	return true;
}

bool FPGXChangelistStore::MoveFileToChangelist(const FString& InFilePath, const FGuid& InTargetGuid)
{
	const FString NormalizedPath = NormalizeTrackedFilePath(InFilePath);
	{
		FScopeLock Lock(&CriticalSection);

		FPGXChangelist* TargetCL = FindChangelistMutable(InTargetGuid);
		if (!TargetCL)
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::InvalidChangelist, TEXT("Target changelist not found"));
			return false;
		}
		if (NormalizedPath.IsEmpty())
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::EmptyFilePath, TEXT("File path is empty"));
			return false;
		}

		for (FPGXChangelist& CL : Changelists)
		{
			if (CL.Guid != InTargetGuid)
			{
				CL.FilePaths.Remove(NormalizedPath);
			}
		}

		TargetCL->FilePaths.AddUnique(NormalizedPath);
		TargetCL->ModifiedAt = FDateTime::UtcNow();
		bDirty = true;
		SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("File moved to changelist"), NormalizedPath);
	}

	OnChangelistsChanged.Broadcast();
	return true;
}

bool FPGXChangelistStore::RemoveFileFromChangelists(const FString& InFilePath)
{
	const FString NormalizedPath = NormalizeTrackedFilePath(InFilePath);
	bool bRemovedAny = false;

	{
		FScopeLock Lock(&CriticalSection);

		if (NormalizedPath.IsEmpty())
		{
			SetLastOperationResult(EPGXVersionControlOperationStatus::EmptyFilePath, TEXT("File path is empty"));
			return false;
		}

		for (FPGXChangelist& CL : Changelists)
		{
			if (CL.FilePaths.Remove(NormalizedPath) > 0)
			{
				CL.ModifiedAt = FDateTime::UtcNow();
				bRemovedAny = true;
			}
		}

		if (bRemovedAny)
		{
			bDirty = true;
			SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("File removed from changelists"), NormalizedPath);
		}
	}

	if (bRemovedAny)
	{
		OnChangelistsChanged.Broadcast();
	}
	return bRemovedAny;
}

bool FPGXChangelistStore::SyncPendingFiles(const TArray<FString>& InProviderPendingFiles)
{
	bool bAnyAdded = false;
	{
		FScopeLock Lock(&CriticalSection);

		EnsureDefaultChangelist();
		TSet<FString> AlreadyTracked;
		for (const FPGXChangelist& CL : Changelists)
		{
			for (const FString& ExistingPath : CL.FilePaths)
			{
				AlreadyTracked.Add(NormalizeTrackedFilePath(ExistingPath));
			}
		}

		FPGXChangelist* DefaultCL = Changelists.FindByPredicate([](const FPGXChangelist& CL) { return CL.bIsDefault; });
		if (DefaultCL)
		{
			for (const FString& RawFile : InProviderPendingFiles)
			{
				const FString NormalizedFile = NormalizeTrackedFilePath(RawFile);
				if (!NormalizedFile.IsEmpty() && !AlreadyTracked.Contains(NormalizedFile))
				{
					AlreadyTracked.Add(NormalizedFile);
					DefaultCL->FilePaths.Add(NormalizedFile);
					DefaultCL->ModifiedAt = FDateTime::UtcNow();
					bAnyAdded = true;
				}
			}
		}

		if (bAnyAdded)
		{
			bDirty = true;
			SetLastOperationResult(EPGXVersionControlOperationStatus::Success, TEXT("Synced pending provider files"));
		}
	}

	if (bAnyAdded)
	{
		OnChangelistsChanged.Broadcast();
	}
	return bAnyAdded;
}

FGuid FPGXChangelistStore::GetDefaultChangelistGuid() const
{
	FScopeLock Lock(&CriticalSection);
	const FPGXChangelist* DefaultCL = Changelists.FindByPredicate([](const FPGXChangelist& CL) { return CL.bIsDefault; });
	return DefaultCL ? DefaultCL->Guid : FGuid();
}

void FPGXChangelistStore::EnsureDefaultChangelist()
{
	const bool bHasDefault = Changelists.ContainsByPredicate([](const FPGXChangelist& CL) { return CL.bIsDefault; });
	if (!bHasDefault)
	{
		FPGXChangelist DefaultCL;
		DefaultCL.Guid = FGuid::NewGuid();
		DefaultCL.DisplayName = TEXT("Default");
		DefaultCL.Description = TEXT("");
		DefaultCL.bIsDefault = true;
		DefaultCL.CreatedAt = FDateTime::UtcNow();
		DefaultCL.ModifiedAt = DefaultCL.CreatedAt;
		Changelists.Insert(MoveTemp(DefaultCL), 0);
	}
}

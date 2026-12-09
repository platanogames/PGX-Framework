// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXSaveBackupManager.h"
#include "PGXSaveProvider.h"
#include "PGXSaveSerializer.h"
#include "HAL/CriticalSection.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Logging/PGXLogCategories.h"
#include "Logging/PGXLogMacros.h"

namespace PGXSaveBackupPrivate
{
	static FCriticalSection GTransactionLogMutex;
	static constexpr int32 MaxBackupsScanLimit = 10;
	static constexpr int32 MaxTransactionLogEntries = 200;

	FString GetChecksumSidecarPath(const FString& TargetPath)
	{
		return TargetPath + TEXT(".checksum");
	}

	bool ProviderOrDiskExists(const UPGXSaveProvider* Provider, const FString& Path)
	{
		return Provider ? Provider->DoesFileExist(Path) : IFileManager::Get().FileExists(*Path);
	}

	bool ProviderOrDiskRead(UPGXSaveProvider* Provider, const FString& Path, TArray<uint8>& OutBytes)
	{
		if (Provider)
		{
			return Provider->LoadBytes(Path, OutBytes);
		}
		OutBytes.Empty();
		const int64 Size = IFileManager::Get().FileSize(*Path);
		if (Size < 0 || Size > UPGXSaveSerializer::MaxSavePayloadBytes)
		{
			return false;
		}
		return FFileHelper::LoadFileToArray(OutBytes, *Path);
	}

	bool ProviderOrDiskWrite(UPGXSaveProvider* Provider, const FString& Path, const TArray<uint8>& Bytes)
	{
		if (Provider)
		{
			return Provider->SaveBytes(Path, Bytes);
		}
		const FString Dir = FPaths::GetPath(Path);
		if (!Dir.IsEmpty())
		{
			IFileManager::Get().MakeDirectory(*Dir, true);
		}
		const FString TempPath = Path + TEXT(".tmp.") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		if (!FFileHelper::SaveArrayToFile(Bytes, *TempPath))
		{
			IFileManager::Get().Delete(*TempPath, false, true);
			return false;
		}
		if (!IFileManager::Get().Move(*Path, *TempPath, true, true))
		{
			IFileManager::Get().Delete(*TempPath, false, true);
			return false;
		}
		return true;
	}

	bool ProviderOrDiskDelete(UPGXSaveProvider* Provider, const FString& Path)
	{
		if (Provider)
		{
			return Provider->DeleteFile(Path);
		}
		return IFileManager::Get().Delete(*Path, false, true);
	}

	bool ProviderOrDiskCopy(UPGXSaveProvider* Provider, const FString& DestPath, const FString& SourcePath)
	{
		if (Provider)
		{
			return Provider->CopyFile(DestPath, SourcePath);
		}
		TArray<uint8> Bytes;
		if (!ProviderOrDiskRead(nullptr, SourcePath, Bytes))
		{
			return false;
		}
		return ProviderOrDiskWrite(nullptr, DestPath, Bytes);
	}

	FString SanitizeField(const FString& Input)
	{
		FString Out = Input;
		Out.ReplaceInline(TEXT("|"), TEXT("_"));
		Out.ReplaceInline(TEXT("\r"), TEXT(" "));
		Out.ReplaceInline(TEXT("\n"), TEXT(" "));
		return Out;
	}

	bool RotateAndInstallBackup(
		UPGXSaveProvider* Provider,
		const FString& FilePath,
		int32 MaxBackups,
		const TArray<uint8>& NewBak1Body,
		const TArray<uint8>& NewBak1Checksum,
		bool bNewBak1HasChecksum)
	{
		if (MaxBackups <= 0)
		{
			return true;
		}

		// Pre-stage existing .bak.i into .bak.(i+1) AFTER verifying NewBak1 bytes are in hand.
		for (int32 i = MaxBackups; i >= 1; --i)
		{
			const FString CurrentBackup = FString::Printf(TEXT("%s.bak.%d"), *FilePath, i);
			const FString CurrentBakChecksum = GetChecksumSidecarPath(CurrentBackup);

			if (i == MaxBackups)
			{
				if (ProviderOrDiskExists(Provider, CurrentBackup))
				{
					ProviderOrDiskDelete(Provider, CurrentBackup);
				}
				if (ProviderOrDiskExists(Provider, CurrentBakChecksum))
				{
					ProviderOrDiskDelete(Provider, CurrentBakChecksum);
				}
			}
			else if (ProviderOrDiskExists(Provider, CurrentBackup))
			{
				const FString NextBackup = FString::Printf(TEXT("%s.bak.%d"), *FilePath, i + 1);
				const FString NextBakChecksum = GetChecksumSidecarPath(NextBackup);

				if (ProviderOrDiskCopy(Provider, NextBackup, CurrentBackup))
				{
					if (ProviderOrDiskExists(Provider, CurrentBakChecksum))
					{
						ProviderOrDiskCopy(Provider, NextBakChecksum, CurrentBakChecksum);
					}
					else if (ProviderOrDiskExists(Provider, NextBakChecksum))
					{
						ProviderOrDiskDelete(Provider, NextBakChecksum);
					}
				}
			}
		}

		const FString Bak1Path = FString::Printf(TEXT("%s.bak.1"), *FilePath);
		const FString Bak1ChecksumPath = GetChecksumSidecarPath(Bak1Path);

		if (!ProviderOrDiskWrite(Provider, Bak1Path, NewBak1Body))
		{
			if (IsInGameThread())
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Failed to write coherent backup .bak.1: %s"), *Bak1Path);
			}
			return false;
		}

		if (bNewBak1HasChecksum)
		{
			if (!ProviderOrDiskWrite(Provider, Bak1ChecksumPath, NewBak1Checksum))
			{
				ProviderOrDiskDelete(Provider, Bak1Path);
				if (IsInGameThread())
				{
					PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Failed to write coherent backup checksum: %s"), *Bak1ChecksumPath);
				}
				return false;
			}
		}
		else if (ProviderOrDiskExists(Provider, Bak1ChecksumPath))
		{
			ProviderOrDiskDelete(Provider, Bak1ChecksumPath);
		}

		return true;
	}
}

// ============================================================================
// EN: Backup operations
// ES: Operaciones de backup
// ============================================================================

bool FPGXSaveBackupManager::StageBackupSnapshot(
	UPGXSaveProvider* Provider,
	const FString& FilePath,
	TArray<uint8>& OutOldBody,
	TArray<uint8>& OutOldChecksum,
	bool& OutHasBody,
	bool& OutHasChecksum)
{
	OutOldBody.Empty();
	OutOldChecksum.Empty();
	OutHasBody = false;
	OutHasChecksum = false;

	if (!PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, FilePath))
	{
		return true;
	}

	if (!PGXSaveBackupPrivate::ProviderOrDiskRead(Provider, FilePath, OutOldBody))
	{
		return false;
	}
	OutHasBody = true;

	const FString ChecksumPath = PGXSaveBackupPrivate::GetChecksumSidecarPath(FilePath);
	if (PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, ChecksumPath))
	{
		if (PGXSaveBackupPrivate::ProviderOrDiskRead(Provider, ChecksumPath, OutOldChecksum))
		{
			OutHasChecksum = true;
		}
	}

	return true;
}

bool FPGXSaveBackupManager::CommitStagedBackup(
	UPGXSaveProvider* Provider,
	const FString& FilePath,
	int32 MaxBackups,
	const TArray<uint8>& OldBody,
	const TArray<uint8>& OldChecksum,
	bool bHasChecksum)
{
	if (OldBody.IsEmpty() || MaxBackups <= 0)
	{
		return true;
	}

	return PGXSaveBackupPrivate::RotateAndInstallBackup(
		Provider,
		FilePath,
		MaxBackups,
		OldBody,
		OldChecksum,
		bHasChecksum);
}

bool FPGXSaveBackupManager::CreateBackup(const FString& FilePath, int32 MaxBackups, UPGXSaveProvider* Provider)
{
	if (!PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, FilePath))
	{
		return true;
	}

	if (MaxBackups <= 0)
	{
		return true;
	}

	TArray<uint8> BodyBytes;
	TArray<uint8> ChecksumBytes;
	bool bHasBody = false;
	bool bHasChecksum = false;
	if (!StageBackupSnapshot(Provider, FilePath, BodyBytes, ChecksumBytes, bHasBody, bHasChecksum))
	{
		if (IsInGameThread())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Failed to read file before backup rotation (existing backups untouched): %s"), *FilePath);
		}
		return false;
	}

	if (!bHasBody)
	{
		return true;
	}

	return CommitStagedBackup(Provider, FilePath, MaxBackups, BodyBytes, ChecksumBytes, bHasChecksum);
}

bool FPGXSaveBackupManager::RestoreFromBackup(const FString& FilePath, UPGXSaveProvider* Provider, bool bRequireValidChecksum)
{
	const FString TargetChecksumPath = PGXSaveBackupPrivate::GetChecksumSidecarPath(FilePath);

	for (int32 i = 1; i <= PGXSaveBackupPrivate::MaxBackupsScanLimit; ++i)
	{
		const FString BackupPath = GetBackupPath(FilePath, i);
		if (!PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, BackupPath))
		{
			continue;
		}

		TArray<uint8> BackupBytes;
		if (!PGXSaveBackupPrivate::ProviderOrDiskRead(Provider, BackupPath, BackupBytes) || BackupBytes.IsEmpty())
		{
			if (IsInGameThread())
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Unreadable backup '%s' — trying older generation"), *BackupPath);
			}
			continue;
		}

		const FString BackupChecksumPath = PGXSaveBackupPrivate::GetChecksumSidecarPath(BackupPath);
		TArray<uint8> BackupChecksumBytes;
		const bool bHasBackupChecksum = PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, BackupChecksumPath)
			&& PGXSaveBackupPrivate::ProviderOrDiskRead(Provider, BackupChecksumPath, BackupChecksumBytes);

		if (bRequireValidChecksum)
		{
			if (!bHasBackupChecksum || BackupChecksumBytes.IsEmpty())
			{
				if (IsInGameThread())
				{
					PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Backup '%s' missing checksum sidecar — rejected"), *BackupPath);
				}
				continue;
			}

			const FUTF8ToTCHAR Converter(reinterpret_cast<const ANSICHAR*>(BackupChecksumBytes.GetData()), BackupChecksumBytes.Num());
			const FString ExactChecksumStr = FString(Converter.Length(), Converter.Get()).TrimStartAndEnd();
			if (!UPGXSaveSerializer::ValidateChecksum(BackupBytes, ExactChecksumStr))
			{
				if (IsInGameThread())
				{
					PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Backup '%s' failed checksum validation — trying older generation"), *BackupPath);
				}
				continue;
			}
		}

		if (!PGXSaveBackupPrivate::ProviderOrDiskWrite(Provider, FilePath, BackupBytes))
		{
			if (IsInGameThread())
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Failed to restore body from backup: %s"), *BackupPath);
			}
			return false;
		}

		if (bHasBackupChecksum)
		{
			if (!PGXSaveBackupPrivate::ProviderOrDiskWrite(Provider, TargetChecksumPath, BackupChecksumBytes))
			{
				if (IsInGameThread())
				{
					PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] Restored body but failed to restore checksum sidecar: %s"), *TargetChecksumPath);
				}
				return false;
			}
		}
		else if (PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, TargetChecksumPath))
		{
			PGXSaveBackupPrivate::ProviderOrDiskDelete(Provider, TargetChecksumPath);
		}

		if (IsInGameThread())
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("[BackupManager] Restored coherent backup generation %d: %s -> %s"),
				i, *BackupPath, *FilePath);
		}
		return true;
	}

	if (IsInGameThread())
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[BackupManager] No valid backup found for: %s"), *FilePath);
	}
	return false;
}

TArray<FString> FPGXSaveBackupManager::GetBackupFiles(const FString& FilePath, const UPGXSaveProvider* Provider)
{
	TArray<FString> Backups;

	for (int32 i = 1; i <= PGXSaveBackupPrivate::MaxBackupsScanLimit; ++i)
	{
		const FString BackupPath = GetBackupPath(FilePath, i);
		if (PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, BackupPath))
		{
			Backups.Add(BackupPath);
		}
	}

	return Backups;
}

void FPGXSaveBackupManager::CleanupAllBackups(const FString& FilePath, UPGXSaveProvider* Provider)
{
	for (int32 i = 1; i <= PGXSaveBackupPrivate::MaxBackupsScanLimit; ++i)
	{
		const FString BackupPath = GetBackupPath(FilePath, i);
		const FString BackupChecksumPath = PGXSaveBackupPrivate::GetChecksumSidecarPath(BackupPath);

		if (PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, BackupPath))
		{
			PGXSaveBackupPrivate::ProviderOrDiskDelete(Provider, BackupPath);
		}
		if (PGXSaveBackupPrivate::ProviderOrDiskExists(Provider, BackupChecksumPath))
		{
			PGXSaveBackupPrivate::ProviderOrDiskDelete(Provider, BackupChecksumPath);
		}
	}
}

// ============================================================================
// EN: Transaction log (local FConfigFile under mutex — never global GConfig)
// ES: Transaction log (FConfigFile local bajo mutex — nunca GConfig global)
// ============================================================================

void FPGXSaveBackupManager::LogTransaction(const FString& TransactionLogPath, const FPGXBackupEntry& Entry)
{
	if (TransactionLogPath.IsEmpty())
	{
		return;
	}

	FScopeLock Lock(&PGXSaveBackupPrivate::GTransactionLogMutex);

	const FString Section = TEXT("PGXSave.TransactionLog");
	FConfigFile LocalConfig;
	if (IFileManager::Get().FileExists(*TransactionLogPath))
	{
		LocalConfig.Read(TransactionLogPath);
	}

	TArray<FString> OrderedValues;
	if (const FConfigSection* ExistingSection = LocalConfig.FindSection(*Section))
	{
		TArray<TPair<FName, FString>> Pairs;
		Pairs.Reserve(ExistingSection->Num());
		for (const auto& Pair : *ExistingSection)
		{
			Pairs.Add({ Pair.Key, Pair.Value.GetValue() });
		}
		Pairs.Sort([](const TPair<FName, FString>& A, const TPair<FName, FString>& B)
		{
			return A.Key.LexicalLess(B.Key);
		});
		for (const auto& Pair : Pairs)
		{
			OrderedValues.Add(Pair.Value);
		}
	}

	const FString EntryStr = FString::Printf(TEXT("%s|%s|%s|%s|%s|%s"),
		*PGXSaveBackupPrivate::SanitizeField(Entry.SlotName),
		*Entry.Timestamp.ToIso8601(),
		*PGXSaveBackupPrivate::SanitizeField(Entry.Checksum),
		*OperationToString(Entry.Operation),
		*ResultToString(Entry.Result),
		*PGXSaveBackupPrivate::SanitizeField(Entry.FilePath));
	OrderedValues.Add(EntryStr);

	while (OrderedValues.Num() > PGXSaveBackupPrivate::MaxTransactionLogEntries)
	{
		OrderedValues.RemoveAt(0);
	}

	FString OutputContent = TEXT("[PGXSave.TransactionLog]\n");
	for (int32 i = 0; i < OrderedValues.Num(); ++i)
	{
		OutputContent += FString::Printf(TEXT("Entry_%04d=%s\n"), i + 1, *OrderedValues[i]);
	}

	const FString Dir = FPaths::GetPath(TransactionLogPath);
	if (!Dir.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*Dir, true);
	}
	FFileHelper::SaveStringToFile(OutputContent, *TransactionLogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

TArray<FPGXBackupEntry> FPGXSaveBackupManager::GetTransactionHistory(const FString& TransactionLogPath, int32 MaxEntries)
{
	TArray<FPGXBackupEntry> Entries;

	if (TransactionLogPath.IsEmpty())
	{
		return Entries;
	}

	FScopeLock Lock(&PGXSaveBackupPrivate::GTransactionLogMutex);

	if (!IFileManager::Get().FileExists(*TransactionLogPath))
	{
		return Entries;
	}

	const FString Section = TEXT("PGXSave.TransactionLog");
	FConfigFile LocalConfig;
	LocalConfig.Read(TransactionLogPath);

	const FConfigSection* ConfigSection = LocalConfig.FindSection(*Section);
	if (!ConfigSection)
	{
		return Entries;
	}

	TArray<TPair<FName, FString>> SortedPairs;
	for (const auto& Pair : *ConfigSection)
	{
		SortedPairs.Add({ Pair.Key, Pair.Value.GetValue() });
	}
	SortedPairs.Sort([](const TPair<FName, FString>& A, const TPair<FName, FString>& B)
	{
		return A.Key.LexicalLess(B.Key);
	});

	for (const auto& Pair : SortedPairs)
	{
		const FString& EntryStr = Pair.Value;

		TArray<FString> Parts;
		EntryStr.ParseIntoArray(Parts, TEXT("|"), /*bCullEmpty=*/ false);

		if (Parts.Num() >= 6)
		{
			FPGXBackupEntry Entry;
			Entry.SlotName = Parts[0];
			FDateTime::ParseIso8601(*Parts[1], Entry.Timestamp);
			Entry.Checksum = Parts[2];
			Entry.Operation = StringToOperation(Parts[3]);
			Entry.Result = StringToResult(Parts[4]);
			Entry.FilePath = Parts[5];
			Entries.Add(Entry);
		}
	}

	Algo::Reverse(Entries);

	if (MaxEntries > 0 && Entries.Num() > MaxEntries)
	{
		Entries.SetNum(MaxEntries);
	}

	return Entries;
}

FString FPGXSaveBackupManager::ResolveTransactionLogPath(const FString& ContextDirectoryPath)
{
	return FPaths::Combine(ContextDirectoryPath, TEXT("_Transactions.ini"));
}

// ============================================================================
// EN: Internal helpers
// ES: Helpers internos
// ============================================================================

FString FPGXSaveBackupManager::GetBackupPath(const FString& OriginalPath, int32 BackupIndex)
{
	return FString::Printf(TEXT("%s.bak.%d"), *OriginalPath, BackupIndex);
}

FString FPGXSaveBackupManager::OperationToString(EPGXSaveOperation Operation)
{
	switch (Operation)
	{
	case EPGXSaveOperation::Save:		return TEXT("Save");
	case EPGXSaveOperation::Load:		return TEXT("Load");
	case EPGXSaveOperation::Delete:		return TEXT("Delete");
	case EPGXSaveOperation::Copy:		return TEXT("Copy");
	case EPGXSaveOperation::QuickSave:	return TEXT("QuickSave");
	case EPGXSaveOperation::QuickLoad:	return TEXT("QuickLoad");
	case EPGXSaveOperation::AutoSave:	return TEXT("AutoSave");
	default:							return TEXT("Unknown");
	}
}

EPGXSaveOperation FPGXSaveBackupManager::StringToOperation(const FString& Str)
{
	if (Str == TEXT("Save"))		return EPGXSaveOperation::Save;
	if (Str == TEXT("Load"))		return EPGXSaveOperation::Load;
	if (Str == TEXT("Delete"))		return EPGXSaveOperation::Delete;
	if (Str == TEXT("Copy"))		return EPGXSaveOperation::Copy;
	if (Str == TEXT("QuickSave"))	return EPGXSaveOperation::QuickSave;
	if (Str == TEXT("QuickLoad"))	return EPGXSaveOperation::QuickLoad;
	if (Str == TEXT("AutoSave"))	return EPGXSaveOperation::AutoSave;
	return EPGXSaveOperation::Save;
}

FString FPGXSaveBackupManager::ResultToString(EPGXSaveResult Result)
{
	switch (Result)
	{
	case EPGXSaveResult::Success:			return TEXT("Success");
	case EPGXSaveResult::Failed:			return TEXT("Failed");
	case EPGXSaveResult::SlotNotFound:		return TEXT("SlotNotFound");
	case EPGXSaveResult::SlotFull:			return TEXT("SlotFull");
	case EPGXSaveResult::Corrupted:			return TEXT("Corrupted");
	case EPGXSaveResult::VersionMismatch:	return TEXT("VersionMismatch");
	case EPGXSaveResult::InProgress:		return TEXT("InProgress");
	case EPGXSaveResult::Cancelled:			return TEXT("Cancelled");
	case EPGXSaveResult::ProviderError:		return TEXT("ProviderError");
	case EPGXSaveResult::DomainNotFound:	return TEXT("DomainNotFound");
	case EPGXSaveResult::ContextNotFound:	return TEXT("ContextNotFound");
	default:								return TEXT("Unknown");
	}
}

EPGXSaveResult FPGXSaveBackupManager::StringToResult(const FString& Str)
{
	if (Str == TEXT("Success"))			return EPGXSaveResult::Success;
	if (Str == TEXT("Failed"))			return EPGXSaveResult::Failed;
	if (Str == TEXT("SlotNotFound"))		return EPGXSaveResult::SlotNotFound;
	if (Str == TEXT("SlotFull"))			return EPGXSaveResult::SlotFull;
	if (Str == TEXT("Corrupted"))		return EPGXSaveResult::Corrupted;
	if (Str == TEXT("VersionMismatch"))	return EPGXSaveResult::VersionMismatch;
	if (Str == TEXT("InProgress"))		return EPGXSaveResult::InProgress;
	if (Str == TEXT("Cancelled"))		return EPGXSaveResult::Cancelled;
	if (Str == TEXT("ProviderError"))	return EPGXSaveResult::ProviderError;
	if (Str == TEXT("DomainNotFound"))	return EPGXSaveResult::DomainNotFound;
	if (Str == TEXT("ContextNotFound"))	return EPGXSaveResult::ContextNotFound;
	return EPGXSaveResult::Failed;
}

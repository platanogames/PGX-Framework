// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXSaveProvider_Default.h"
#include "PGXSaveSerializer.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Logging/PGXLogCategories.h"
#include "Logging/PGXLogMacros.h"

// EN: Default platform save provider implementation using standard UE atomic file I/O
// ES: Implementacion del provider por defecto usando I/O atomico de archivos estandar de UE

bool UPGXSaveProvider_Default::SaveBytes(const FString& FilePath, const TArray<uint8>& Bytes)
{
	if (FilePath.IsEmpty())
	{
		return false;
	}

	const FString ParentDir = FPaths::GetPath(FilePath);
	if (!ParentDir.IsEmpty())
	{
		EnsureDirectoryExists(ParentDir);
	}

	const FString TempPath = FString::Printf(TEXT("%s.tmp.%s"),
		*FilePath, *FGuid::NewGuid().ToString(EGuidFormats::Digits));

	if (!FFileHelper::SaveArrayToFile(Bytes, *TempPath))
	{
		IFileManager::Get().Delete(*TempPath, /*bRequireExists=*/ false, /*bEvenReadOnly=*/ true);
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Provider_Default] Failed to write %d bytes to temp file: %s"),
				Bytes.Num(), *TempPath);
		}
		return false;
	}

	if (!IFileManager::Get().Move(*FilePath, *TempPath, /*bReplace=*/ true, /*bEvenIfReadOnly=*/ true))
	{
		IFileManager::Get().Delete(*TempPath, /*bRequireExists=*/ false, /*bEvenReadOnly=*/ true);
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Provider_Default] Failed atomic move into target file: %s"), *FilePath);
		}
		return false;
	}

	return true;
}

bool UPGXSaveProvider_Default::LoadBytes(const FString& FilePath, TArray<uint8>& OutBytes)
{
	OutBytes.Empty();

	if (FilePath.IsEmpty())
	{
		return false;
	}

	const int64 FileSize = IFileManager::Get().FileSize(*FilePath);
	if (FileSize < 0)
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Provider_Default] Failed to read missing file: %s"), *FilePath);
		}
		return false;
	}

	if (FileSize > UPGXSaveSerializer::MaxSavePayloadBytes)
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Provider_Default] Rejected oversized file (%lld bytes > limit %d): %s"),
				FileSize, UPGXSaveSerializer::MaxSavePayloadBytes, *FilePath);
		}
		return false;
	}

	if (!FFileHelper::LoadFileToArray(OutBytes, *FilePath))
	{
		OutBytes.Empty();
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Provider_Default] Failed to read from: %s"), *FilePath);
		}
		return false;
	}
	return true;
}

bool UPGXSaveProvider_Default::DeleteFile(const FString& FilePath)
{
	if (!IFileManager::Get().Delete(*FilePath, /*bRequireExists=*/ false, /*bEvenReadOnly=*/ true))
	{
		if (IsInGameThread())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[Provider_Default] Failed to delete: %s"), *FilePath);
		}
		return false;
	}
	return true;
}

bool UPGXSaveProvider_Default::DoesFileExist(const FString& FilePath) const
{
	return IFileManager::Get().FileExists(*FilePath);
}

int64 UPGXSaveProvider_Default::GetFileSize(const FString& FilePath) const
{
	return IFileManager::Get().FileSize(*FilePath);
}

bool UPGXSaveProvider_Default::CopyFile(const FString& DestPath, const FString& SourcePath)
{
	TArray<uint8> Bytes;
	if (!LoadBytes(SourcePath, Bytes))
	{
		return false;
	}
	return SaveBytes(DestPath, Bytes);
}

bool UPGXSaveProvider_Default::DeleteDirectoryIfEmpty(const FString& DirectoryPath)
{
	if (DirectoryPath.IsEmpty() || !IFileManager::Get().DirectoryExists(*DirectoryPath))
	{
		return true;
	}

	TArray<FString> Entries;
	IFileManager::Get().FindFiles(Entries, *FPaths::Combine(DirectoryPath, TEXT("*")), /*bFiles=*/ true, /*bDirectories=*/ true);
	if (!Entries.IsEmpty())
	{
		return true;
	}

	return IFileManager::Get().DeleteDirectory(*DirectoryPath, /*bRequireExists=*/ false, /*bTree=*/ false);
}

TArray<FString> UPGXSaveProvider_Default::GetFilesInDirectory(const FString& DirectoryPath, const FString& Extension) const
{
	TArray<FString> FoundFiles;

	const FString SearchPattern = Extension.IsEmpty()
		? FPaths::Combine(DirectoryPath, TEXT("*"))
		: FPaths::Combine(DirectoryPath, TEXT("*") + Extension);

	IFileManager::Get().FindFiles(FoundFiles, *SearchPattern, /*bFiles=*/ true, /*bDirectories=*/ false);

	// EN: FindFiles returns relative names — convert to full paths
	// ES: FindFiles retorna nombres relativos — convertir a paths completos
	for (FString& File : FoundFiles)
	{
		File = FPaths::Combine(DirectoryPath, File);
	}

	return FoundFiles;
}

bool UPGXSaveProvider_Default::EnsureDirectoryExists(const FString& DirectoryPath)
{
	if (!IFileManager::Get().DirectoryExists(*DirectoryPath))
	{
		return IFileManager::Get().MakeDirectory(*DirectoryPath, /*bTree=*/ true);
	}
	return true;
}

int64 UPGXSaveProvider_Default::GetDiskSpaceAvailable() const
{
	uint64 TotalBytes = 0;
	uint64 FreeBytes = 0;

	if (FPlatformMisc::GetDiskTotalAndFreeSpace(FPaths::ProjectSavedDir(), TotalBytes, FreeBytes))
	{
		return static_cast<int64>(FreeBytes);
	}

	return -1;
}

FString UPGXSaveProvider_Default::GetBaseSaveDirectory() const
{
	return FPaths::ProjectSavedDir();
}

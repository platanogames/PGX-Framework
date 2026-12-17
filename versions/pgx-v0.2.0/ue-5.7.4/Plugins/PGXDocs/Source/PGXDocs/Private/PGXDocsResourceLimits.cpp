// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocsResourceLimits.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"

bool PGXDocs::ResourceLimits::TryLoadTextFile(
	const FString& FilePath,
	int64 MaxBytes,
	FString& OutText,
	int64* OutFileSize)
{
	OutText.Reset();
	if (OutFileSize)
	{
		*OutFileSize = INDEX_NONE;
	}

	if (FilePath.IsEmpty() || MaxBytes < 0)
	{
		return false;
	}

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	TUniquePtr<IFileHandle> FileHandle(PlatformFile.OpenRead(*FilePath));
	if (!FileHandle.IsValid())
	{
		return false;
	}

	const int64 FileSize = FileHandle->Size();
	if (OutFileSize)
	{
		*OutFileSize = FileSize;
	}
	if (FileSize < 0 || FileSize > MaxBytes || FileSize > static_cast<int64>(MAX_int32))
	{
		return false;
	}

	if (FileSize == 0)
	{
		return true;
	}

	TArray<uint8> Buffer;
	Buffer.SetNumUninitialized(static_cast<int32>(FileSize));
	if (!FileHandle->Read(Buffer.GetData(), FileSize) || FileHandle->Size() != FileSize)
	{
		return false;
	}

	FFileHelper::BufferToString(OutText, Buffer.GetData(), Buffer.Num());
	return true;
}

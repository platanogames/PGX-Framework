// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXSaveSerializer.h"
#include "PGXSaveGame.h"
#include "PGXSaveConfig.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Compression.h"
#include "Misc/CRC.h"
#include "Misc/Paths.h"
#include "Path/PGXPathResolver.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/Package.h"
#include "HAL/PlatformAtomics.h"
#include "Logging/PGXLogCategories.h"
#include "Logging/PGXLogMacros.h"

namespace PGXSaveSerializerPrivate
{
	static constexpr uint8 PGXS_Magic[4] = { 'P', 'G', 'X', 'S' };
	static constexpr uint8 PGXC_Magic[4] = { 'P', 'G', 'X', 'C' };
	static constexpr uint8 UE_SaveGame_Magic[4] = { 'G', 'V', 'A', 'S' }; // UE_SAVEGAME_FILE_TYPE_TAG = 0x53415647 LE ("GVAS")
	static constexpr uint8 PGXS_FormatVersion = 1;
	static constexpr uint8 PGXC_FormatVersion = 1;
	static constexpr uint8 PGXS_Flag_Compressed = 0x01;
	static constexpr int32 PGXS_MinHeaderBytes = 14; // 4 magic + 1 ver + 1 flags + 4 uncompSize + 4 classLen
	static constexpr int32 PGXC_HeaderBytes = 9;     // 4 magic + 1 ver + 4 uncompSize
	static constexpr int32 MaxClassPathUtf8Bytes = 512;

	static volatile int32 GSessionSlotSequence = 0;

	void WriteUInt32LE(uint8* Dest, uint32 Value)
	{
		Dest[0] = static_cast<uint8>(Value & 0xFFu);
		Dest[1] = static_cast<uint8>((Value >> 8) & 0xFFu);
		Dest[2] = static_cast<uint8>((Value >> 16) & 0xFFu);
		Dest[3] = static_cast<uint8>((Value >> 24) & 0xFFu);
	}

	uint32 ReadUInt32LE(const uint8* Src)
	{
		return static_cast<uint32>(Src[0])
			| (static_cast<uint32>(Src[1]) << 8)
			| (static_cast<uint32>(Src[2]) << 16)
			| (static_cast<uint32>(Src[3]) << 24);
	}

	bool HasMagic(const TArray<uint8>& Bytes, const uint8(&Magic)[4])
	{
		return Bytes.Num() >= 4
			&& Bytes[0] == Magic[0]
			&& Bytes[1] == Magic[1]
			&& Bytes[2] == Magic[2]
			&& Bytes[3] == Magic[3];
	}

	bool IsValidZlibHeader(const uint8* CompressedPtr, int32 CompressedLen)
	{
		if (!CompressedPtr || CompressedLen < 2)
		{
			return false;
		}
		const uint8 Cmf = CompressedPtr[0];
		const uint8 Flg = CompressedPtr[1];
		if ((Cmf & 0x0F) != 8)
		{
			return false;
		}
		if ((Cmf >> 4) > 7)
		{
			return false;
		}
		const uint32 Check = (static_cast<uint32>(Cmf) << 8) | static_cast<uint32>(Flg);
		return (Check % 31u) == 0u;
	}

	bool DecompressRawZlibBounded(const uint8* CompressedPtr, int32 CompressedSize, uint32 DeclaredUncompressedSize, TArray<uint8>& OutBytes, FString& OutError)
	{
		OutBytes.Empty();

		if (!CompressedPtr || CompressedSize <= 0)
		{
			OutError = TEXT("Empty compressed buffer");
			return false;
		}
		if (CompressedSize > UPGXSaveSerializer::MaxSavePayloadBytes)
		{
			OutError = FString::Printf(TEXT("Compressed size %d exceeds maximum %d"), CompressedSize, UPGXSaveSerializer::MaxSavePayloadBytes);
			return false;
		}
		if (DeclaredUncompressedSize == 0 || DeclaredUncompressedSize > static_cast<uint32>(UPGXSaveSerializer::MaxSavePayloadBytes))
		{
			OutError = FString::Printf(TEXT("Declared uncompressed size %u exceeds safe bounds (1..%d)"),
				DeclaredUncompressedSize, UPGXSaveSerializer::MaxSavePayloadBytes);
			return false;
		}
		if (DeclaredUncompressedSize > static_cast<uint32>(UPGXSaveSerializer::SmallCompressionBypassBytes))
		{
			const uint64 MaxExpanded = static_cast<uint64>(CompressedSize) * static_cast<uint64>(UPGXSaveSerializer::MaxCompressionExpansionRatio);
			if (static_cast<uint64>(DeclaredUncompressedSize) > MaxExpanded)
			{
				OutError = FString::Printf(TEXT("Decompression expansion ratio rejected (compressed=%d, declared=%u)"),
					CompressedSize, DeclaredUncompressedSize);
				return false;
			}
		}
		if (!IsValidZlibHeader(CompressedPtr, CompressedSize))
		{
			OutError = TEXT("Invalid zlib stream header");
			return false;
		}

		OutBytes.SetNumUninitialized(static_cast<int32>(DeclaredUncompressedSize));
		if (!FCompression::UncompressMemory(
			NAME_Zlib,
			OutBytes.GetData(),
			static_cast<int32>(DeclaredUncompressedSize),
			CompressedPtr,
			CompressedSize))
		{
			OutBytes.Empty();
			OutError = FString::Printf(TEXT("Zlib decompression failed (compressed=%d, expected=%u)"),
				CompressedSize, DeclaredUncompressedSize);
			return false;
		}

		return true;
	}

	bool ValidateDeclaredClassCompatibility(const FString& PayloadClassPath, const TSubclassOf<UPGXSaveGame>& ExpectedClass, FString& OutError)
	{
		if (PayloadClassPath.IsEmpty() || PayloadClassPath.Len() > MaxClassPathUtf8Bytes)
		{
			OutError = TEXT("Missing or invalid declared SaveGame class path in header");
			return false;
		}

		if (PayloadClassPath == ExpectedClass->GetPathName())
		{
			return true;
		}

		UClass* ResolvedPayloadClass = FindObject<UClass>(nullptr, *PayloadClassPath);
		if (!ResolvedPayloadClass)
		{
			OutError = FString::Printf(TEXT("Declared SaveGame class '%s' is not loaded or does not match expected '%s'"),
				*PayloadClassPath, *ExpectedClass->GetName());
			return false;
		}

		if (!UPGXSaveSerializer::IsValidSaveGameClass(ResolvedPayloadClass))
		{
			OutError = FString::Printf(TEXT("Declared class '%s' is not a concrete UPGXSaveGame subclass"), *PayloadClassPath);
			return false;
		}

		if (!ResolvedPayloadClass->IsChildOf(ExpectedClass.Get()))
		{
			OutError = FString::Printf(TEXT("SaveGame class mismatch: payload='%s', expected='%s'"),
				*ResolvedPayloadClass->GetName(), *ExpectedClass->GetName());
			return false;
		}

		return true;
	}

	FString CombineWithDedupBase(const FString& BasePath, const FString& BaseDirectory, const FString& IsolationSubdir, const FString& ContextDir)
	{
		FString NormalizedBase = BasePath;
		FPaths::NormalizeDirectoryName(NormalizedBase);

		FString NormalizedBaseDir = BaseDirectory;
		NormalizedBaseDir.TrimStartAndEndInline();
		NormalizedBaseDir.ReplaceInline(TEXT("\\"), TEXT("/"));
		NormalizedBaseDir.RemoveFromStart(TEXT("/"));
		NormalizedBaseDir.RemoveFromEnd(TEXT("/"));
		if (NormalizedBaseDir.IsEmpty())
		{
			NormalizedBaseDir = TEXT("SaveGames");
		}

		const bool bAlreadyHasBaseDir = !NormalizedBase.IsEmpty()
			&& (NormalizedBase.EndsWith(TEXT("/") + NormalizedBaseDir, ESearchCase::IgnoreCase)
				|| NormalizedBase.Equals(NormalizedBaseDir, ESearchCase::IgnoreCase));

		FString Root = bAlreadyHasBaseDir
			? NormalizedBase
			: FPaths::Combine(NormalizedBase, NormalizedBaseDir);

		if (!IsolationSubdir.IsEmpty())
		{
			Root = FPaths::Combine(Root, IsolationSubdir);
		}

		return FPaths::Combine(Root, ContextDir);
	}
}

// ============================================================================
// EN: Validation helpers
// ES: Helpers de validacion
// ============================================================================

bool UPGXSaveSerializer::IsValidSaveGameClass(const UClass* CandidateClass)
{
	if (!CandidateClass)
	{
		return false;
	}
	if (CandidateClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return false;
	}
	return CandidateClass->IsChildOf(UPGXSaveGame::StaticClass())
		&& CandidateClass->IsChildOf(USaveGame::StaticClass());
}

bool UPGXSaveSerializer::IsValidSlotName(const FString& SlotName, FString* OutReason)
{
	auto Fail = [OutReason](const FString& Reason) -> bool
	{
		if (OutReason)
		{
			*OutReason = Reason;
		}
		return false;
	};

	if (SlotName.IsEmpty())
	{
		return Fail(TEXT("Slot name is empty"));
	}

	const FString Trimmed = SlotName.TrimStartAndEnd();
	if (Trimmed.IsEmpty() || Trimmed != SlotName)
	{
		return Fail(TEXT("Slot name cannot be whitespace or contain leading/trailing spaces"));
	}

	if (SlotName.Len() > 128)
	{
		return Fail(TEXT("Slot name exceeds 128 character limit"));
	}

	if (SlotName == TEXT(".") || SlotName == TEXT("..") || SlotName.Contains(TEXT("..")))
	{
		return Fail(TEXT("Slot name cannot contain path traversal segments"));
	}

	if (SlotName.EndsWith(TEXT(".")))
	{
		return Fail(TEXT("Slot name cannot end with a period"));
	}

	static const TCHAR* ForbiddenChars = TEXT("/\\:*?\"<>|");
	for (const TCHAR Ch : SlotName)
	{
		if (static_cast<uint32>(Ch) < 32u || FCString::Strchr(ForbiddenChars, Ch) != nullptr)
		{
			return Fail(TEXT("Slot name contains forbidden path characters"));
		}
	}

	static const TCHAR* ReservedWindowsNames[] =
	{
		TEXT("CON"), TEXT("PRN"), TEXT("AUX"), TEXT("NUL"),
		TEXT("COM1"), TEXT("COM2"), TEXT("COM3"), TEXT("COM4"), TEXT("COM5"),
		TEXT("COM6"), TEXT("COM7"), TEXT("COM8"), TEXT("COM9"),
		TEXT("LPT1"), TEXT("LPT2"), TEXT("LPT3"), TEXT("LPT4"), TEXT("LPT5"),
		TEXT("LPT6"), TEXT("LPT7"), TEXT("LPT8"), TEXT("LPT9")
	};
	for (const TCHAR* Reserved : ReservedWindowsNames)
	{
		if (SlotName.Equals(Reserved, ESearchCase::IgnoreCase))
		{
			return Fail(TEXT("Slot name is a reserved OS device identifier"));
		}
	}

	const FString Sanitized = FPGXPathResolver::SanitizePathComponent(SlotName);
	if (Sanitized != SlotName)
	{
		return Fail(TEXT("Slot name failed path component sanitization"));
	}

	return true;
}

// ============================================================================
// EN: Serialization
// ES: Serializacion
// ============================================================================

bool UPGXSaveSerializer::SerializeToMemory(UPGXSaveGame* SaveGame, TArray<uint8>& OutBytes)
{
	if (!IsValid(SaveGame))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] SerializeToMemory: SaveGame is null or invalid"));
		}
		return false;
	}

	if (!IsValidSaveGameClass(SaveGame->GetClass()))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] SerializeToMemory: invalid SaveGame class '%s'"),
				*SaveGame->GetClass()->GetName());
		}
		return false;
	}

	OutBytes.Empty();

	if (!UGameplayStatics::SaveGameToMemory(SaveGame, OutBytes))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] SerializeToMemory failed for class: %s"),
				*SaveGame->GetClass()->GetName());
		}
		return false;
	}

	return true;
}

bool UPGXSaveSerializer::SerializeForStorage(UPGXSaveGame* SaveGame, bool bCompress, TArray<uint8>& OutBytes, FString* OutError)
{
	OutBytes.Empty();

	TArray<uint8> RawSaveBytes;
	if (!SerializeToMemory(SaveGame, RawSaveBytes))
	{
		if (OutError)
		{
			*OutError = TEXT("SerializeToMemory failed");
		}
		return false;
	}

	if (RawSaveBytes.Num() <= 0 || RawSaveBytes.Num() > MaxSavePayloadBytes)
	{
		if (OutError)
		{
			*OutError = FString::Printf(TEXT("Serialized save size %d exceeds maximum %d bytes"), RawSaveBytes.Num(), MaxSavePayloadBytes);
		}
		return false;
	}

	const FTCHARToUTF8 ClassUtf8(*SaveGame->GetClass()->GetPathName());
	const int32 ClassLen = ClassUtf8.Length();
	if (ClassLen <= 0 || ClassLen > PGXSaveSerializerPrivate::MaxClassPathUtf8Bytes)
	{
		if (OutError)
		{
			*OutError = TEXT("SaveGame class path length out of bounds");
		}
		return false;
	}

	TArray<uint8> PayloadStorage;
	uint8 Flags = 0;
	if (bCompress)
	{
		const int32 MaxCompBound = FCompression::CompressMemoryBound(NAME_Zlib, RawSaveBytes.Num());
		PayloadStorage.SetNumUninitialized(MaxCompBound);
		int32 CompressedSize = MaxCompBound;
		if (!FCompression::CompressMemory(
			NAME_Zlib,
			PayloadStorage.GetData(), CompressedSize,
			RawSaveBytes.GetData(), RawSaveBytes.Num()))
		{
			if (OutError)
			{
				*OutError = TEXT("Compression failed during storage container encoding");
			}
			return false;
		}
		PayloadStorage.SetNum(CompressedSize);
		Flags |= PGXSaveSerializerPrivate::PGXS_Flag_Compressed;
	}
	else
	{
		PayloadStorage = MoveTemp(RawSaveBytes);
	}

	const uint32 RawSizeLE = Flags & PGXSaveSerializerPrivate::PGXS_Flag_Compressed
		? static_cast<uint32>(RawSaveBytes.Num())
		: static_cast<uint32>(PayloadStorage.Num());
	if (RawSizeLE == 0 || PayloadStorage.Num() > MaxSavePayloadBytes)
	{
		if (OutError)
		{
			*OutError = TEXT("Encoded storage payload exceeds size bounds");
		}
		return false;
	}

	const int32 TotalSize = PGXSaveSerializerPrivate::PGXS_MinHeaderBytes + ClassLen + PayloadStorage.Num();
	if (TotalSize > MaxSavePayloadBytes)
	{
		if (OutError)
		{
			*OutError = FString::Printf(TEXT("Total container size %d exceeds maximum %d bytes"), TotalSize, MaxSavePayloadBytes);
		}
		return false;
	}

	OutBytes.SetNumUninitialized(TotalSize);
	uint8* Cursor = OutBytes.GetData();
	FMemory::Memcpy(Cursor, PGXSaveSerializerPrivate::PGXS_Magic, 4);
	Cursor[4] = PGXSaveSerializerPrivate::PGXS_FormatVersion;
	Cursor[5] = Flags;
	PGXSaveSerializerPrivate::WriteUInt32LE(Cursor + 6, RawSizeLE);
	PGXSaveSerializerPrivate::WriteUInt32LE(Cursor + 10, static_cast<uint32>(ClassLen));
	FMemory::Memcpy(Cursor + PGXSaveSerializerPrivate::PGXS_MinHeaderBytes, ClassUtf8.Get(), ClassLen);
	FMemory::Memcpy(Cursor + PGXSaveSerializerPrivate::PGXS_MinHeaderBytes + ClassLen, PayloadStorage.GetData(), PayloadStorage.Num());

	return true;
}

UPGXSaveGame* UPGXSaveSerializer::DeserializeFromMemory(const TArray<uint8>& Bytes)
{
	return DeserializeFromMemory(Bytes, UPGXSaveGame::StaticClass(), FGameplayTag(), nullptr);
}

UPGXSaveGame* UPGXSaveSerializer::DeserializeFromMemory(
	const TArray<uint8>& Bytes,
	TSubclassOf<UPGXSaveGame> ExpectedClass,
	FGameplayTag ExpectedDomainTag,
	FString* OutFailureReason)
{
	auto Fail = [OutFailureReason](const FString& Reason) -> UPGXSaveGame*
	{
		if (OutFailureReason)
		{
			*OutFailureReason = Reason;
		}
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] DeserializeFromMemory: %s"), *Reason);
		}
		return nullptr;
	};

	if (!IsValidSaveGameClass(ExpectedClass.Get()))
	{
		return Fail(TEXT("Expected SaveGameClass is null, abstract, or does not derive from UPGXSaveGame"));
	}

	if (Bytes.Num() <= 4)
	{
		return Fail(TEXT("Byte array is empty or too small"));
	}

	if (Bytes.Num() > MaxSavePayloadBytes)
	{
		return Fail(FString::Printf(TEXT("Byte array size %d exceeds maximum %d bytes"), Bytes.Num(), MaxSavePayloadBytes));
	}

	const TArray<uint8>* BytesToLoad = &Bytes;
	TArray<uint8> UnwrappedBytes;

	if (PGXSaveSerializerPrivate::HasMagic(Bytes, PGXSaveSerializerPrivate::PGXS_Magic))
	{
		if (Bytes.Num() < PGXSaveSerializerPrivate::PGXS_MinHeaderBytes)
		{
			return Fail(TEXT("Truncated PGXS container header"));
		}

		const uint8 Version = Bytes[4];
		const uint8 Flags = Bytes[5];
		const uint32 DeclaredUncompressedSize = PGXSaveSerializerPrivate::ReadUInt32LE(Bytes.GetData() + 6);
		const uint32 ClassPathLen = PGXSaveSerializerPrivate::ReadUInt32LE(Bytes.GetData() + 10);

		if (Version != PGXSaveSerializerPrivate::PGXS_FormatVersion)
		{
			return Fail(FString::Printf(TEXT("Unsupported PGXS container version %u"), Version));
		}

		if (ClassPathLen == 0 || ClassPathLen > static_cast<uint32>(PGXSaveSerializerPrivate::MaxClassPathUtf8Bytes))
		{
			return Fail(FString::Printf(TEXT("Invalid PGXS class path length %u"), ClassPathLen));
		}

		const int64 PayloadOffset = static_cast<int64>(PGXSaveSerializerPrivate::PGXS_MinHeaderBytes) + static_cast<int64>(ClassPathLen);
		if (PayloadOffset >= Bytes.Num())
		{
			return Fail(TEXT("Truncated PGXS payload after class path"));
		}

		const FUTF8ToTCHAR ClassConverter(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + PGXSaveSerializerPrivate::PGXS_MinHeaderBytes), static_cast<int32>(ClassPathLen));
		const FString DeclaredClassPath(ClassConverter.Length(), ClassConverter.Get());

		FString ClassErr;
		if (!PGXSaveSerializerPrivate::ValidateDeclaredClassCompatibility(DeclaredClassPath, ExpectedClass, ClassErr))
		{
			return Fail(ClassErr);
		}

		const uint8* PayloadPtr = Bytes.GetData() + PayloadOffset;
		const int32 PayloadLen = Bytes.Num() - static_cast<int32>(PayloadOffset);

		if ((Flags & PGXSaveSerializerPrivate::PGXS_Flag_Compressed) != 0)
		{
			FString DecompErr;
			if (!PGXSaveSerializerPrivate::DecompressRawZlibBounded(PayloadPtr, PayloadLen, DeclaredUncompressedSize, UnwrappedBytes, DecompErr))
			{
				return Fail(DecompErr);
			}
		}
		else
		{
			if (DeclaredUncompressedSize != static_cast<uint32>(PayloadLen))
			{
				return Fail(FString::Printf(TEXT("Uncompressed payload length mismatch (header=%u, actual=%d)"),
					DeclaredUncompressedSize, PayloadLen));
			}
			UnwrappedBytes.Append(PayloadPtr, PayloadLen);
		}

		BytesToLoad = &UnwrappedBytes;
	}
	else if (PGXSaveSerializerPrivate::HasMagic(Bytes, PGXSaveSerializerPrivate::PGXC_Magic))
	{
		if (!Decompress(Bytes, UnwrappedBytes))
		{
			return Fail(TEXT("Failed to decompress PGXC payload"));
		}
		BytesToLoad = &UnwrappedBytes;
	}

	if (!PGXSaveSerializerPrivate::HasMagic(*BytesToLoad, PGXSaveSerializerPrivate::UE_SaveGame_Magic))
	{
		return Fail(TEXT("Invalid SaveGame payload header"));
	}

	USaveGame* LoadedGame = UGameplayStatics::LoadGameFromMemory(*BytesToLoad);
	if (!IsValid(LoadedGame))
	{
		return Fail(TEXT("UGameplayStatics::LoadGameFromMemory returned null"));
	}

	if (!LoadedGame->GetClass()->IsChildOf(ExpectedClass.Get()))
	{
		return Fail(FString::Printf(TEXT("Loaded object class '%s' is not a subclass of '%s'"),
			*LoadedGame->GetClass()->GetName(), *ExpectedClass->GetName()));
	}

	UPGXSaveGame* PGXSaveGame = Cast<UPGXSaveGame>(LoadedGame);
	if (!IsValid(PGXSaveGame))
	{
		return Fail(FString::Printf(TEXT("Loaded object is not UPGXSaveGame (class: %s)"),
			*LoadedGame->GetClass()->GetName()));
	}

	if (ExpectedDomainTag.IsValid() && PGXSaveGame->DomainTag.IsValid() && PGXSaveGame->DomainTag != ExpectedDomainTag)
	{
		return Fail(FString::Printf(TEXT("Loaded SaveGame DomainTag '%s' mismatches expected '%s'"),
			*PGXSaveGame->DomainTag.ToString(), *ExpectedDomainTag.ToString()));
	}

	return PGXSaveGame;
}

// ============================================================================
// EN: Compression
// ES: Compresion
// ============================================================================

bool UPGXSaveSerializer::Compress(const TArray<uint8>& InBytes, TArray<uint8>& OutBytes)
{
	OutBytes.Empty();

	if (InBytes.Num() <= 0 || InBytes.Num() > MaxSavePayloadBytes)
	{
		if (IsInGameThread() && InBytes.Num() > MaxSavePayloadBytes)
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] Compress rejected oversized input (%d bytes > limit %d)"),
				InBytes.Num(), MaxSavePayloadBytes);
		}
		return false;
	}

	const uint32 UncompressedSize = static_cast<uint32>(InBytes.Num());
	const int32 MaxCompressedSize = FCompression::CompressMemoryBound(NAME_Zlib, InBytes.Num());
	OutBytes.SetNumUninitialized(PGXSaveSerializerPrivate::PGXC_HeaderBytes + MaxCompressedSize);

	uint8* Header = OutBytes.GetData();
	FMemory::Memcpy(Header, PGXSaveSerializerPrivate::PGXC_Magic, 4);
	Header[4] = PGXSaveSerializerPrivate::PGXC_FormatVersion;
	PGXSaveSerializerPrivate::WriteUInt32LE(Header + 5, UncompressedSize);

	int32 CompressedSize = MaxCompressedSize;
	if (!FCompression::CompressMemory(NAME_Zlib,
		OutBytes.GetData() + PGXSaveSerializerPrivate::PGXC_HeaderBytes, CompressedSize,
		InBytes.GetData(), InBytes.Num()))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] Compression failed (input: %d bytes)"), InBytes.Num());
		}
		OutBytes.Empty();
		return false;
	}

	OutBytes.SetNum(PGXSaveSerializerPrivate::PGXC_HeaderBytes + CompressedSize);
	return true;
}

bool UPGXSaveSerializer::Decompress(const TArray<uint8>& InBytes, TArray<uint8>& OutBytes)
{
	OutBytes.Empty();

	if (InBytes.Num() <= 4 || InBytes.Num() > MaxSavePayloadBytes)
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] Decompress: input size out of bounds (%d bytes)"), InBytes.Num());
		}
		return false;
	}

	uint32 UncompressedSize = 0;
	int32 PayloadOffset = 0;

	if (PGXSaveSerializerPrivate::HasMagic(InBytes, PGXSaveSerializerPrivate::PGXC_Magic))
	{
		if (InBytes.Num() <= PGXSaveSerializerPrivate::PGXC_HeaderBytes)
		{
			if (IsInGameThread())
			{
				PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] Decompress: truncated PGXC header"));
			}
			return false;
		}
		if (InBytes[4] != PGXSaveSerializerPrivate::PGXC_FormatVersion)
		{
			if (IsInGameThread())
			{
				PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] Decompress: unsupported PGXC version %u"), InBytes[4]);
			}
			return false;
		}
		UncompressedSize = PGXSaveSerializerPrivate::ReadUInt32LE(InBytes.GetData() + 5);
		PayloadOffset = PGXSaveSerializerPrivate::PGXC_HeaderBytes;
	}
	else
	{
		// Legacy 4-byte LE uncompressed size prefix
		UncompressedSize = PGXSaveSerializerPrivate::ReadUInt32LE(InBytes.GetData());
		PayloadOffset = sizeof(uint32);
	}

	FString Error;
	if (!PGXSaveSerializerPrivate::DecompressRawZlibBounded(
		InBytes.GetData() + PayloadOffset,
		InBytes.Num() - PayloadOffset,
		UncompressedSize,
		OutBytes,
		Error))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] Decompress: %s"), *Error);
		}
		return false;
	}

	return true;
}

// ============================================================================
// EN: Integrity
// ES: Integridad
// ============================================================================

FString UPGXSaveSerializer::GenerateChecksum(const TArray<uint8>& Data)
{
	if (Data.Num() == 0)
	{
		return TEXT("");
	}

	const uint32 CRC = FCrc::MemCrc32(Data.GetData(), Data.Num());
	return FString::Printf(TEXT("%08X"), CRC);
}

bool UPGXSaveSerializer::ValidateChecksum(const TArray<uint8>& Data, const FString& ExpectedChecksum)
{
	const FString Trimmed = ExpectedChecksum.TrimStartAndEnd();
	if (Trimmed.IsEmpty() || Data.Num() == 0)
	{
		return false;
	}

	const FString ActualChecksum = GenerateChecksum(Data);
	return ActualChecksum.Equals(Trimmed, ESearchCase::IgnoreCase);
}

// ============================================================================
// EN: Path resolution
// ES: Resolucion de paths
// ============================================================================

FString UPGXSaveSerializer::ResolveContextDirectory(const UPGXSaveConfig* Config, const FString& BasePath, const FString& IsolationSubdir)
{
	if (!Config)
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] ResolveContextDirectory: Config is null"));
		}
		return TEXT("");
	}

	const FString ContextDir = Config->ContextTag.IsValid()
		? Config->ContextTag.ToString().Replace(TEXT("."), TEXT("/"))
		: TEXT("Default");

	const FString Resolved = PGXSaveSerializerPrivate::CombineWithDedupBase(BasePath, Config->BaseDirectory, IsolationSubdir, ContextDir);

	if (FPGXPathResolver::IsPathUnderPlatformBase(BasePath) && !FPGXPathResolver::IsPathUnderPlatformBase(Resolved))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] ResolveContextDirectory rejected path outside saved base: %s"), *Resolved);
		}
		return TEXT("");
	}

	return Resolved;
}

FString UPGXSaveSerializer::ResolveSavePath(const UPGXSaveConfig* Config, const FString& BasePath,
	const FString& SlotName, FGameplayTag DomainTag)
{
	return ResolveSavePathScoped(Config, BasePath, TEXT(""), SlotName, DomainTag);
}

FString UPGXSaveSerializer::ResolveSavePathScoped(const UPGXSaveConfig* Config, const FString& BasePath,
	const FString& IsolationSubdir, const FString& SlotName, FGameplayTag DomainTag)
{
	if (!Config)
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] ResolveSavePath: Config is null"));
		}
		return TEXT("");
	}

	const FString ContextRoot = ResolveContextDirectory(Config, BasePath, IsolationSubdir);
	if (ContextRoot.IsEmpty())
	{
		return TEXT("");
	}

	FString SafeExtension = Config->SaveFileExtension.TrimStartAndEnd();
	if (SafeExtension.IsEmpty() || SafeExtension.Contains(TEXT("..")) || SafeExtension.Contains(TEXT("/")) || SafeExtension.Contains(TEXT("\\")))
	{
		SafeExtension = TEXT(".sav");
	}
	if (!SafeExtension.StartsWith(TEXT(".")))
	{
		SafeExtension = TEXT(".") + SafeExtension;
	}

	const FString DomainFilename = DomainTag.IsValid()
		? DomainTag.GetTagName().ToString().Replace(TEXT("."), TEXT("_")) + SafeExtension
		: TEXT("Unknown") + SafeExtension;

	FString FinalPath;
	if (Config->SaveMode == EPGXSaveMode::SingleSlot)
	{
		FinalPath = FPaths::Combine(ContextRoot, DomainFilename);
	}
	else
	{
		FString SlotError;
		if (!IsValidSlotName(SlotName, &SlotError))
		{
			if (IsInGameThread())
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[Serializer] ResolveSavePath rejected invalid slot '%s': %s"), *SlotName, *SlotError);
			}
			return TEXT("");
		}
		FinalPath = FPaths::Combine(ContextRoot, SlotName, DomainFilename);
	}

	if (FPGXPathResolver::IsPathUnderPlatformBase(BasePath) && !FPGXPathResolver::IsPathUnderPlatformBase(FinalPath))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Serializer] ResolveSavePath rejected escaped path: %s"), *FinalPath);
		}
		return TEXT("");
	}

	return FinalPath;
}

FString UPGXSaveSerializer::ResolveIndexPath(const UPGXSaveConfig* Config, const FString& BasePath, const FString& IsolationSubdir)
{
	const FString ContextRoot = ResolveContextDirectory(Config, BasePath, IsolationSubdir);
	return ContextRoot.IsEmpty() ? TEXT("") : FPaths::Combine(ContextRoot, TEXT("_Index.sav"));
}

FString UPGXSaveSerializer::ResolveSlotDirectory(const UPGXSaveConfig* Config, const FString& BasePath,
	const FString& SlotName, const FString& IsolationSubdir)
{
	if (!Config)
	{
		return TEXT("");
	}

	const FString ContextRoot = ResolveContextDirectory(Config, BasePath, IsolationSubdir);
	if (ContextRoot.IsEmpty())
	{
		return TEXT("");
	}

	if (Config->SaveMode == EPGXSaveMode::SingleSlot)
	{
		return ContextRoot;
	}

	FString SlotError;
	if (!IsValidSlotName(SlotName, &SlotError))
	{
		return TEXT("");
	}

	return FPaths::Combine(ContextRoot, SlotName);
}

FString UPGXSaveSerializer::GenerateSessionSlotName()
{
	const FDateTime Now = FDateTime::UtcNow();
	const uint32 Seq = static_cast<uint32>(FPlatformAtomics::InterlockedIncrement(&PGXSaveSerializerPrivate::GSessionSlotSequence));
	return FString::Printf(TEXT("Session_%04d%02d%02d_%02d%02d%02d_%03d_%04u"),
		Now.GetYear(), Now.GetMonth(), Now.GetDay(),
		Now.GetHour(), Now.GetMinute(), Now.GetSecond(),
		Now.GetMillisecond(), Seq & 0xFFFFu);
}

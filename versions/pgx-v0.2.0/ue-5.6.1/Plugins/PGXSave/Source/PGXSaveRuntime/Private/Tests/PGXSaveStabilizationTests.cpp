// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/PGXSaveTestHelpers.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveBlueprintLibrary.h"
#include "PGXSaveConfig.h"
#include "PGXSaveGame.h"
#include "PGXSaveProvider.h"
#include "PGXSaveSerializer.h"
#include "PGXSaveVersioning.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXProfileTypes.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/SaveGame.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

namespace PGXSaveStabilizationTestPrivate
{
	constexpr double AsyncTimeoutSeconds = 6.0;

	static FString MakeTestSubdir(const TCHAR* Name)
	{
		return FString::Printf(
			TEXT("SaveGames/PGXStab_%s_%s"),
			Name,
			*FGuid::NewGuid().ToString(EGuidFormats::Short).Left(8));
	}

	static void CleanupTestSubdir(const FString& BaseDirectory)
	{
		if (BaseDirectory.IsEmpty())
		{
			return;
		}
		const FString FullPath = FPaths::ProjectSavedDir() / BaseDirectory;
		IFileManager::Get().DeleteDirectory(*FullPath, false, true);
	}

	static UPGXSaveConfig* MakeTestConfig(
		const FGameplayTag& ContextTag,
		const FString& BaseDirectory,
		bool bMultiDomain,
		bool bValidateChecksum,
		bool bCreateBackup)
	{
		UPGXSaveConfig* Config = NewObject<UPGXSaveConfig>(
			GetTransientPackage(),
			UPGXSaveConfig::StaticClass(),
			NAME_None,
			RF_Transient);
		if (!Config)
		{
			return nullptr;
		}

		Config->ContextTag = ContextTag;
		Config->SaveMode = EPGXSaveMode::MultiSlot;
		Config->BaseDirectory = BaseDirectory;
		Config->bValidateChecksum = bValidateChecksum;
		Config->bCreateBackupBeforeSave = bCreateBackup;
		Config->MaxBackupsPerSlot = 2;
		Config->bCompressSaveData = false;
		Config->bAutoSaveEnabled = false;
		Config->bEnableQuickSave = true;
		Config->MaxSaveSlots = 20;

		const FGameplayTag PrimaryDomain = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));
		FPGXSaveDomainEntry ReqEntry;
		ReqEntry.DomainTag = PrimaryDomain;
		ReqEntry.SaveGameClass = UPGXSaveGame::StaticClass();
		ReqEntry.bRequired = true;
		Config->SaveDomains.Add(ReqEntry);

		if (bMultiDomain)
		{
			const FGameplayTag OptionalDomain = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Operation.Save"));
			FPGXSaveDomainEntry OptEntry;
			OptEntry.DomainTag = OptionalDomain;
			OptEntry.SaveGameClass = UPGXSaveGame::StaticClass();
			OptEntry.bRequired = false;
			Config->SaveDomains.Add(OptEntry);
		}

		return Config;
	}
}

// ============================================================================
// 1. Transactional multi-domain load rollback and stale optional cleanup
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXSave_Stabilization_TransactionalLoadRollback_Test,
	"PGX.Save.Stabilization.TransactionalLoadRollback",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXSave_Stabilization_TransactionalLoadRollback_Test::RunTest(const FString& Parameters)
{
	UGameInstance* GI = PGXSaveTestHelpers::CreateLocalTestGameInstance();
	if (!GI)
	{
		AddError(TEXT("Failed to create test GameInstance"));
		return false;
	}

	UPGXSaveSubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI);
	if (!TestNotNull(TEXT("SaveSubsystem resolved"), Sub))
	{
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
		return false;
	}

	const FGameplayTag ContextTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Context"));
	const FGameplayTag ReqDomain = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));
	const FGameplayTag OptDomain = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Operation.Save"));
	const FString TestDir = PGXSaveStabilizationTestPrivate::MakeTestSubdir(TEXT("Rollback"));

	UPGXSaveConfig* TwoDomainConfig = PGXSaveStabilizationTestPrivate::MakeTestConfig(
		ContextTag, TestDir, /*bMultiDomain=*/true, /*bValidateChecksum=*/true, /*bCreateBackup=*/false);
	Sub->InjectTestConfig(TwoDomainConfig);

	// Save SlotA with valid required + optional domains
	UPGXSaveGame* ReqSG = Sub->GetSaveGame(ReqDomain);
	UPGXSaveGame* OptSG = Sub->GetSaveGame(OptDomain);
	ReqSG->WriteInt(FName(TEXT("hp")), 100);
	OptSG->WriteInt(FName(TEXT("opt")), 11);
	TestEqual(TEXT("Save SlotA succeeds"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("SlotA"))), static_cast<int32>(EPGXSaveResult::Success));

	// Save SlotB with different values
	ReqSG->WriteInt(FName(TEXT("hp")), 250);
	OptSG->WriteInt(FName(TEXT("opt")), 22);
	TestEqual(TEXT("Save SlotB succeeds"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("SlotB"))), static_cast<int32>(EPGXSaveResult::Success));

	// Load SlotA into memory cleanly
	TestEqual(TEXT("Load SlotA succeeds"), static_cast<int32>(Sub->LoadContext(ContextTag, TEXT("SlotA"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("SlotA Req value loaded"), Sub->GetLoadedSaveGame(ReqDomain)->ReadInt(FName(TEXT("hp"))), 100);
	TestEqual(TEXT("SlotA Opt value loaded"), Sub->GetLoadedSaveGame(OptDomain)->ReadInt(FName(TEXT("opt"))), 11);

	// Corrupt SlotB's required domain on disk (leave SlotB's optional domain intact!)
	const FString SlotBReqPath = Sub->GetResolvedDomainFilePath(ContextTag, TEXT("SlotB"), ReqDomain);
	TestTrue(TEXT("Corrupt SlotB required file"), PGXSaveTestHelpers::MutateLastByteOfFile(SlotBReqPath));

	bool bLoadCallbackFiredOnFail = false;
	FDelegateHandle FailWatchHandle = Sub->OnLoadCompletedNative.AddLambda(
		[&bLoadCallbackFiredOnFail](const FString&, EPGXSaveResult, UPGXSaveGame*)
		{
			bLoadCallbackFiredOnFail = true;
		});

	AddExpectedError(TEXT("Checksum mismatch"), EAutomationExpectedErrorFlags::Contains, 1);
	const EPGXSaveResult FailedLoadRes = Sub->LoadContext(ContextTag, TEXT("SlotB"));
	Sub->OnLoadCompletedNative.Remove(FailWatchHandle);

	TestEqual(TEXT("Corrupted SlotB returns Corrupted"), static_cast<int32>(FailedLoadRes), static_cast<int32>(EPGXSaveResult::Corrupted));
	TestFalse(TEXT("OnLoadCompletedNative MUST NOT fire on failed load"), bLoadCallbackFiredOnFail);

	// Both required and optional in-memory domains remain at SlotA values (no partial SlotB commit)
	const UPGXSaveGame* PostFailReq = Sub->GetLoadedSaveGame(ReqDomain);
	const UPGXSaveGame* PostFailOpt = Sub->GetLoadedSaveGame(OptDomain);
	TestTrue(TEXT("Required domain preserved after rollback"), PostFailReq && PostFailReq->ReadInt(FName(TEXT("hp"))) == 100);
	TestTrue(TEXT("Optional domain preserved after rollback"), PostFailOpt && PostFailOpt->ReadInt(FName(TEXT("opt"))) == 11);

	// Save SlotC with single-domain config (no optional domain on disk), then reload under 2-domain config
	UPGXSaveConfig* SingleDomainConfig = PGXSaveStabilizationTestPrivate::MakeTestConfig(
		ContextTag, TestDir, /*bMultiDomain=*/false, /*bValidateChecksum=*/true, /*bCreateBackup=*/false);
	Sub->ClearTestConfigs();
	Sub->InjectTestConfig(SingleDomainConfig);
	Sub->GetSaveGame(ReqDomain)->WriteInt(FName(TEXT("hp")), 999);
	TestEqual(TEXT("Save SlotC (single domain) succeeds"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("SlotC"))), static_cast<int32>(EPGXSaveResult::Success));

	Sub->ClearTestConfigs();
	Sub->InjectTestConfig(TwoDomainConfig);
	// Restore SlotA first so OptDomain holds stale opt=11 before loading SlotC
	TestEqual(TEXT("Reload SlotA succeeds"), static_cast<int32>(Sub->LoadContext(ContextTag, TEXT("SlotA"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("Load SlotC succeeds"), static_cast<int32>(Sub->LoadContext(ContextTag, TEXT("SlotC"))), static_cast<int32>(EPGXSaveResult::Success));

	const UPGXSaveGame* PostSlotCReq = Sub->GetLoadedSaveGame(ReqDomain);
	const UPGXSaveGame* PostSlotCOpt = Sub->GetLoadedSaveGame(OptDomain);
	TestTrue(TEXT("SlotC Req value loaded"), PostSlotCReq && PostSlotCReq->ReadInt(FName(TEXT("hp"))) == 999);
	TestTrue(TEXT("Stale optional domain from SlotA cleared when SlotC omits it"), PostSlotCOpt == nullptr || !PostSlotCOpt->HasKey(FName(TEXT("opt"))));

	Sub->ClearTestConfigs();
	PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
	PGXSaveStabilizationTestPrivate::CleanupTestSubdir(TestDir);
	return true;
}

// ============================================================================
// 2. Bounded decompression and SaveGameClass validation
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXSave_Stabilization_BoundedDecompressionAndClassValidation_Test,
	"PGX.Save.Stabilization.BoundedDecompressionAndClassValidation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXSave_Stabilization_BoundedDecompressionAndClassValidation_Test::RunTest(const FString& Parameters)
{
	// Valid compressed round-trip first
	const FGameplayTag TestDomain = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));
	const FGameplayTag OtherDomain = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Operation.Save"));

	UPGXSaveGame* SourceSG = NewObject<UPGXSaveGame>(GetTransientPackage(), UPGXSaveGame::StaticClass(), NAME_None, RF_Transient);
	SourceSG->DomainTag = TestDomain;
	SourceSG->SaveFormatVersion = 1;
	SourceSG->WriteString(FName(TEXT("Msg")), TEXT("BoundedRoundTripPayload"));

	TArray<uint8> CompressedContainer;
	FString ErrorStr;
	TestTrue(TEXT("SerializeForStorage (compressed) succeeds"), UPGXSaveSerializer::SerializeForStorage(SourceSG, true, CompressedContainer, &ErrorStr));

	UPGXSaveGame* RoundTripped = UPGXSaveSerializer::DeserializeFromMemory(CompressedContainer, UPGXSaveGame::StaticClass(), TestDomain, &ErrorStr);
	TestNotNull(TEXT("Compressed container deserializes cleanly"), RoundTripped);
	TestTrue(TEXT("Deserialized data matches"), RoundTripped && RoundTripped->ReadString(FName(TEXT("Msg"))) == TEXT("BoundedRoundTripPayload"));

	// Register expected serializer rejection errors for malformed payloads below:
	// 2 direct Decompress rejections + 4 DeserializeFromMemory rejections
	AddExpectedError(TEXT("\\[Serializer\\] Decompress:"), EAutomationExpectedErrorFlags::Contains, 2);
	AddExpectedError(TEXT("\\[Serializer\\] DeserializeFromMemory:"), EAutomationExpectedErrorFlags::Contains, 4);

	// 1) Forged PGXC header claiming 256 MiB uncompressed size (> 64 MiB limit)
	TArray<uint8> OversizedPGXC;
	OversizedPGXC.SetNumZeroed(16);
	OversizedPGXC[0] = 'P';
	OversizedPGXC[1] = 'G';
	OversizedPGXC[2] = 'X';
	OversizedPGXC[3] = 'C';
	OversizedPGXC[4] = 1; // version
	const uint32 BombSize = 256u * 1024u * 1024u;
	OversizedPGXC[5] = static_cast<uint8>(BombSize & 0xFFu);
	OversizedPGXC[6] = static_cast<uint8>((BombSize >> 8) & 0xFFu);
	OversizedPGXC[7] = static_cast<uint8>((BombSize >> 16) & 0xFFu);
	OversizedPGXC[8] = static_cast<uint8>((BombSize >> 24) & 0xFFu);
	OversizedPGXC[9] = 0x78; // zlib header
	OversizedPGXC[10] = 0x9C;
	TArray<uint8> DummyOut;
	TestFalse(TEXT("Decompress rejects oversized PGXC claim"), UPGXSaveSerializer::Decompress(OversizedPGXC, DummyOut));

	// 2) Legacy 4-byte oversized size header
	TArray<uint8> OversizedLegacy;
	OversizedLegacy.SetNumZeroed(16);
	OversizedLegacy[0] = static_cast<uint8>(BombSize & 0xFFu);
	OversizedLegacy[1] = static_cast<uint8>((BombSize >> 8) & 0xFFu);
	OversizedLegacy[2] = static_cast<uint8>((BombSize >> 16) & 0xFFu);
	OversizedLegacy[3] = static_cast<uint8>((BombSize >> 24) & 0xFFu);
	OversizedLegacy[4] = 0x78;
	OversizedLegacy[5] = 0x9C;
	TestFalse(TEXT("Decompress rejects oversized legacy claim"), UPGXSaveSerializer::Decompress(OversizedLegacy, DummyOut));

	// 3) Forged PGXS container with oversized UncompressedSize claim
	if (CompressedContainer.Num() >= 14)
	{
		TArray<uint8> TamperedSizePGXS = CompressedContainer;
		TamperedSizePGXS[6] = static_cast<uint8>(BombSize & 0xFFu);
		TamperedSizePGXS[7] = static_cast<uint8>((BombSize >> 8) & 0xFFu);
		TamperedSizePGXS[8] = static_cast<uint8>((BombSize >> 16) & 0xFFu);
		TamperedSizePGXS[9] = static_cast<uint8>((BombSize >> 24) & 0xFFu);
		TestNull(TEXT("DeserializeFromMemory rejects oversized PGXS bomb"),
			UPGXSaveSerializer::DeserializeFromMemory(TamperedSizePGXS, UPGXSaveGame::StaticClass(), TestDomain, &ErrorStr));
	}

	// 4) Forged PGXS compressed container with invalid zlib stream header
	{
		const FString ValidClassPath = UPGXSaveGame::StaticClass()->GetPathName();
		const FTCHARToUTF8 ClassUtf8(*ValidClassPath);
		TArray<uint8> BadZlibPGXS;
		BadZlibPGXS.SetNumZeroed(14 + ClassUtf8.Length() + 8);
		BadZlibPGXS[0] = 'P'; BadZlibPGXS[1] = 'G'; BadZlibPGXS[2] = 'X'; BadZlibPGXS[3] = 'S';
		BadZlibPGXS[4] = 1;
		BadZlibPGXS[5] = 0x01; // compressed
		BadZlibPGXS[6] = 64;   // 64 bytes claimed
		const uint32 ClassLen = static_cast<uint32>(ClassUtf8.Length());
		BadZlibPGXS[10] = static_cast<uint8>(ClassLen & 0xFFu);
		BadZlibPGXS[11] = static_cast<uint8>((ClassLen >> 8) & 0xFFu);
		BadZlibPGXS[12] = static_cast<uint8>((ClassLen >> 16) & 0xFFu);
		BadZlibPGXS[13] = static_cast<uint8>((ClassLen >> 24) & 0xFFu);
		FMemory::Memcpy(BadZlibPGXS.GetData() + 14, ClassUtf8.Get(), ClassUtf8.Length());
		BadZlibPGXS[14 + ClassUtf8.Length()] = 0xDE; // not valid zlib CMF/FLG
		BadZlibPGXS[15 + ClassUtf8.Length()] = 0xAD;
		TestNull(TEXT("DeserializeFromMemory rejects invalid zlib header"),
			UPGXSaveSerializer::DeserializeFromMemory(BadZlibPGXS, UPGXSaveGame::StaticClass(), TestDomain, &ErrorStr));
	}

	// 5) Strict SaveGameClass validation
	TestFalse(TEXT("IsValidSaveGameClass rejects nullptr"), UPGXSaveSerializer::IsValidSaveGameClass(nullptr));
	TestFalse(TEXT("IsValidSaveGameClass rejects abstract USaveGame"), UPGXSaveSerializer::IsValidSaveGameClass(USaveGame::StaticClass()));
	TestFalse(TEXT("IsValidSaveGameClass rejects abstract UPGXSaveProvider"), UPGXSaveSerializer::IsValidSaveGameClass(UPGXSaveProvider::StaticClass()));
	TestFalse(TEXT("IsValidSaveGameClass rejects non-SaveGame UPGXSaveConfig"), UPGXSaveSerializer::IsValidSaveGameClass(UPGXSaveConfig::StaticClass()));
	TestTrue(TEXT("IsValidSaveGameClass accepts concrete UPGXSaveGame"), UPGXSaveSerializer::IsValidSaveGameClass(UPGXSaveGame::StaticClass()));

	// 6) Forged PGXS class path pointing to UPGXSaveConfig
	{
		const FString BadClassPath = UPGXSaveConfig::StaticClass()->GetPathName();
		const FTCHARToUTF8 ClassUtf8(*BadClassPath);
		TArray<uint8> ForgedClassPGXS;
		ForgedClassPGXS.SetNumZeroed(14 + ClassUtf8.Length() + 4);
		ForgedClassPGXS[0] = 'P'; ForgedClassPGXS[1] = 'G'; ForgedClassPGXS[2] = 'X'; ForgedClassPGXS[3] = 'S';
		ForgedClassPGXS[4] = 1;
		ForgedClassPGXS[5] = 0; // uncompressed
		const uint32 ClassLen = static_cast<uint32>(ClassUtf8.Length());
		ForgedClassPGXS[10] = static_cast<uint8>(ClassLen & 0xFFu);
		ForgedClassPGXS[11] = static_cast<uint8>((ClassLen >> 8) & 0xFFu);
		ForgedClassPGXS[12] = static_cast<uint8>((ClassLen >> 16) & 0xFFu);
		ForgedClassPGXS[13] = static_cast<uint8>((ClassLen >> 24) & 0xFFu);
		FMemory::Memcpy(ForgedClassPGXS.GetData() + 14, ClassUtf8.Get(), ClassUtf8.Length());
		TestNull(TEXT("DeserializeFromMemory rejects forged non-SaveGame class before NewObject"),
			UPGXSaveSerializer::DeserializeFromMemory(ForgedClassPGXS, UPGXSaveGame::StaticClass(), TestDomain, &ErrorStr));
	}

	// 7) Domain tag mismatch rejected
	TestNull(TEXT("DeserializeFromMemory rejects domain tag mismatch"),
		UPGXSaveSerializer::DeserializeFromMemory(CompressedContainer, UPGXSaveGame::StaticClass(), OtherDomain, &ErrorStr));

	return true;
}

// ============================================================================
// 3. Coherent body + checksum across save, backup, sync/async restore, copy, delete
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXSave_Stabilization_CoherentChecksumBackupCopyDelete_Test,
	"PGX.Save.Stabilization.CoherentChecksumBackupCopyDelete",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXSave_Stabilization_CoherentChecksumBackupCopyDelete_Test::RunTest(const FString& Parameters)
{
	UGameInstance* GI = PGXSaveTestHelpers::CreateLocalTestGameInstance();
	if (!GI)
	{
		AddError(TEXT("Failed to create test GameInstance"));
		return false;
	}

	UPGXSaveSubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI);
	if (!TestNotNull(TEXT("SaveSubsystem resolved"), Sub))
	{
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
		return false;
	}

	const FGameplayTag ContextTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Context"));
	const FGameplayTag DomainTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));
	const FString TestDir = PGXSaveStabilizationTestPrivate::MakeTestSubdir(TEXT("CoherentIO"));

	UPGXSaveConfig* Config = PGXSaveStabilizationTestPrivate::MakeTestConfig(
		ContextTag, TestDir, /*bMultiDomain=*/false, /*bValidateChecksum=*/true, /*bCreateBackup=*/true);
	Sub->InjectTestConfig(Config);

	// Delete non-existent slot: emits SlotNotFound + bDeleted=false
	int32 DeleteEventCount = 0;
	bool bLastDeleteSuccess = true;
	FString LastDeleteSlot;
	FDelegateHandle DelHandle = Sub->OnSlotDeleteCompletedNative.AddLambda(
		[&DeleteEventCount, &bLastDeleteSuccess, &LastDeleteSlot](const FString& SlotName, bool bSuccess, EPGXSaveResult /*Result*/, FGameplayTag /*ContextTag*/)
		{
			++DeleteEventCount;
			LastDeleteSlot = SlotName;
			bLastDeleteSuccess = bSuccess;
		});

	const EPGXSaveResult MissingDelRes = Sub->DeleteSlot(ContextTag, TEXT("DoesNotExist"));
	TestEqual(TEXT("Delete missing returns SlotNotFound"), static_cast<int32>(MissingDelRes), static_cast<int32>(EPGXSaveResult::SlotNotFound));
	TestEqual(TEXT("OnSlotDeleteCompletedNative fired for missing"), DeleteEventCount, 1);
	TestFalse(TEXT("Delete missing emits bSuccess=false"), bLastDeleteSuccess);

	// Save Slot1 twice so .bak.1 holds val=1 and primary holds val=2
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("val")), 1);
	TestEqual(TEXT("Save Slot1 v1"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("Slot1"))), static_cast<int32>(EPGXSaveResult::Success));
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("val")), 2);
	TestEqual(TEXT("Save Slot1 v2"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("Slot1"))), static_cast<int32>(EPGXSaveResult::Success));

	const FString Slot1Path = Sub->GetResolvedDomainFilePath(ContextTag, TEXT("Slot1"), DomainTag);
	const FString Slot1Bak1Path = Slot1Path + TEXT(".bak.1");
	const FString Slot1Bak1Csum = Slot1Bak1Path + TEXT(".checksum");
	TestTrue(TEXT(".bak.1 body exists"), FPaths::FileExists(Slot1Bak1Path));
	TestTrue(TEXT(".bak.1.checksum sidecar exists"), FPaths::FileExists(Slot1Bak1Csum));

	// Corrupt primary .sav -> sync LoadContext must recover from coherent .bak.1 (val=1)
	TestTrue(TEXT("Corrupt primary Slot1"), PGXSaveTestHelpers::MutateLastByteOfFile(Slot1Path));
	Sub->ClearDomain(DomainTag);
	TestEqual(TEXT("Sync LoadContext recovers from valid backup"), static_cast<int32>(Sub->LoadContext(ContextTag, TEXT("Slot1"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("Restored backup holds val=1"), Sub->GetLoadedSaveGame(DomainTag)->ReadInt(FName(TEXT("val"))), 1);

	// Overwrite cleanly (val=3 then val=4), then corrupt BOTH primary .sav AND .bak.1 -> must REJECT with Corrupted!
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("val")), 3);
	TestEqual(TEXT("Save Slot1 v3"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("Slot1"))), static_cast<int32>(EPGXSaveResult::Success));
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("val")), 4);
	TestEqual(TEXT("Save Slot1 v4"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("Slot1"))), static_cast<int32>(EPGXSaveResult::Success));
	TestTrue(TEXT("Corrupt primary Slot1"), PGXSaveTestHelpers::MutateLastByteOfFile(Slot1Path));
	TestTrue(TEXT("Corrupt .bak.1 Slot1"), PGXSaveTestHelpers::MutateLastByteOfFile(Slot1Bak1Path));
	const FString Slot1Bak2Path = Slot1Path + TEXT(".bak.2");
	if (FPaths::FileExists(Slot1Bak2Path))
	{
		TestTrue(TEXT("Corrupt .bak.2 Slot1"), PGXSaveTestHelpers::MutateLastByteOfFile(Slot1Bak2Path));
	}

	AddExpectedError(TEXT("Checksum mismatch"), EAutomationExpectedErrorFlags::Contains, 0);
	TestEqual(TEXT("Tampered backup is rejected with Corrupted"), static_cast<int32>(Sub->LoadContext(ContextTag, TEXT("Slot1"))), static_cast<int32>(EPGXSaveResult::Corrupted));

	// Save SrcSlot cleanly and CopySlot -> DstSlot (coherent body + checksum), verify LoadContext(DstSlot) passes checksum
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("val")), 77);
	TestEqual(TEXT("Save SrcSlot"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("SrcSlot"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("CopySlot Src -> Dst"), static_cast<int32>(Sub->CopySlot(ContextTag, TEXT("SrcSlot"), TEXT("DstSlot"))), static_cast<int32>(EPGXSaveResult::Success));
	Sub->ClearDomain(DomainTag);
	TestEqual(TEXT("Load copied DstSlot with checksum check"), static_cast<int32>(Sub->LoadContext(ContextTag, TEXT("DstSlot"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("Copied DstSlot data preserved"), Sub->GetLoadedSaveGame(DomainTag)->ReadInt(FName(TEXT("val"))), 77);

	// Delete Slot1 -> removes primary + checksum + backups, emits bSuccess=true
	const EPGXSaveResult DelSlot1Res = Sub->DeleteSlot(ContextTag, TEXT("Slot1"));
	TestEqual(TEXT("Delete Slot1 returns Success"), static_cast<int32>(DelSlot1Res), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("OnSlotDeleteCompletedNative fired for Slot1"), DeleteEventCount, 2);
	TestTrue(TEXT("Delete Slot1 emits bSuccess=true"), bLastDeleteSuccess);
	TestEqual(TEXT("Delete Slot1 slot name matches"), LastDeleteSlot, FString(TEXT("Slot1")));
	TestFalse(TEXT(".sav removed"), FPaths::FileExists(Slot1Path));
	TestFalse(TEXT(".sav.checksum removed"), FPaths::FileExists(Slot1Path + TEXT(".checksum")));
	TestFalse(TEXT(".bak.1 removed"), FPaths::FileExists(Slot1Bak1Path));
	TestFalse(TEXT(".bak.1.checksum removed"), FPaths::FileExists(Slot1Bak1Csum));

	Sub->OnSlotDeleteCompletedNative.Remove(DelHandle);

	// Prepare SlotAsync with backup v1 (val=10) and primary v2 (val=20), corrupt primary, test ASYNC backup recovery
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("val")), 10);
	TestEqual(TEXT("Save SlotAsync v1"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("SlotAsync"))), static_cast<int32>(EPGXSaveResult::Success));
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("val")), 20);
	TestEqual(TEXT("Save SlotAsync v2"), static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("SlotAsync"))), static_cast<int32>(EPGXSaveResult::Success));
	const FString AsyncPath = Sub->GetResolvedDomainFilePath(ContextTag, TEXT("SlotAsync"), DomainTag);
	TestTrue(TEXT("Corrupt primary SlotAsync"), PGXSaveTestHelpers::MutateLastByteOfFile(AsyncPath));
	Sub->ClearDomain(DomainTag);

	EPGXSaveResult ImmediateErr = EPGXSaveResult::Failed;
	const FGuid AsyncOpId = Sub->LoadContextAsyncWithHandle(ContextTag, TEXT("SlotAsync"), TEXT("CoherentAsyncRecovery"), EPGXSaveOperation::Load, &ImmediateErr);
	TestTrue(TEXT("LoadContextAsyncWithHandle queued"), AsyncOpId.IsValid());

	const double Deadline = FPlatformTime::Seconds() + PGXSaveStabilizationTestPrivate::AsyncTimeoutSeconds;
	TWeakObjectPtr<UPGXSaveSubsystem> WeakSub(Sub);
	TWeakObjectPtr<UGameInstance> WeakGI(GI);
	TSharedRef<bool> bTimedOut = MakeShared<bool>(false);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
		[WeakSub, Deadline, bTimedOut]() -> bool
		{
			if (!WeakSub.IsValid() || !WeakSub->IsOperationInProgress())
			{
				return true;
			}
			if (FPlatformTime::Seconds() >= Deadline)
			{
				*bTimedOut = true;
				return true;
			}
			return false;
		}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
		[this, WeakSub, WeakGI, bTimedOut, DomainTag, TestDir]() -> bool
		{
			UPGXSaveSubsystem* LiveSub = WeakSub.Get();
			UGameInstance* LiveGI = WeakGI.Get();
			TestFalse(TEXT("Async backup recovery did not time out"), *bTimedOut);
			if (LiveSub)
			{
				const UPGXSaveGame* RecoveredSG = LiveSub->GetLoadedSaveGame(DomainTag);
				TestTrue(TEXT("Async backup recovery restored val=10"), RecoveredSG && RecoveredSG->ReadInt(FName(TEXT("val"))) == 10);
				LiveSub->ClearTestConfigs();
			}
			if (LiveGI)
			{
				PGXSaveTestHelpers::TearDownLocalTestGameInstance(LiveGI);
			}
			PGXSaveStabilizationTestPrivate::CleanupTestSubdir(TestDir);
			return true;
		}));

	return true;
}

// ============================================================================
// 4. Serialized async concurrency and SingleSlot Blueprint support
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXSave_Stabilization_SerializedConcurrencyAndSingleSlot_Test,
	"PGX.Save.Stabilization.SerializedConcurrencyAndSingleSlot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXSave_Stabilization_SerializedConcurrencyAndSingleSlot_Test::RunTest(const FString& Parameters)
{
	UGameInstance* GI = PGXSaveTestHelpers::CreateLocalTestGameInstance();
	if (!GI)
	{
		AddError(TEXT("Failed to create test GameInstance"));
		return false;
	}

	UPGXSaveSubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI);
	if (!TestNotNull(TEXT("SaveSubsystem resolved"), Sub))
	{
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
		return false;
	}

	const FGameplayTag ContextTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Context"));
	const FGameplayTag DomainTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));
	const FString TestDir = PGXSaveStabilizationTestPrivate::MakeTestSubdir(TEXT("Concurrency"));

	UPGXSaveConfig* Config = PGXSaveStabilizationTestPrivate::MakeTestConfig(
		ContextTag, TestDir, /*bMultiDomain=*/false, /*bValidateChecksum=*/true, /*bCreateBackup=*/false);
	Config->SaveMode = EPGXSaveMode::SingleSlot;
	Config->bEnableQuickSave = false;
	Sub->InjectTestConfig(Config);

	// Verify BlueprintLibrary Save/Load works in SingleSlot even when bEnableQuickSave == false
	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("single")), 555);
	TestEqual(TEXT("BlueprintLibrary Save works in SingleSlot"),
		static_cast<int32>(UPGXSaveBlueprintLibrary::Save(GI, ContextTag, FName(TEXT("StabCaller")))),
		static_cast<int32>(EPGXSaveResult::Success));
	Sub->ClearDomain(DomainTag);
	TestEqual(TEXT("BlueprintLibrary Load works in SingleSlot"),
		static_cast<int32>(UPGXSaveBlueprintLibrary::Load(GI, ContextTag, FName(TEXT("StabCaller")))),
		static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("SingleSlot loaded value matches"), Sub->GetLoadedSaveGame(DomainTag)->ReadInt(FName(TEXT("single"))), 555);

	// Switch to MultiSlot and queue 3 concurrent async ops to verify FIFO serialization and InProgress sync rejection
	Config->SaveMode = EPGXSaveMode::MultiSlot;
	TSharedRef<TArray<FGuid>> CompletedIds = MakeShared<TArray<FGuid>>();
	TSharedRef<TArray<EPGXSaveResult>> CompletedResults = MakeShared<TArray<EPGXSaveResult>>();
	FDelegateHandle OpHandle = Sub->OnAsyncOperationCompletedNative.AddLambda(
		[CompletedIds, CompletedResults](const FGuid& Id, EPGXSaveOperation /*Op*/, const FString& /*Slot*/, EPGXSaveResult Result, UPGXSaveGame* /*SaveGame*/)
		{
			CompletedIds->Add(Id);
			CompletedResults->Add(Result);
		});

	Sub->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("seq")), 101);
	const FGuid Id1 = Sub->SaveContextAsyncWithHandle(ContextTag, TEXT("SeqSlotA"));
	const FGuid Id2 = Sub->SaveContextAsyncWithHandle(ContextTag, TEXT("SeqSlotB"));
	const FGuid Id3 = Sub->LoadContextAsyncWithHandle(ContextTag, TEXT("SeqSlotA"));

	TestTrue(TEXT("Queued async Id1 valid"), Id1.IsValid());
	TestTrue(TEXT("Queued async Id2 valid"), Id2.IsValid());
	TestTrue(TEXT("Queued async Id3 valid"), Id3.IsValid());
	TestTrue(TEXT("Operation reported in progress while queued"), Sub->IsOperationInProgress());

	// Sync mutation while async queue is active must return InProgress rather than racing
	TestEqual(TEXT("Sync LoadContext rejected as InProgress while async active"),
		static_cast<int32>(Sub->LoadContext(ContextTag, TEXT("SeqSlotA"))),
		static_cast<int32>(EPGXSaveResult::InProgress));

	const double Deadline = FPlatformTime::Seconds() + PGXSaveStabilizationTestPrivate::AsyncTimeoutSeconds;
	TWeakObjectPtr<UPGXSaveSubsystem> WeakSub(Sub);
	TWeakObjectPtr<UGameInstance> WeakGI(GI);
	TSharedRef<bool> bTimedOut = MakeShared<bool>(false);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
		[WeakSub, CompletedIds, Deadline, bTimedOut]() -> bool
		{
			if (!WeakSub.IsValid())
			{
				return true;
			}
			if (!WeakSub->IsOperationInProgress() && CompletedIds->Num() >= 3)
			{
				return true;
			}
			if (FPlatformTime::Seconds() >= Deadline)
			{
				*bTimedOut = true;
				return true;
			}
			return false;
		}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
		[this, WeakSub, WeakGI, bTimedOut, CompletedIds, CompletedResults, Id1, Id2, Id3, OpHandle, TestDir]() -> bool
		{
			UPGXSaveSubsystem* LiveSub = WeakSub.Get();
			UGameInstance* LiveGI = WeakGI.Get();
			TestFalse(TEXT("Serialized concurrency test did not time out"), *bTimedOut);
			if (LiveSub)
			{
				LiveSub->OnAsyncOperationCompletedNative.Remove(OpHandle);
			}

			TestEqual(TEXT("All 3 queued async operations completed"), CompletedIds->Num(), 3);
			if (CompletedIds->Num() == 3)
			{
				TestTrue(TEXT("Op1 completed first (FIFO)"), (*CompletedIds)[0] == Id1);
				TestTrue(TEXT("Op2 completed second (FIFO)"), (*CompletedIds)[1] == Id2);
				TestTrue(TEXT("Op3 completed third (FIFO)"), (*CompletedIds)[2] == Id3);
				TestEqual(TEXT("Op1 succeeded"), static_cast<int32>((*CompletedResults)[0]), static_cast<int32>(EPGXSaveResult::Success));
				TestEqual(TEXT("Op2 succeeded"), static_cast<int32>((*CompletedResults)[1]), static_cast<int32>(EPGXSaveResult::Success));
				TestEqual(TEXT("Op3 succeeded"), static_cast<int32>((*CompletedResults)[2]), static_cast<int32>(EPGXSaveResult::Success));
			}

			if (LiveSub)
			{
				LiveSub->ClearTestConfigs();
			}
			if (LiveGI)
			{
				PGXSaveTestHelpers::TearDownLocalTestGameInstance(LiveGI);
			}
			PGXSaveStabilizationTestPrivate::CleanupTestSubdir(TestDir);
			return true;
		}));

	return true;
}

// ============================================================================
// 5. Multi-PIE isolation and Profile budget enforcement
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXSave_Stabilization_MultiPIEAndProfileBudgets_Test,
	"PGX.Save.Stabilization.MultiPIEAndProfileBudgets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXSave_Stabilization_MultiPIEAndProfileBudgets_Test::RunTest(const FString& Parameters)
{
	UGameInstance* GI1 = PGXSaveTestHelpers::CreateLocalTestGameInstance();
	UGameInstance* GI2 = PGXSaveTestHelpers::CreateLocalTestGameInstance();
	if (!GI1 || !GI2)
	{
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI1);
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI2);
		AddError(TEXT("Failed to create dual GameInstances"));
		return false;
	}

	UPGXSaveSubsystem* Sub1 = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI1);
	UPGXSaveSubsystem* Sub2 = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI2);
	UPGXProfileSubsystem* Prof1 = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GI1);
	if (!TestNotNull(TEXT("Sub1"), Sub1) || !TestNotNull(TEXT("Sub2"), Sub2) || !TestNotNull(TEXT("Profile1"), Prof1))
	{
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI2);
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI1);
		return false;
	}

	const FGameplayTag ContextTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Context"));
	const FGameplayTag DomainTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));
	const FString TestDir = PGXSaveStabilizationTestPrivate::MakeTestSubdir(TEXT("MultiPIE"));

	UPGXSaveConfig* Config1 = PGXSaveStabilizationTestPrivate::MakeTestConfig(
		ContextTag, TestDir, /*bMultiDomain=*/false, /*bValidateChecksum=*/true, /*bCreateBackup=*/false);
	UPGXSaveConfig* Config2 = PGXSaveStabilizationTestPrivate::MakeTestConfig(
		ContextTag, TestDir, /*bMultiDomain=*/false, /*bValidateChecksum=*/true, /*bCreateBackup=*/false);

	Sub1->InjectTestConfig(Config1);
	Sub2->InjectTestConfig(Config2);

	const FString Path1 = Sub1->GetResolvedDomainFilePath(ContextTag, TEXT("SharedSlot"), DomainTag);
	const FString Path2 = Sub2->GetResolvedDomainFilePath(ContextTag, TEXT("SharedSlot"), DomainTag);
	TestTrue(TEXT("Simultaneous instances resolve isolated save paths"), !Path1.IsEmpty() && !Path2.IsEmpty() && Path1 != Path2);

	Sub1->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("inst")), 111);
	Sub2->GetSaveGame(DomainTag)->WriteInt(FName(TEXT("inst")), 222);
	TestEqual(TEXT("Sub1 save SharedSlot"), static_cast<int32>(Sub1->SaveContext(ContextTag, TEXT("SharedSlot"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("Sub2 save SharedSlot"), static_cast<int32>(Sub2->SaveContext(ContextTag, TEXT("SharedSlot"))), static_cast<int32>(EPGXSaveResult::Success));

	Sub1->ClearDomain(DomainTag);
	Sub2->ClearDomain(DomainTag);
	TestEqual(TEXT("Sub1 load SharedSlot"), static_cast<int32>(Sub1->LoadContext(ContextTag, TEXT("SharedSlot"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("Sub2 load SharedSlot"), static_cast<int32>(Sub2->LoadContext(ContextTag, TEXT("SharedSlot"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("Sub1 isolated data"), Sub1->GetLoadedSaveGame(DomainTag)->ReadInt(FName(TEXT("inst"))), 111);
	TestEqual(TEXT("Sub2 isolated data"), Sub2->GetLoadedSaveGame(DomainTag)->ReadInt(FName(TEXT("inst"))), 222);

	// Profile budget enforcement via OnProfileChangedNative
	const FPGXResolvedProfile BaselineProfile = Prof1->GetResolvedProfile();
	FPGXResolvedProfile DenySaveProfile = BaselineProfile;
	DenySaveProfile.Capabilities.bAllowSaveData = false;
	Prof1->OnProfileChangedNative.Broadcast(BaselineProfile, DenySaveProfile);

	TestTrue(TEXT("Save rejected when Profile bAllowSaveData=false"),
		Sub1->SaveContext(ContextTag, TEXT("DeniedSlot")) != EPGXSaveResult::Success);
	TestFalse(TEXT("DeniedSlot was not written to disk"), Sub1->DoesSlotExist(ContextTag, TEXT("DeniedSlot")));

	// Re-allow SaveData and require compression via Profile policy even when Config->bCompressSaveData=false
	FPGXResolvedProfile CompressProfile = BaselineProfile;
	CompressProfile.Capabilities.bAllowSaveData = true;
	CompressProfile.Policies.Security.bRequireCompression = true;
	Prof1->OnProfileChangedNative.Broadcast(DenySaveProfile, CompressProfile);

	TestEqual(TEXT("Save CompressedByProfile succeeds"),
		static_cast<int32>(Sub1->SaveContext(ContextTag, TEXT("CompressedByProfile"))),
		static_cast<int32>(EPGXSaveResult::Success));

	TArray<uint8> DiskBytes;
	const FString CompPath = Sub1->GetResolvedDomainFilePath(ContextTag, TEXT("CompressedByProfile"), DomainTag);
	TestTrue(TEXT("Read CompressedByProfile bytes"), PGXSaveTestHelpers::LoadFileBytes(CompPath, DiskBytes));
	TestTrue(TEXT("Profile bRequireCompression forced PGXS compression flag"),
		DiskBytes.Num() >= 14 && DiskBytes[0] == 'P' && DiskBytes[1] == 'G' && DiskBytes[2] == 'X' && DiskBytes[3] == 'S' && (DiskBytes[5] & 0x01) != 0);

	// Restore baseline profile and enforce MaxSaveSlots=2 cap
	Prof1->OnProfileChangedNative.Broadcast(CompressProfile, BaselineProfile);
	Sub1->DeleteSlot(ContextTag, TEXT("SharedSlot"));
	Sub1->DeleteSlot(ContextTag, TEXT("CompressedByProfile"));
	Config1->MaxSaveSlots = 2;

	TestEqual(TEXT("CapSlot1 succeeds"), static_cast<int32>(Sub1->SaveContext(ContextTag, TEXT("CapSlot1"))), static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("CapSlot2 succeeds"), static_cast<int32>(Sub1->SaveContext(ContextTag, TEXT("CapSlot2"))), static_cast<int32>(EPGXSaveResult::Success));
	TestTrue(TEXT("CapSlot3 rejected when MaxSaveSlots=2"),
		Sub1->SaveContext(ContextTag, TEXT("CapSlot3")) != EPGXSaveResult::Success);
	TestEqual(TEXT("Overwriting existing CapSlot1 allowed at cap"),
		static_cast<int32>(Sub1->SaveContext(ContextTag, TEXT("CapSlot1"))),
		static_cast<int32>(EPGXSaveResult::Success));

	Sub1->ClearTestConfigs();
	Sub2->ClearTestConfigs();
	PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI2);
	PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI1);
	PGXSaveStabilizationTestPrivate::CleanupTestSubdir(TestDir);
	return true;
}

// ============================================================================
// 6. Pure BP read queries, slot name validation, and BFS versioning rollback
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXSave_Stabilization_PureReadsSlotValidationAndVersioningBFS_Test,
	"PGX.Save.Stabilization.PureReadsSlotValidationAndVersioningBFS",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXSave_Stabilization_PureReadsSlotValidationAndVersioningBFS_Test::RunTest(const FString& Parameters)
{
	UGameInstance* GI = PGXSaveTestHelpers::CreateLocalTestGameInstance();
	if (!GI)
	{
		AddError(TEXT("Failed to create test GameInstance"));
		return false;
	}

	UPGXSaveSubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI);
	if (!TestNotNull(TEXT("SaveSubsystem resolved"), Sub))
	{
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
		return false;
	}

	const FGameplayTag ContextTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Context"));
	const FGameplayTag DomainTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));
	const FString TestDir = PGXSaveStabilizationTestPrivate::MakeTestSubdir(TEXT("PureBFS"));
	UPGXSaveConfig* Config = PGXSaveStabilizationTestPrivate::MakeTestConfig(
		ContextTag, TestDir, /*bMultiDomain=*/false, /*bValidateChecksum=*/false, /*bCreateBackup=*/false);
	Sub->InjectTestConfig(Config);

	// Pure reads must NOT allocate SaveGame instance when unloaded
	TestNull(TEXT("Precondition: domain not loaded"), Sub->GetLoadedSaveGame(DomainTag));
	TestEqual(TEXT("ReadSaveDataInt returns default"), UPGXSaveBlueprintLibrary::ReadSaveDataInt(GI, DomainTag, FName(TEXT("Score")), 77), 77);
	TestEqual(TEXT("GetSaveFormatVersion returns 0"), UPGXSaveBlueprintLibrary::GetSaveFormatVersion(GI, DomainTag), 0);
	TestNull(TEXT("Pure read queries MUST NOT instantiate SaveGame"), Sub->GetLoadedSaveGame(DomainTag));

	// Slot name path traversal / reserved device rejection
	TestFalse(TEXT("Empty slot name rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT("")));
	TestFalse(TEXT("Dot rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT(".")));
	TestFalse(TEXT("DotDot rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT("..")));
	TestFalse(TEXT("Traversal rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT("../escape")));
	TestFalse(TEXT("Slash rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT("sub/slot")));
	TestFalse(TEXT("Backslash rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT("sub\\slot")));
	TestFalse(TEXT("Reserved device CON rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT("CON")));
	TestFalse(TEXT("Reserved device COM1 rejected"), UPGXSaveSerializer::IsValidSlotName(TEXT("com1")));
	TestTrue(TEXT("Valid Slot_01 accepted"), UPGXSaveSerializer::IsValidSlotName(TEXT("Slot_01")));
	TestTrue(TEXT("Valid QuickSave accepted"), UPGXSaveSerializer::IsValidSlotName(TEXT("QuickSave")));

	// Domain-scoped BFS migration path & transactional failure rollback
	const FGameplayTag MigDomain = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Operation.Delete"));
	FPGXSaveVersioning::RegisterMigrationForDomain(MigDomain, 1, 2, [](UPGXSaveGame* SG) -> bool
	{
		SG->WriteInt(FName(TEXT("DeadEnd")), 1);
		return true;
	});
	FPGXSaveVersioning::RegisterMigrationForDomain(MigDomain, 1, 3, [](UPGXSaveGame* SG) -> bool
	{
		SG->WriteInt(FName(TEXT("Sum")), SG->ReadInt(FName(TEXT("Sum"))) + 30);
		return true;
	});
	FPGXSaveVersioning::RegisterMigrationForDomain(MigDomain, 3, 4, [](UPGXSaveGame* SG) -> bool
	{
		SG->WriteInt(FName(TEXT("Sum")), SG->ReadInt(FName(TEXT("Sum"))) + 40);
		return true;
	});
	FPGXSaveVersioning::RegisterMigrationForDomain(MigDomain, 4, 5, [](UPGXSaveGame* SG) -> bool
	{
		SG->WriteInt(FName(TEXT("DirtyBeforeFail")), 999);
		return false;
	});

	TestTrue(TEXT("BFS finds 1->3->4 path past dead-end 1->2"), FPGXSaveVersioning::HasMigrationPath(1, 4, MigDomain));

	UPGXSaveGame* MigSG = NewObject<UPGXSaveGame>(GetTransientPackage(), UPGXSaveGame::StaticClass(), NAME_None, RF_Transient);
	MigSG->DomainTag = MigDomain;
	MigSG->SaveFormatVersion = 1;
	MigSG->WriteInt(FName(TEXT("Sum")), 5);

	TestEqual(TEXT("BFS migration 1->4 succeeds"),
		static_cast<int32>(FPGXSaveVersioning::MigrateToVersion(MigSG, 4, MigDomain)),
		static_cast<int32>(EPGXSaveResult::Success));
	TestEqual(TEXT("Version updated to 4"), MigSG->SaveFormatVersion, 4);
	TestEqual(TEXT("BFS sum 5+30+40=75"), MigSG->ReadInt(FName(TEXT("Sum"))), 75);
	TestFalse(TEXT("Dead-end 1->2 was NOT taken"), MigSG->HasKey(FName(TEXT("DeadEnd"))));

	// Failing step 4->5 must roll back partial writes and version
	AddExpectedError(TEXT("\\[Versioning\\] Migration v4 -> v5 FAILED"), EAutomationExpectedErrorFlags::Contains, 1);
	TestEqual(TEXT("Failing migration 4->5 returns Failed"),
		static_cast<int32>(FPGXSaveVersioning::MigrateToVersion(MigSG, 5, MigDomain)),
		static_cast<int32>(EPGXSaveResult::Failed));
	TestEqual(TEXT("Version rolled back to 4"), MigSG->SaveFormatVersion, 4);
	TestFalse(TEXT("Partial DirtyBeforeFail key rolled back"), MigSG->HasKey(FName(TEXT("DirtyBeforeFail"))));

	// Slot enumeration parity: MultiSlot skips empty subdirectories; SingleSlot detects domain[1] when domain[0] is optional/missing
	TestEqual(TEXT("Temp slot for resolving context path"),
		static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("TempSeed"))),
		static_cast<int32>(EPGXSaveResult::Success));
	const FString SeedFile = Sub->GetResolvedDomainFilePath(ContextTag, TEXT("TempSeed"), DomainTag);
	const FString ContextRoot = FPaths::GetPath(FPaths::GetPath(SeedFile));
	Sub->DeleteSlot(ContextTag, TEXT("TempSeed"));
	const FString EmptySubdirPath = ContextRoot / TEXT("EmptyOrphanFolder");
	IFileManager::Get().MakeDirectory(*EmptySubdirPath, true);
	TestEqual(TEXT("MultiSlot GetAllSlots skips empty orphan subdirectories"), Sub->GetAllSlots(ContextTag).Num(), 0);

	const FGameplayTag Domain1Req = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Operation.Load"));
	UPGXSaveConfig* TwoDomSingle = NewObject<UPGXSaveConfig>(
		GetTransientPackage(), UPGXSaveConfig::StaticClass(), NAME_None, RF_Transient);
	TwoDomSingle->ContextTag = ContextTag;
	TwoDomSingle->SaveMode = EPGXSaveMode::SingleSlot;
	TwoDomSingle->BaseDirectory = TestDir;
	TwoDomSingle->bValidateChecksum = false;
	TwoDomSingle->bCreateBackupBeforeSave = false;
	TwoDomSingle->bAutoSaveEnabled = false;
	{
		FPGXSaveDomainEntry OptFirst;
		OptFirst.DomainTag = DomainTag;
		OptFirst.SaveGameClass = UPGXSaveGame::StaticClass();
		OptFirst.bRequired = false;
		TwoDomSingle->SaveDomains.Add(OptFirst);

		FPGXSaveDomainEntry ReqSecond;
		ReqSecond.DomainTag = Domain1Req;
		ReqSecond.SaveGameClass = UPGXSaveGame::StaticClass();
		ReqSecond.bRequired = true;
		TwoDomSingle->SaveDomains.Add(ReqSecond);
	}
	Sub->ClearTestConfigs();
	Sub->InjectTestConfig(TwoDomSingle);
	Sub->GetSaveGame(Domain1Req)->WriteInt(FName(TEXT("only2")), 42);
	TestEqual(TEXT("SingleSlot save with domain[1]"),
		static_cast<int32>(Sub->SaveContext(ContextTag, TEXT("Save"))),
		static_cast<int32>(EPGXSaveResult::Success));
	// Remove domain[0] if present so only domain[1] exists on disk
	const FString Dom0Path = Sub->GetResolvedDomainFilePath(ContextTag, TEXT("Save"), DomainTag);
	if (!Dom0Path.IsEmpty() && FPaths::FileExists(Dom0Path))
	{
		IFileManager::Get().Delete(*Dom0Path);
	}
	TestTrue(TEXT("SingleSlot DoesSlotExist returns true when only domain[1] exists"), Sub->DoesSlotExist(ContextTag, TEXT("Save")));
	TestEqual(TEXT("SingleSlot GetAllSlots matches DoesSlotExist (returns 1)"), Sub->GetAllSlots(ContextTag).Num(), 1);

	Sub->ClearTestConfigs();
	PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
	PGXSaveStabilizationTestPrivate::CleanupTestSubdir(TestDir);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

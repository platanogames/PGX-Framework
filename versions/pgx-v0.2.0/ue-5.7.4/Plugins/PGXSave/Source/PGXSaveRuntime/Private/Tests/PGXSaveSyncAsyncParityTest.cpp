// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/PGXSaveTestHelpers.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveConfig.h"
#include "PGXSaveGame.h"
#include "PGXSaveSerializer.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"

/**
 * EN: Sync/async persistence parity contract. Equivalent input saved through the
 *     synchronous and asynchronous entry points must produce byte-equivalent files.
 *     Migration-chain parity requires a separate fixture with a registered migrator.
 * ES: Contrato de paridad de persistencia sync/async. El mismo input guardado por los
 *     entry points sincrono y asincrono debe producir archivos byte-equivalentes.
 *     La paridad de migracion requiere un fixture separado con migrator registrado.
 */

namespace
{
	// EN: Maximum wall-clock seconds to wait for an async save to drain.
	// ES: Segundos maximos de wall-clock para esperar que un save async drene.
	constexpr double GPGXAsyncSaveTimeoutSeconds = 5.0;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXSave_SyncAsyncParity_Test,
	"PGX.Save.SyncAsyncParity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXSave_SyncAsyncParity_Test::RunTest(const FString& Parameters)
{
#if WITH_EDITOR
	UGameInstance* GameInstance = PGXSaveTestHelpers::CreateLocalTestGameInstance();
	if (!GameInstance)
	{
		AddError(TEXT("Test setup: failed to create local UGameInstance fixture"));
		return false;
	}

	UPGXSaveSubsystem* SaveSubsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GameInstance);
	if (!SaveSubsystem)
	{
		AddError(TEXT("Test setup: UPGXSaveSubsystem missing"));
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GameInstance);
		return false;
	}

	const FGameplayTag TestContextTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Context"));
	const FGameplayTag TestDomainTag = FGameplayTag::RequestGameplayTag(TEXT("PGX.Save.Domain"));

	if (!TestContextTag.IsValid() || !TestDomainTag.IsValid())
	{
		AddError(TEXT("Test setup: failed to register native gameplay tags"));
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GameInstance);
		return false;
	}

	UPGXSaveConfig* TestConfig = NewObject<UPGXSaveConfig>(
		GetTransientPackage(),
		UPGXSaveConfig::StaticClass(),
		NAME_None,
		RF_Transient);
	if (!TestConfig)
	{
		AddError(TEXT("Test setup: NewObject<UPGXSaveConfig> returned null"));
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GameInstance);
		return false;
	}

	TestConfig->ContextTag = TestContextTag;
	TestConfig->SaveMode = EPGXSaveMode::MultiSlot;
	TestConfig->bValidateChecksum = true;
	TestConfig->bCreateBackupBeforeSave = false;
	TestConfig->bCompressSaveData = false;

	FPGXSaveDomainEntry DomainEntry;
	DomainEntry.DomainTag = TestDomainTag;
	DomainEntry.SaveGameClass = UPGXSaveGame::StaticClass();
	DomainEntry.bRequired = true;
	TestConfig->SaveDomains.Add(DomainEntry);

	SaveSubsystem->InjectTestConfig(TestConfig);

	const FString SyncSlot = PGXSaveTestHelpers::MakeUniqueTestSlotName(TEXT("SyncAsyncParity_Sync"));
	const FString AsyncSlot = PGXSaveTestHelpers::MakeUniqueTestSlotName(TEXT("SyncAsyncParity_Async"));

	// EN: Step 1 — sync save (canonical reference output).
	// ES: Step 1 — sync save (output canonico de referencia).
	const EPGXSaveResult SyncResult = SaveSubsystem->SaveContext(TestContextTag, SyncSlot);
	if (SyncResult != EPGXSaveResult::Success)
	{
		AddError(FString::Printf(
			TEXT("Test setup: sync SaveContext failed result=%d"),
			static_cast<int32>(SyncResult)));
		SaveSubsystem->ClearTestConfigs();
		PGXSaveTestHelpers::TearDownLocalTestGameInstance(GameInstance);
		return false;
	}

	// EN: Phase 2 — kick off async save. We poll IsSaveInProgress via a latent
	//     command up to GPGXAsyncSaveTimeoutSeconds. Async result code is not
	//     surfaced through subsystem return (void); we infer success by file
	//     presence + use ComparePipelineOutcomes for byte equivalence.
	// ES: Phase 2 — disparar async save. Polleamos IsSaveInProgress via comando
	//     latente hasta GPGXAsyncSaveTimeoutSeconds. El codigo de resultado
	//     async no se superficiea por el retorno del subsistema (void); inferimos
	//     exito por presencia del archivo + usamos ComparePipelineOutcomes para
	//     equivalencia de bytes.
	SaveSubsystem->SaveContextAsync(TestContextTag, AsyncSlot);

	const double Deadline = FPlatformTime::Seconds() + GPGXAsyncSaveTimeoutSeconds;
	TWeakObjectPtr<UPGXSaveSubsystem> WeakSub(SaveSubsystem);
	TWeakObjectPtr<UGameInstance> WeakGI(GameInstance);
	TSharedRef<bool> bTimedOut = MakeShared<bool>(false);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
		[WeakSub, Deadline, bTimedOut]() -> bool
		{
			if (!WeakSub.IsValid())
			{
				return true;
			}
			if (!WeakSub->IsSaveInProgress() && !WeakSub->IsLoadInProgress())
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

	// EN: Phase 3 — async settled. Compare persisted bytes + cleanup.
	// ES: Phase 3 — async asentado. Comparar bytes persistidos + cleanup.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
		[this, WeakSub, WeakGI, bTimedOut, TestContextTag, SyncSlot, AsyncSlot, SyncResult]() -> bool
		{
			UPGXSaveSubsystem* Sub = WeakSub.Get();
			UGameInstance* GI = WeakGI.Get();
			TestFalse(TEXT("sync/async-parity: async save did not time out"), *bTimedOut);
			TestNotNull(TEXT("sync/async-parity: subsystem remains valid"), Sub);

			if (!Sub)
			{
				if (GI)
				{
					PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
				}
				return true;
			}

			TArray<uint8> SyncBytes;
			TArray<uint8> AsyncBytes;

			const FString SyncPath = PGXSaveTestHelpers::ResolveFirstDomainFilePath(
				Sub, TestContextTag, SyncSlot);
			const FString AsyncPath = PGXSaveTestHelpers::ResolveFirstDomainFilePath(
				Sub, TestContextTag, AsyncSlot);

			const bool bSyncRead = PGXSaveTestHelpers::LoadFileBytes(SyncPath, SyncBytes);
			const bool bAsyncRead = PGXSaveTestHelpers::LoadFileBytes(AsyncPath, AsyncBytes);

			TestTrue(TEXT("sync/async-parity sync save produced a readable file"), bSyncRead);
			TestTrue(TEXT("sync/async-parity async save produced a readable file"), bAsyncRead);

			const EPGXSaveResult AsyncResult = bAsyncRead && AsyncBytes.Num() > 0
				? EPGXSaveResult::Success
				: EPGXSaveResult::Failed;

			UPGXSaveGame* SyncSaveGame = bSyncRead
				? UPGXSaveSerializer::DeserializeFromMemory(SyncBytes)
				: nullptr;
			UPGXSaveGame* AsyncSaveGame = bAsyncRead
				? UPGXSaveSerializer::DeserializeFromMemory(AsyncBytes)
				: nullptr;

			const bool bDeserialized = SyncSaveGame != nullptr && AsyncSaveGame != nullptr;
			TestTrue(TEXT("sync/async-parity persisted payloads deserialize"), bDeserialized);

			TArray<uint8> CanonicalSyncBytes;
			TArray<uint8> CanonicalAsyncBytes;
			bool bSyncCanonicalized = false;
			bool bAsyncCanonicalized = false;
			if (bDeserialized)
			{
				SyncSaveGame->SaveTimestamp = FDateTime();
				AsyncSaveGame->SaveTimestamp = FDateTime();
				bSyncCanonicalized = UPGXSaveSerializer::SerializeToMemory(SyncSaveGame, CanonicalSyncBytes);
				bAsyncCanonicalized = UPGXSaveSerializer::SerializeToMemory(AsyncSaveGame, CanonicalAsyncBytes);
			}

			TestTrue(TEXT("sync/async-parity sync payload canonicalizes"), bSyncCanonicalized);
			TestTrue(TEXT("sync/async-parity async payload canonicalizes"), bAsyncCanonicalized);

			FString DiffSummary;
			const bool bEquivalent = PGXSaveTestHelpers::ComparePipelineOutcomes(
				SyncResult, AsyncResult, CanonicalSyncBytes, CanonicalAsyncBytes, DiffSummary);

			TestTrue(
				FString::Printf(
					TEXT("sync/async-parity: sync vs async save persisted bytes parity: %s"),
					*DiffSummary),
				bEquivalent);

			// EN: Cleanup — delete both slots + clear injected configs + tear down fixture.
			// ES: Cleanup — borrar ambos slots + limpiar configs inyectados + tear down del fixture.
			Sub->DeleteSlot(TestContextTag, SyncSlot);
			Sub->DeleteSlot(TestContextTag, AsyncSlot);
			Sub->ClearTestConfigs();
			if (GI)
			{
				PGXSaveTestHelpers::TearDownLocalTestGameInstance(GI);
			}

			return true;
		}));

	return true;
#else
	AddWarning(TEXT("sync/async-parity test requires WITH_EDITOR (uses InjectTestConfig)"));
	return true;
#endif
}

#endif // WITH_DEV_AUTOMATION_TESTS

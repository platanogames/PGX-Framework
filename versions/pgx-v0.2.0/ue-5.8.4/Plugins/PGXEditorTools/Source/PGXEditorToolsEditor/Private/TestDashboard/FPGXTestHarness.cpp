// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "TestDashboard/FPGXTestHarness.h"

// EN: Subsystem headers for injection API / ES: Headers de subsistemas para API de inyeccion
#include "PGXAudioSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXAudioConfig.h"
#include "Data/PGXAudioChannelConfig.h"
#include "PGXPSOSubsystem.h"
#include "PGXPSOWarmUpConfig.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveConfig.h"
#include "PGXSaveTypes.h"
#include "PGXSaveGame.h"
#include "Construction/PGXWorldConstructionSubsystem.h"
#include "Construction/PGXGameModeConstruction.h"
#include "Construction/PGXPlayerControllerConstruction.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/PGXMessageConfig.h"
#include "EventHandler/PGXEventHandlerSubsystem.h"
#include "EventHandler/PGXEventHandlerConfig.h"

#include "GameplayTagContainer.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"

// ============================================================================
// EN: Test gameplay tag helpers — created on-demand via RequestGameplayTag
//     (cannot use UE_DEFINE_GAMEPLAY_TAG_STATIC in Editor modules)
// ES: Helpers de tags de test — creados on-demand via RequestGameplayTag
//     (no se puede usar UE_DEFINE_GAMEPLAY_TAG_STATIC en modulos Editor)
// ============================================================================

namespace PGXTestTags
{
	static FGameplayTag AudioSFX()    { return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Test.Audio.Channel.SFX")), false); }
	static FGameplayTag AudioMusic()  { return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Test.Audio.Channel.Music")), false); }
	static FGameplayTag SaveContext() { return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Test.Save.Context")), false); }
	static FGameplayTag SaveDomain()  { return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Test.Save.Domain.Main")), false); }
}

DEFINE_LOG_CATEGORY_STATIC(LogPGXTestHarness, Log, All);

// ============================================================================
// EN: Setup / Teardown
// ES: Setup / Teardown
// ============================================================================

void FPGXTestHarness::Setup(UWorld* PIEWorld)
{
	if (IsActive())
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("Setup called while already active — call Teardown first"));
		return;
	}

	if (!IsValid(PIEWorld))
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("Setup — null PIEWorld"));
		return;
	}

	BoundWorld = PIEWorld;
	PGX_LOG_INFO(LogPGXTestHarness, TEXT("========== TestHarness Setup START =========="));

	SetupSystem(PIEWorld, TEXT("Construction"));
	SetupSystem(PIEWorld, TEXT("Audio"));
	SetupSystem(PIEWorld, TEXT("PSO"));
	SetupSystem(PIEWorld, TEXT("Save"));
	SetupSystem(PIEWorld, TEXT("Message"));
	SetupSystem(PIEWorld, TEXT("EventHandler"));

	bIsActive = true;
	PGX_LOG_INFO(LogPGXTestHarness, TEXT("========== TestHarness Setup END — %d objects created =========="),
		CreatedObjects.Num());
}

void FPGXTestHarness::SetupSystem(UWorld* PIEWorld, const FString& SystemName)
{
	if (!IsValid(PIEWorld))
	{
		return;
	}

	BoundWorld = PIEWorld;
	if (ActiveSystems.Contains(SystemName))
	{
		return;
	}

	if (SystemName == TEXT("Construction"))      { SetupConstruction(PIEWorld); }
	else if (SystemName == TEXT("Audio"))        { SetupAudio(PIEWorld); }
	else if (SystemName == TEXT("PSO"))          { SetupPSO(PIEWorld); }
	else if (SystemName == TEXT("Save"))         { SetupSave(PIEWorld); }
	else if (SystemName == TEXT("Message"))      { SetupMessage(PIEWorld); }
	else if (SystemName == TEXT("EventHandler")) { SetupEventHandler(PIEWorld); }
	else
	{
		return;
	}

	ActiveSystems.Add(SystemName);
}

void FPGXTestHarness::Teardown()
{
	if (!IsActive())
	{
		return;
	}

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("========== TestHarness Teardown START =========="));

	// EN: Find PIE world from BoundWorld or engine contexts
	// ES: Buscar PIE world desde BoundWorld o contextos del engine
	UWorld* PIEWorld = BoundWorld.Get();
	if (!IsValid(PIEWorld) && GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && IsValid(Context.World()))
			{
				PIEWorld = Context.World();
				break;
			}
		}
	}

	const TArray<FString> SystemsToTeardown = ActiveSystems.Array();
	for (const FString& SysName : SystemsToTeardown)
	{
		TeardownSystem(PIEWorld, SysName);
	}

	// EN: Release all strong refs — transient objects become GC candidates
	// ES: Liberar todas las strong refs — objetos transient se vuelven candidatos de GC
	ActiveSystems.Empty();
	CreatedObjects.Empty();
	BoundWorld.Reset();
	bIsActive = false;

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("========== TestHarness Teardown END =========="));
}

void FPGXTestHarness::TeardownSystem(UWorld* PIEWorld, const FString& SystemName)
{
	if (!ActiveSystems.Contains(SystemName))
	{
		return;
	}

	UWorld* TargetWorld = IsValid(PIEWorld) ? PIEWorld : BoundWorld.Get();
	if (IsValid(TargetWorld))
	{
		if (SystemName == TEXT("Message"))           { TeardownMessage(TargetWorld); }
		else if (SystemName == TEXT("EventHandler")) { TeardownEventHandler(TargetWorld); }
		else if (SystemName == TEXT("Audio"))        { TeardownAudio(TargetWorld); }
		else if (SystemName == TEXT("PSO"))          { TeardownPSO(TargetWorld); }
		else if (SystemName == TEXT("Save"))         { TeardownSave(TargetWorld); }
		else if (SystemName == TEXT("Construction")) { TeardownConstruction(TargetWorld); }
	}
	else if (SystemName == TEXT("Construction"))
	{
		SavedOverrides.bSaved = false;
		SavedOverrides.PrevGameMode.Reset();
		SavedOverrides.PrevPlayerController.Reset();
	}

	ActiveSystems.Remove(SystemName);
	if (ActiveSystems.Num() == 0 && !bIsActive)
	{
		CreatedObjects.Empty();
		BoundWorld.Reset();
	}
}

// ============================================================================
// EN: Audio — 1x UPGXAudioConfig + 2x UPGXAudioChannelConfig (SFX + Music)
// ES: Audio — 1x UPGXAudioConfig + 2x UPGXAudioChannelConfig (SFX + Music)
// ============================================================================

void FPGXTestHarness::SetupAudio(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXAudioSubsystem* AudioSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXAudioSubsystem>(GI) : nullptr;
	if (!AudioSub)
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("SetupAudio — AudioSubsystem not found, skipping"));
		return;
	}

	// EN: Audio system config DA (defaults are valid) / ES: Config DA del sistema de audio (defaults son validos)
	auto* AudioCfg = NewObject<UPGXAudioConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	CreatedObjects.Add(TStrongObjectPtr<UObject>(AudioCfg));
	AudioSub->InjectTestAudioConfig(AudioCfg);

	// EN: SFX channel config / ES: Config de canal SFX
	auto* SfxConfig = NewObject<UPGXAudioChannelConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	SfxConfig->ChannelTag = PGXTestTags::AudioSFX();
	SfxConfig->ChannelDisplayName = FText::FromString(TEXT("Test SFX"));
	SfxConfig->DefaultVolume = 0.8f;
	SfxConfig->MaxConcurrent = 8;
	CreatedObjects.Add(TStrongObjectPtr<UObject>(SfxConfig));
	AudioSub->InjectTestChannelConfig(SfxConfig);

	// EN: Music channel config / ES: Config de canal Music
	auto* MusicConfig = NewObject<UPGXAudioChannelConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	MusicConfig->ChannelTag = PGXTestTags::AudioMusic();
	MusicConfig->ChannelDisplayName = FText::FromString(TEXT("Test Music"));
	MusicConfig->DefaultVolume = 0.6f;
	MusicConfig->MaxConcurrent = 1;
	CreatedObjects.Add(TStrongObjectPtr<UObject>(MusicConfig));
	AudioSub->InjectTestChannelConfig(MusicConfig);

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("SetupAudio — injected 1 AudioConfig + 2 ChannelConfigs"));
}

void FPGXTestHarness::TeardownAudio(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXAudioSubsystem* AudioSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXAudioSubsystem>(GI) : nullptr;
	if (AudioSub)
	{
		AudioSub->ClearTestChannelConfigs();
		AudioSub->ClearTestAudioConfig();
	}
}

// ============================================================================
// EN: PSO — 1x UPGXPSOWarmUpConfig (manual activation, empty entries)
// ES: PSO — 1x UPGXPSOWarmUpConfig (activacion manual, entries vacios)
// ============================================================================

void FPGXTestHarness::SetupPSO(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXPSOSubsystem* PSOSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXPSOSubsystem>(GI) : nullptr;
	if (!PSOSub)
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("SetupPSO — PSOSubsystem not found, skipping"));
		return;
	}

	auto* PSOConfig = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	PSOConfig->ActivationMode = EPGXPSOActivationMode::OnExplicitCall;
	PSOConfig->bSaveCacheAfterWarmUp = false;
	// EN: Entries left empty — test only validates discovery, not compilation
	// ES: Entries dejados vacios — test solo valida descubrimiento, no compilacion
	CreatedObjects.Add(TStrongObjectPtr<UObject>(PSOConfig));
	PSOSub->InjectTestConfig(PSOConfig);

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("SetupPSO — injected 1 test PSOWarmUpConfig"));
}

void FPGXTestHarness::TeardownPSO(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXPSOSubsystem* PSOSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXPSOSubsystem>(GI) : nullptr;
	if (PSOSub)
	{
		PSOSub->ClearTestConfigs();
	}
}

// ============================================================================
// EN: Save — 1x UPGXSaveConfig with 1 context + 1 domain
// ES: Save — 1x UPGXSaveConfig con 1 contexto + 1 dominio
// ============================================================================

void FPGXTestHarness::SetupSave(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXSaveSubsystem* SaveSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI) : nullptr;
	if (!SaveSub)
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("SetupSave — SaveSubsystem not found, skipping"));
		return;
	}

	auto* SaveConfig = NewObject<UPGXSaveConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	SaveConfig->ContextTag = PGXTestTags::SaveContext();
	SaveConfig->ContextDisplayName = FText::FromString(TEXT("Test Context"));

	// EN: Add one domain with base UPGXSaveGame class / ES: Agregar un dominio con clase base UPGXSaveGame
	FPGXSaveDomainEntry Domain;
	Domain.DomainTag = PGXTestTags::SaveDomain();
	Domain.DisplayName = FText::FromString(TEXT("Test Main Domain"));
	Domain.SaveGameClass = UPGXSaveGame::StaticClass();
	Domain.bRequired = true;
	SaveConfig->SaveDomains.Add(Domain);

	CreatedObjects.Add(TStrongObjectPtr<UObject>(SaveConfig));
	SaveSub->InjectTestConfig(SaveConfig);

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("SetupSave — injected 1 test SaveConfig (1 context, 1 domain)"));
}

void FPGXTestHarness::TeardownSave(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXSaveSubsystem* SaveSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI) : nullptr;
	if (SaveSub)
	{
		SaveSub->ClearTestConfigs();
	}
}

// ============================================================================
// EN: Construction — Per-world transient overrides (never mutates CDO settings)
// ES: Construction — Overrides transient por mundo (nunca muta CDO settings)
// ============================================================================

void FPGXTestHarness::SetupConstruction(UWorld* World)
{
	UPGXWorldConstructionSubsystem* WorldSub = IsValid(World)
		? FPGXSubsystemResolver::GetWorldSubsystem<UPGXWorldConstructionSubsystem>(World)
		: nullptr;
	if (!IsValid(WorldSub))
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("SetupConstruction — WorldConstructionSubsystem not found, skipping"));
		return;
	}

	SavedOverrides.PrevGameMode = WorldSub->GameModeOverride;
	SavedOverrides.PrevPlayerController = WorldSub->PlayerControllerOverride;
	SavedOverrides.bSaved = true;

	if (!IsValid(WorldSub->GameModeOverride))
	{
		auto* TempGM = NewObject<UPGXGameModeConstruction>(GetTransientPackage(), NAME_None, RF_Transient);
		CreatedObjects.Add(TStrongObjectPtr<UObject>(TempGM));
		WorldSub->GameModeOverride = TempGM;
	}

	if (!IsValid(WorldSub->PlayerControllerOverride))
	{
		auto* TempPC = NewObject<UPGXPlayerControllerConstruction>(GetTransientPackage(), NAME_None, RF_Transient);
		CreatedObjects.Add(TStrongObjectPtr<UObject>(TempPC));
		WorldSub->PlayerControllerOverride = TempPC;
	}

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("SetupConstruction — applied transient per-world overrides without touching CDO"));
}

void FPGXTestHarness::TeardownConstruction(UWorld* World)
{
	if (!SavedOverrides.bSaved)
	{
		return;
	}

	if (UPGXWorldConstructionSubsystem* WorldSub = IsValid(World)
		? FPGXSubsystemResolver::GetWorldSubsystem<UPGXWorldConstructionSubsystem>(World)
		: nullptr)
	{
		WorldSub->GameModeOverride = SavedOverrides.PrevGameMode.Get();
		WorldSub->PlayerControllerOverride = SavedOverrides.PrevPlayerController.Get();
		PGX_LOG_INFO(LogPGXTestHarness, TEXT("TeardownConstruction — restored per-world overrides"));
	}

	SavedOverrides.PrevGameMode.Reset();
	SavedOverrides.PrevPlayerController.Reset();
	SavedOverrides.bSaved = false;
}

// ============================================================================
// EN: Message — 1x UPGXMessageConfig (test values)
// ES: Message — 1x UPGXMessageConfig (valores de test)
// ============================================================================

void FPGXTestHarness::SetupMessage(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXMessageSubsystem* MsgSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(GI) : nullptr;
	if (!MsgSub)
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("SetupMessage — MessageSubsystem not found, skipping"));
		return;
	}

	auto* MsgCfg = NewObject<UPGXMessageConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	MsgCfg->MaxMessageHistory = 50;
	MsgCfg->bLogBroadcasts = true;
	MsgCfg->bEnablePartialMatching = true;
	CreatedObjects.Add(TStrongObjectPtr<UObject>(MsgCfg));
	MsgSub->InjectTestConfig(MsgCfg);

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("SetupMessage — injected 1 test MessageConfig (MaxHistory=50)"));
}

void FPGXTestHarness::TeardownMessage(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXMessageSubsystem* MsgSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(GI) : nullptr;
	if (MsgSub)
	{
		MsgSub->ClearTestConfigs();
	}
}

// ============================================================================
// EN: EventHandler — 1x UPGXEventHandlerConfig (test values, no tables)
// ES: EventHandler — 1x UPGXEventHandlerConfig (valores de test, sin tablas)
// ============================================================================

void FPGXTestHarness::SetupEventHandler(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXEventHandlerSubsystem* EHSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXEventHandlerSubsystem>(GI) : nullptr;
	if (!EHSub)
	{
		PGX_LOG_WARNING(LogPGXTestHarness, TEXT("SetupEventHandler — EventHandlerSubsystem not found, skipping"));
		return;
	}

	auto* EHCfg = NewObject<UPGXEventHandlerConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	EHCfg->MaxCachedHandlers = 64;
	EHCfg->MaxExecutionDepth = 4;
	EHCfg->BlackboxBufferSize = 128;
	EHCfg->bLogExecutions = true;
	CreatedObjects.Add(TStrongObjectPtr<UObject>(EHCfg));
	EHSub->InjectTestConfig(EHCfg);

	PGX_LOG_INFO(LogPGXTestHarness, TEXT("SetupEventHandler — injected 1 test EventHandlerConfig (MaxCache=64, MaxDepth=4)"));
}

void FPGXTestHarness::TeardownEventHandler(UWorld* World)
{
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	UPGXEventHandlerSubsystem* EHSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXEventHandlerSubsystem>(GI) : nullptr;
	if (EHSub)
	{
		EHSub->ClearTestConfigs();
	}
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Backend/PGXAudioBackendModulation.h"
#include "PGXAudioLog.h"
#include "Logging/PGXLogMacros.h"
#include "PGXAudioConfig.h"
#include "PGXAudioSettings.h"
#include "PGXAudioSubsystem.h"
#include "Data/PGXAudioChannelConfig.h"
#include "Utils/PGXConfigResolution.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Modules/ModuleManager.h"
#include "SoundControlBus.h"
#include "SoundControlBusMix.h"
#include "AudioModulationStatics.h"

bool UPGXAudioBackendModulation::InitializeBackend(const UPGXAudioConfig* /*Config*/)
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("BackendModulation::Initialize — Setting up ControlBus/ControlBusMix backend"));

	if (!FModuleManager::Get().IsModuleLoaded(TEXT("AudioModulation")))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("BackendModulation::Initialize — AudioModulation module not loaded; falling back."));
		return false;
	}

	ChannelStates.Empty();
	RetainedChannelConfigs.Empty();
	RetainedControlBuses.Empty();
	LayerChannelOverrides.Empty();

	TMap<FGameplayTag, TObjectPtr<UPGXAudioChannelConfig>> ResolvedMap;
	const UPGXAudioSettings* Settings = GetDefault<UPGXAudioSettings>();
	if (Settings && !Settings->ChannelTable.IsNull())
	{
		PGX::ResolveMultiConfig<FPGXAudioChannelRow, UPGXAudioChannelConfig>(
			Settings->ChannelTable,
			ResolvedMap,
			TEXT("Audio"),
			[](const FPGXAudioChannelRow& Row) { return Row.ChannelTag; },
			[](const FPGXAudioChannelRow& Row) { return Row.ConfigRef; });
	}

	for (const auto& Pair : ResolvedMap)
	{
		if (IsValid(Pair.Value))
		{
			RegisterOrUpdateChannelConfig(Pair.Value);
		}
	}

	if (ChannelStates.IsEmpty())
	{
		const FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		const IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

		TArray<FAssetData> FoundChannelConfigs;
		AssetRegistry.GetAssetsByClass(UPGXAudioChannelConfig::StaticClass()->GetClassPathName(), FoundChannelConfigs, /*bSearchSubClasses=*/true);

		for (const FAssetData& AssetData : FoundChannelConfigs)
		{
			if (const UPGXAudioChannelConfig* ChannelConfig = Cast<UPGXAudioChannelConfig>(AssetData.GetAsset()))
			{
				RegisterOrUpdateChannelConfig(ChannelConfig);
			}
		}
	}

	if (const UPGXAudioSubsystem* OwnerSub = Cast<UPGXAudioSubsystem>(GetOuter()))
	{
		for (const TWeakObjectPtr<const UPGXAudioChannelConfig>& WeakCfg : OwnerSub->GetCachedChannelConfigs())
		{
			if (const UPGXAudioChannelConfig* ChannelConfig = WeakCfg.Get())
			{
				if (!ChannelStates.Contains(ChannelConfig->ChannelTag))
				{
					RegisterOrUpdateChannelConfig(ChannelConfig);
				}
			}
		}
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("BackendModulation::Initialize — %d channels registered"), ChannelStates.Num());

	bInitialized = true;
	return true;
}

void UPGXAudioBackendModulation::ShutdownBackend()
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("BackendModulation::Shutdown — Cleaning up Modulation backend"));
	LayerChannelOverrides.Empty();
	RetainedControlBuses.Empty();
	RetainedChannelConfigs.Empty();
	ChannelStates.Empty();
	bInitialized = false;
}

void UPGXAudioBackendModulation::RegisterOrUpdateChannelConfig(const UPGXAudioChannelConfig* ChannelConfig)
{
	if (!IsValid(ChannelConfig) || !ChannelConfig->ChannelTag.IsValid())
	{
		return;
	}

	UPGXAudioChannelConfig* MutableConfig = const_cast<UPGXAudioChannelConfig*>(ChannelConfig);
	RetainedChannelConfigs.Add(ChannelConfig->ChannelTag, MutableConfig);

	FChannelState& State = ChannelStates.FindOrAdd(ChannelConfig->ChannelTag);
	const bool bNewEntry = !State.Config.IsValid();
	if (bNewEntry)
	{
		State.Volume = FMath::IsFinite(ChannelConfig->DefaultVolume)
			? FMath::Clamp(ChannelConfig->DefaultVolume, 0.0f, 1.0f)
			: 1.0f;
	}
	State.Config = MutableConfig;

	if (!ChannelConfig->ControlBusRef.IsNull())
	{
		if (USoundControlBus* Bus = ChannelConfig->ControlBusRef.LoadSynchronous())
		{
			RetainedControlBuses.Add(ChannelConfig->ChannelTag, Bus);
			State.ControlBus = Bus;
			PGX_LOG_INFO(LogPGXAudio, TEXT("  Channel registered: %s (bus=%s, vol=%.2f)"),
				*ChannelConfig->ChannelTag.ToString(), *Bus->GetName(), State.Volume);
		}
		else
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("  Channel %s failed to load ControlBus reference"),
				*ChannelConfig->ChannelTag.ToString());
		}
	}
}

TArray<FGameplayTag> UPGXAudioBackendModulation::GetRegisteredChannelTags() const
{
	TArray<FGameplayTag> Tags;
	ChannelStates.GetKeys(Tags);
	return Tags;
}

void UPGXAudioBackendModulation::SetChannelVolume(const FGameplayTag& ChannelTag, float Volume)
{
	if (!ChannelTag.IsValid() || !FMath::IsFinite(Volume))
	{
		return;
	}

	FChannelState& State = ChannelStates.FindOrAdd(ChannelTag);
	State.Volume = FMath::Clamp(Volume, 0.0f, 1.0f);

	const float EffectiveVolume = State.bMuted ? 0.0f : ComputeEffectiveVolume(ChannelTag);
	ApplyVolumeToControlBus(ChannelTag, EffectiveVolume);
}

float UPGXAudioBackendModulation::GetChannelVolume(const FGameplayTag& ChannelTag) const
{
	const FChannelState* State = ChannelStates.Find(ChannelTag);
	return State ? State->Volume : 1.0f;
}

void UPGXAudioBackendModulation::SetChannelMuted(const FGameplayTag& ChannelTag, bool bMuted)
{
	if (!ChannelTag.IsValid())
	{
		return;
	}

	FChannelState& State = ChannelStates.FindOrAdd(ChannelTag);
	State.bMuted = bMuted;

	const float EffectiveVolume = bMuted ? 0.0f : ComputeEffectiveVolume(ChannelTag);
	ApplyVolumeToControlBus(ChannelTag, EffectiveVolume);
}

bool UPGXAudioBackendModulation::IsChannelMuted(const FGameplayTag& ChannelTag) const
{
	const FChannelState* State = ChannelStates.Find(ChannelTag);
	return State ? State->bMuted : false;
}

void UPGXAudioBackendModulation::ApplyMixLayer(EPGXMixLayer Layer, const TMap<FGameplayTag, float>& ChannelValues)
{
	PGX_LOG_VERBOSE(LogPGXAudio, TEXT("BackendModulation::ApplyMixLayer — Layer %d with %d channel values"),
		static_cast<int32>(Layer), ChannelValues.Num());

	TMap<FGameplayTag, float> ValidValues;
	for (const auto& Pair : ChannelValues)
	{
		if (Pair.Key.IsValid() && FMath::IsFinite(Pair.Value))
		{
			ValidValues.Add(Pair.Key, FMath::Clamp(Pair.Value, 0.0f, 1.0f));
		}
	}
	LayerChannelOverrides.Add(Layer, ValidValues);

	for (const auto& Pair : ValidValues)
	{
		ApplyEffectiveChannelVolume(Pair.Key, ComputeEffectiveVolume(Pair.Key));
	}
}

void UPGXAudioBackendModulation::RemoveMixLayer(EPGXMixLayer Layer)
{
	PGX_LOG_VERBOSE(LogPGXAudio, TEXT("BackendModulation::RemoveMixLayer — Layer %d"), static_cast<int32>(Layer));

	TMap<FGameplayTag, float> RemovedValues;
	if (!LayerChannelOverrides.RemoveAndCopyValue(Layer, RemovedValues))
	{
		return;
	}

	for (const auto& Pair : RemovedValues)
	{
		ApplyEffectiveChannelVolume(Pair.Key, ComputeEffectiveVolume(Pair.Key));
	}
}

void UPGXAudioBackendModulation::ApplyEffectiveChannelVolume(const FGameplayTag& ChannelTag, float EffectiveVolume)
{
	if (!ChannelTag.IsValid() || !FMath::IsFinite(EffectiveVolume))
	{
		return;
	}

	const FChannelState* State = ChannelStates.Find(ChannelTag);
	const bool bMuted = State ? State->bMuted : false;
	const float FinalVolume = bMuted ? 0.0f : FMath::Clamp(EffectiveVolume, 0.0f, 1.0f);
	ApplyVolumeToControlBus(ChannelTag, FinalVolume);
}

FString UPGXAudioBackendModulation::GetStatusText() const
{
	int32 BusCount = 0;
	for (const auto& Pair : RetainedControlBuses)
	{
		if (IsValid(Pair.Value))
		{
			++BusCount;
		}
	}
	return FString::Printf(TEXT("Modulation (ControlBus) — %d channels, %d buses"), ChannelStates.Num(), BusCount);
}

UWorld* UPGXAudioBackendModulation::ResolveWorldContext() const
{
	if (const UPGXAudioSubsystem* OwnerSub = Cast<UPGXAudioSubsystem>(GetOuter()))
	{
		if (const UGameInstance* GI = OwnerSub->GetGameInstance())
		{
			if (UWorld* World = GI->GetWorld())
			{
				return World;
			}
		}
	}
	return nullptr;
}

float UPGXAudioBackendModulation::ComputeEffectiveVolume(const FGameplayTag& ChannelTag) const
{
	const FChannelState* State = ChannelStates.Find(ChannelTag);
	float Effective = State ? State->Volume : 1.0f;

	for (int32 LayerIdx = static_cast<int32>(EPGXMixLayer::User); LayerIdx >= 0; --LayerIdx)
	{
		const EPGXMixLayer Layer = static_cast<EPGXMixLayer>(LayerIdx);
		if (const TMap<FGameplayTag, float>* LayerMap = LayerChannelOverrides.Find(Layer))
		{
			if (const float* FoundVal = LayerMap->Find(ChannelTag))
			{
				Effective = *FoundVal;
				break;
			}
		}
	}

	return Effective;
}

void UPGXAudioBackendModulation::ApplyVolumeToControlBus(const FGameplayTag& ChannelTag, float EffectiveVolume)
{
	if (!FMath::IsFinite(EffectiveVolume))
	{
		return;
	}

	USoundControlBus* Bus = nullptr;
	if (const TObjectPtr<USoundControlBus>* CachedBus = RetainedControlBuses.Find(ChannelTag))
	{
		Bus = CachedBus->Get();
	}
	else if (const FChannelState* State = ChannelStates.Find(ChannelTag))
	{
		Bus = State->ControlBus.Get();
	}

	if (!IsValid(Bus))
	{
		return;
	}

	// EN: Pass real UWorld context (never the Bus UObject itself) when an audio device is active
	// ES: Pasar UWorld real como WorldContextObject (nunca el Bus) cuando hay AudioDevice activo
	UWorld* World = ResolveWorldContext();
	if (IsValid(World) && FApp::CanEverRenderAudio() && World->GetAudioDeviceRaw())
	{
		UAudioModulationStatics::SetGlobalBusMixValue(
			World,
			Bus,
			FMath::Clamp(EffectiveVolume, 0.0f, 1.0f),
			0.0f);
	}

	PGX_LOG_VERBOSE(LogPGXAudio, TEXT("  ControlBus '%s' value -> %.2f"),
		*Bus->GetName(), EffectiveVolume);
}

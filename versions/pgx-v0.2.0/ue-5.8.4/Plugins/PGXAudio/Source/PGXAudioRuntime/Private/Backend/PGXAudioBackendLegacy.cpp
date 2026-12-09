// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Backend/PGXAudioBackendLegacy.h"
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
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

bool UPGXAudioBackendLegacy::InitializeBackend(const UPGXAudioConfig* /*Config*/)
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("BackendLegacy::Initialize — Setting up SoundMix/SoundClass backend"));

	ChannelStates.Empty();
	RetainedChannelConfigs.Empty();
	RetainedSoundClasses.Empty();
	LayerChannelOverrides.Empty();

	ActiveSoundMix = NewObject<USoundMix>(this, NAME_None, RF_Transient);
	if (UWorld* World = ResolveWorldContext())
	{
		if (IsValid(ActiveSoundMix) && FApp::CanEverRenderAudio() && World->GetAudioDeviceRaw())
		{
			UGameplayStatics::PushSoundMixModifier(World, ActiveSoundMix);
		}
	}

	// EN: Resolve ChannelTable from Settings first, then fallback to AssetRegistry (with subclasses)
	// ES: Resolver ChannelTable desde Settings primero, luego fallback a AssetRegistry (con subclases)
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

	// Include any test/injected channel configs already cached on the owner subsystem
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

	PGX_LOG_INFO(LogPGXAudio, TEXT("BackendLegacy::Initialize — %d channels registered"), ChannelStates.Num());

	bInitialized = true;
	return true;
}

void UPGXAudioBackendLegacy::ShutdownBackend()
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("BackendLegacy::Shutdown — Cleaning up Legacy backend"));

	if (UWorld* World = ResolveWorldContext())
	{
		if (IsValid(ActiveSoundMix) && FApp::CanEverRenderAudio() && World->GetAudioDeviceRaw())
		{
			UGameplayStatics::PopSoundMixModifier(World, ActiveSoundMix);
		}
	}

	ActiveSoundMix = nullptr;
	LayerChannelOverrides.Empty();
	RetainedSoundClasses.Empty();
	RetainedChannelConfigs.Empty();
	ChannelStates.Empty();
	bInitialized = false;
}

void UPGXAudioBackendLegacy::RegisterOrUpdateChannelConfig(const UPGXAudioChannelConfig* ChannelConfig)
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

	if (!ChannelConfig->SoundClassRef.IsNull())
	{
		if (USoundClass* SoundClass = ChannelConfig->SoundClassRef.LoadSynchronous())
		{
			RetainedSoundClasses.Add(ChannelConfig->ChannelTag, SoundClass);
		}
	}
}

TArray<FGameplayTag> UPGXAudioBackendLegacy::GetRegisteredChannelTags() const
{
	TArray<FGameplayTag> Tags;
	ChannelStates.GetKeys(Tags);
	return Tags;
}

void UPGXAudioBackendLegacy::SetChannelVolume(const FGameplayTag& ChannelTag, float Volume)
{
	if (!ChannelTag.IsValid() || !FMath::IsFinite(Volume))
	{
		return;
	}

	FChannelState& State = ChannelStates.FindOrAdd(ChannelTag);
	State.Volume = FMath::Clamp(Volume, 0.0f, 1.0f);

	const float EffectiveVolume = State.bMuted ? 0.0f : ComputeEffectiveVolume(ChannelTag);
	ApplyVolumeToSoundClass(ChannelTag, EffectiveVolume);
}

float UPGXAudioBackendLegacy::GetChannelVolume(const FGameplayTag& ChannelTag) const
{
	const FChannelState* State = ChannelStates.Find(ChannelTag);
	return State ? State->Volume : 1.0f;
}

void UPGXAudioBackendLegacy::SetChannelMuted(const FGameplayTag& ChannelTag, bool bMuted)
{
	if (!ChannelTag.IsValid())
	{
		return;
	}

	FChannelState& State = ChannelStates.FindOrAdd(ChannelTag);
	State.bMuted = bMuted;

	const float EffectiveVolume = bMuted ? 0.0f : ComputeEffectiveVolume(ChannelTag);
	ApplyVolumeToSoundClass(ChannelTag, EffectiveVolume);
}

bool UPGXAudioBackendLegacy::IsChannelMuted(const FGameplayTag& ChannelTag) const
{
	const FChannelState* State = ChannelStates.Find(ChannelTag);
	return State ? State->bMuted : false;
}

void UPGXAudioBackendLegacy::ApplyMixLayer(EPGXMixLayer Layer, const TMap<FGameplayTag, float>& ChannelValues)
{
	PGX_LOG_VERBOSE(LogPGXAudio, TEXT("BackendLegacy::ApplyMixLayer — Layer %d with %d channel values"),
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

void UPGXAudioBackendLegacy::RemoveMixLayer(EPGXMixLayer Layer)
{
	PGX_LOG_VERBOSE(LogPGXAudio, TEXT("BackendLegacy::RemoveMixLayer — Layer %d"), static_cast<int32>(Layer));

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

void UPGXAudioBackendLegacy::ApplyEffectiveChannelVolume(const FGameplayTag& ChannelTag, float EffectiveVolume)
{
	if (!ChannelTag.IsValid() || !FMath::IsFinite(EffectiveVolume))
	{
		return;
	}

	const FChannelState* State = ChannelStates.Find(ChannelTag);
	const bool bMuted = State ? State->bMuted : false;
	const float FinalVolume = bMuted ? 0.0f : FMath::Clamp(EffectiveVolume, 0.0f, 1.0f);
	ApplyVolumeToSoundClass(ChannelTag, FinalVolume);
}

FString UPGXAudioBackendLegacy::GetStatusText() const
{
	return FString::Printf(TEXT("Legacy (SoundMix/SoundClass) — %d channels"), ChannelStates.Num());
}

UWorld* UPGXAudioBackendLegacy::ResolveWorldContext() const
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

float UPGXAudioBackendLegacy::ComputeEffectiveVolume(const FGameplayTag& ChannelTag) const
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

void UPGXAudioBackendLegacy::ApplyVolumeToSoundClass(const FGameplayTag& ChannelTag, float EffectiveVolume)
{
	if (!FMath::IsFinite(EffectiveVolume))
	{
		return;
	}

	USoundClass* SoundClass = nullptr;
	if (const TObjectPtr<USoundClass>* CachedClass = RetainedSoundClasses.Find(ChannelTag))
	{
		SoundClass = CachedClass->Get();
	}
	else if (const FChannelState* State = ChannelStates.Find(ChannelTag))
	{
		if (const UPGXAudioChannelConfig* ChannelConfig = State->Config.Get())
		{
			if (!ChannelConfig->SoundClassRef.IsNull())
			{
				SoundClass = ChannelConfig->SoundClassRef.LoadSynchronous();
				if (IsValid(SoundClass))
				{
					RetainedSoundClasses.Add(ChannelTag, SoundClass);
				}
			}
		}
	}

	if (!IsValid(SoundClass))
	{
		PGX_LOG_VERBOSE(LogPGXAudio, TEXT("  ApplyVolumeToSoundClass — No SoundClass for channel %s"),
			*ChannelTag.ToString());
		return;
	}

	UWorld* World = ResolveWorldContext();
	if (IsValid(World) && IsValid(ActiveSoundMix) && FApp::CanEverRenderAudio() && World->GetAudioDeviceRaw())
	{
		UGameplayStatics::SetSoundMixClassOverride(
			World,
			ActiveSoundMix,
			SoundClass,
			FMath::Clamp(EffectiveVolume, 0.0f, 1.0f),
			1.0f,
			0.0f,
			true);
	}

	PGX_LOG_VERBOSE(LogPGXAudio, TEXT("  SoundClass '%s' mix override -> %.2f"),
		*SoundClass->GetName(), EffectiveVolume);
}

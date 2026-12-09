// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Mix/PGXAudioMixSubsystem.h"
#include "PGXAudioLog.h"
#include "Logging/PGXLogMacros.h"
#include "PGXAudioSubsystem.h"
#include "PGXAudioConfig.h"
#include "PGXAudioSettings.h"
#include "Backend/PGXAudioBackend.h"
#include "Data/PGXAudioDuckingConfig.h"
#include "Data/PGXLevelAudioConfig.h"
#include "Tags/PGXAudioTags.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Sound/SoundEffectSubmix.h"

namespace PGXAudioMixInternal
{
	static bool GInitialHRTFCVarCaptured = false;
	static int32 GInitialHRTFDisableValue = 1;
	static TArray<TWeakObjectPtr<UPGXAudioMixSubsystem>> GActiveMixSubsystems;

	void SyncGlobalHRTFCVar(bool bDesiredEnabled)
	{
		if (IConsoleVariable* HRTFCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("au.DisableBinauralSpatialization")))
		{
			if (!GInitialHRTFCVarCaptured)
			{
				GInitialHRTFDisableValue = HRTFCVar->GetInt();
				GInitialHRTFCVarCaptured = true;
			}
			const int32 DesiredDisableVal = bDesiredEnabled ? 0 : 1;
			if (HRTFCVar->GetInt() != DesiredDisableVal)
			{
				HRTFCVar->Set(DesiredDisableVal);
			}
		}
	}

	void RestoreGlobalHRTFCVarIfLast(UPGXAudioMixSubsystem* DyingSubsystem)
	{
		GActiveMixSubsystems.RemoveAll([DyingSubsystem](const TWeakObjectPtr<UPGXAudioMixSubsystem>& Ptr)
		{
			return !Ptr.IsValid() || Ptr.Get() == DyingSubsystem;
		});

		if (GActiveMixSubsystems.IsEmpty() && GInitialHRTFCVarCaptured)
		{
			if (IConsoleVariable* HRTFCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("au.DisableBinauralSpatialization")))
			{
				HRTFCVar->Set(GInitialHRTFDisableValue);
			}
			GInitialHRTFCVarCaptured = false;
		}
	}
}

bool UPGXAudioMixSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	if (IsRunningDedicatedServer())
	{
		return false;
	}
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		if (World->GetNetMode() == NM_DedicatedServer)
		{
			return false;
		}
	}
	return true;
}

void UPGXAudioMixSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXAudioMixSubsystem::Initialize — Setting up per-level mix management"));

	MixLayers.SetNum(PGX_MIX_LAYER_COUNT);
	for (int32 i = 0; i < PGX_MIX_LAYER_COUNT; ++i)
	{
		MixLayers[i].Layer = static_cast<EPGXMixLayer>(i);
		MixLayers[i].bActive = (i == 0);
	}

	PGXAudioMixInternal::GActiveMixSubsystems.AddUnique(TWeakObjectPtr<UPGXAudioMixSubsystem>(this));

	const UPGXAudioSettings* Settings = GetDefault<UPGXAudioSettings>();
	UPGXAudioSubsystem* AudioSub = GetAudioSubsystem();
	const UPGXAudioConfig* Config = AudioSub ? AudioSub->GetAudioConfig() : nullptr;

	bHDRAudioEnabled = Config ? Config->bDefaultHDRAudioEnabled : (Settings && Settings->bDefaultHDRAudioEnabled);
	const bool bDefaultHRTF = Config ? Config->bDefaultHRTFEnabled : (Settings && Settings->bDefaultHRTFEnabled);

	// Force-apply initial HRTF state even when bHRTFEnabled matches default
	ApplyHRTFStateInternal(bDefaultHRTF, /*bForceApply=*/true);

	if (bHDRAudioEnabled)
	{
		ApplyHDREffectChainState(true);
	}

	LoadDuckingConfig();
	RefreshAvailableAudioDevices();

	if (IsValid(AudioSub))
	{
		AudioSub->OnMixSubsystemReady.Broadcast();
		AudioSub->OnMixSubsystemReadyNative.Broadcast();
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXAudioMixSubsystem::Initialize — Mix subsystem ready (HDR=%s, HRTF=%s)"),
		bHDRAudioEnabled ? TEXT("ON") : TEXT("OFF"),
		bHRTFEnabled ? TEXT("ON") : TEXT("OFF"));
}

void UPGXAudioMixSubsystem::Deinitialize()
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXAudioMixSubsystem::Deinitialize — Cleaning up mix subsystem"));

	for (int32 i = 1; i < MixLayers.Num(); ++i)
	{
		if (MixLayers[i].bActive)
		{
			DeactivateMixLayer(static_cast<EPGXMixLayer>(i));
		}
	}

	if (bHDRAudioEnabled)
	{
		ApplyHDREffectChainState(false);
	}

	PGXAudioMixInternal::RestoreGlobalHRTFCVarIfLast(this);

	MixLayers.Empty();
	ActiveDuckTargetToTriggerMap.Empty();
	ActiveLevelConfig = nullptr;
	ActiveDuckingConfig = nullptr;
	CachedAudioDevices.Empty();
	PendingDeviceName.Empty();

	Super::Deinitialize();
}

void UPGXAudioMixSubsystem::ActivateMixLayer(EPGXMixLayer Layer, const TMap<FGameplayTag, float>& ChannelValues, const FString& SourceName)
{
	const int32 LayerIdx = static_cast<int32>(Layer);
	if (!MixLayers.IsValidIndex(LayerIdx))
	{
		return;
	}

	FPGXMixLayerState& State = MixLayers[LayerIdx];
	State.bActive = true;
	State.ChannelValues.Empty();
	for (const auto& Pair : ChannelValues)
	{
		if (Pair.Key.IsValid() && FMath::IsFinite(Pair.Value))
		{
			State.ChannelValues.Add(Pair.Key, FMath::Clamp(Pair.Value, 0.0f, 1.0f));
		}
	}
	State.SourceConfigName = SourceName;

	PGX_LOG_INFO(LogPGXAudio, TEXT("ActivateMixLayer — Layer %d (%s) with %d channel values"),
		LayerIdx, *SourceName, State.ChannelValues.Num());

	if (UPGXAudioBackend* Backend = GetActiveBackend())
	{
		Backend->ApplyMixLayer(Layer, State.ChannelValues);
	}
	RecalculateEffectiveVolumes();

	if (UPGXAudioSubsystem* AudioSub = GetAudioSubsystem())
	{
		AudioSub->OnMixLayerChanged.Broadcast(Layer, true);
		AudioSub->OnMixLayerChangedNative.Broadcast(Layer, true);
	}
}

void UPGXAudioMixSubsystem::DeactivateMixLayer(EPGXMixLayer Layer)
{
	const int32 LayerIdx = static_cast<int32>(Layer);
	if (!MixLayers.IsValidIndex(LayerIdx))
	{
		return;
	}

	if (Layer == EPGXMixLayer::DefaultBase)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("DeactivateMixLayer — Cannot deactivate DefaultBase layer"));
		return;
	}

	FPGXMixLayerState& State = MixLayers[LayerIdx];
	if (!State.bActive)
	{
		return;
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("DeactivateMixLayer — Layer %d"), LayerIdx);

	State.bActive = false;
	State.ChannelValues.Empty();
	State.SourceConfigName.Empty();

	if (UPGXAudioBackend* Backend = GetActiveBackend())
	{
		Backend->RemoveMixLayer(Layer);
	}
	RecalculateEffectiveVolumes();

	if (UPGXAudioSubsystem* AudioSub = GetAudioSubsystem())
	{
		AudioSub->OnMixLayerChanged.Broadcast(Layer, false);
		AudioSub->OnMixLayerChangedNative.Broadcast(Layer, false);
	}
}

void UPGXAudioMixSubsystem::ReapplyActiveMixLayers()
{
	UPGXAudioBackend* Backend = GetActiveBackend();
	if (!IsValid(Backend))
	{
		return;
	}

	for (int32 i = 1; i < MixLayers.Num(); ++i)
	{
		if (MixLayers[i].bActive)
		{
			Backend->ApplyMixLayer(MixLayers[i].Layer, MixLayers[i].ChannelValues);
		}
	}
	RecalculateEffectiveVolumes();
}

FPGXMixLayerState UPGXAudioMixSubsystem::GetMixLayerState(EPGXMixLayer Layer) const
{
	const int32 LayerIdx = static_cast<int32>(Layer);
	if (MixLayers.IsValidIndex(LayerIdx))
	{
		return MixLayers[LayerIdx];
	}
	return FPGXMixLayerState();
}

TArray<FPGXMixLayerState> UPGXAudioMixSubsystem::GetAllMixLayerStates() const
{
	return MixLayers;
}

void UPGXAudioMixSubsystem::SetLevelAudioConfig(UPGXLevelAudioConfig* InConfig)
{
	if (ActiveLevelConfig)
	{
		DeactivateMixLayer(EPGXMixLayer::Level);
	}

	ActiveLevelConfig = InConfig;

	const UPGXAudioSettings* Settings = GetDefault<UPGXAudioSettings>();
	UPGXAudioSubsystem* AudioSub = GetAudioSubsystem();
	const UPGXAudioConfig* GlobalConfig = AudioSub ? AudioSub->GetAudioConfig() : nullptr;

	if (!IsValid(InConfig))
	{
		ActiveDuckingConfig = nullptr;
		LoadDuckingConfig();
		SetHDRAudioEnabled(GlobalConfig ? GlobalConfig->bDefaultHDRAudioEnabled : (Settings && Settings->bDefaultHDRAudioEnabled));
		SetHRTFEnabled(GlobalConfig ? GlobalConfig->bDefaultHRTFEnabled : (Settings && Settings->bDefaultHRTFEnabled));
		PGX_LOG_INFO(LogPGXAudio, TEXT("SetLevelAudioConfig — Cleared level config and restored global defaults"));
		return;
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("SetLevelAudioConfig — Applied: %s"), *InConfig->GetName());

	if (InConfig->ChannelVolumeOverrides.Num() > 0)
	{
		ActivateMixLayer(EPGXMixLayer::Level, InConfig->ChannelVolumeOverrides, InConfig->GetName());
	}

	if (!InConfig->LevelDuckingConfig.IsNull())
	{
		if (UPGXAudioDuckingConfig* LevelDucking = InConfig->LevelDuckingConfig.LoadSynchronous())
		{
			ActiveDuckingConfig = LevelDucking;
			PGX_LOG_INFO(LogPGXAudio, TEXT("  Level ducking config: %s (%d rules)"),
				*LevelDucking->GetName(), LevelDucking->Rules.Num());
		}
	}

	if (InConfig->HDRAudioOverride >= 0)
	{
		SetHDRAudioEnabled(InConfig->HDRAudioOverride != 0);
	}
	if (InConfig->HRTFOverride >= 0)
	{
		SetHRTFEnabled(InConfig->HRTFOverride != 0);
	}
}

TArray<FPGXDuckingRule> UPGXAudioMixSubsystem::GetActiveDuckingRules() const
{
	if (IsValid(ActiveDuckingConfig))
	{
		return ActiveDuckingConfig->Rules;
	}
	return TArray<FPGXDuckingRule>();
}

void UPGXAudioMixSubsystem::SetDuckingEnabled(bool bEnabled)
{
	bDuckingEnabled = bEnabled;
	PGX_LOG_INFO(LogPGXAudio, TEXT("SetDuckingEnabled — %s"), bEnabled ? TEXT("ON") : TEXT("OFF"));

	if (!bDuckingEnabled)
	{
		UPGXAudioSubsystem* AudioSub = GetAudioSubsystem();
		for (const auto& Pair : ActiveDuckTargetToTriggerMap)
		{
			if (IsValid(AudioSub))
			{
				AudioSub->OnDuckingChanged.Broadcast(Pair.Value, Pair.Key, 1.0f);
				AudioSub->OnDuckingChangedNative.Broadcast(Pair.Value, Pair.Key, 1.0f);
			}
		}
		ActiveDuckTargetToTriggerMap.Empty();
		DeactivateMixLayer(EPGXMixLayer::Ducking);
	}
}

void UPGXAudioMixSubsystem::EvaluateDuckingForActiveChannels(const TSet<FGameplayTag>& ActiveTriggerChannels)
{
	if (!bDuckingEnabled || !IsValid(ActiveDuckingConfig) || ActiveDuckingConfig->Rules.IsEmpty())
	{
		return;
	}

	TMap<FGameplayTag, float> WinningVolumes;
	TMap<FGameplayTag, int32> WinningPriorities;
	TMap<FGameplayTag, FGameplayTag> NewDuckMap;

	for (const FPGXDuckingRule& Rule : ActiveDuckingConfig->Rules)
	{
		if (!Rule.TriggerChannelTag.IsValid() || !Rule.TargetChannelTag.IsValid() || !FMath::IsFinite(Rule.DuckVolume))
		{
			continue;
		}
		if (!ActiveTriggerChannels.Contains(Rule.TriggerChannelTag))
		{
			continue;
		}

		const int32* ExistingPri = WinningPriorities.Find(Rule.TargetChannelTag);
		if (!ExistingPri || Rule.Priority >= *ExistingPri)
		{
			WinningPriorities.Add(Rule.TargetChannelTag, Rule.Priority);
			WinningVolumes.Add(Rule.TargetChannelTag, FMath::Clamp(Rule.DuckVolume, 0.0f, 1.0f));
			NewDuckMap.Add(Rule.TargetChannelTag, Rule.TriggerChannelTag);
		}
	}

	UPGXAudioSubsystem* AudioSub = GetAudioSubsystem();

	// Notify deactivated targets
	for (const auto& OldPair : ActiveDuckTargetToTriggerMap)
	{
		if (!NewDuckMap.Contains(OldPair.Key))
		{
			if (IsValid(AudioSub))
			{
				AudioSub->OnDuckingChanged.Broadcast(OldPair.Value, OldPair.Key, 1.0f);
				AudioSub->OnDuckingChangedNative.Broadcast(OldPair.Value, OldPair.Key, 1.0f);
			}
		}
	}

	// Notify newly activated or updated targets
	for (const auto& NewPair : NewDuckMap)
	{
		if (!ActiveDuckTargetToTriggerMap.Contains(NewPair.Key))
		{
			const float DuckVol = WinningVolumes.FindRef(NewPair.Key);
			if (IsValid(AudioSub))
			{
				AudioSub->OnDuckingChanged.Broadcast(NewPair.Value, NewPair.Key, DuckVol);
				AudioSub->OnDuckingChangedNative.Broadcast(NewPair.Value, NewPair.Key, DuckVol);
			}
		}
	}

	ActiveDuckTargetToTriggerMap = MoveTemp(NewDuckMap);

	if (WinningVolumes.IsEmpty())
	{
		DeactivateMixLayer(EPGXMixLayer::Ducking);
	}
	else
	{
		ActivateMixLayer(EPGXMixLayer::Ducking, WinningVolumes, ActiveDuckingConfig->GetName());
	}
}

void UPGXAudioMixSubsystem::ApplyHDREffectChainState(bool bEnableHDR)
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !FApp::CanEverRenderAudio() || !World->GetAudioDeviceRaw())
	{
		return;
	}

	UAudioMixerBlueprintLibrary::ClearMasterSubmixEffects(World);

	if (const UPGXAudioSubsystem* AudioSub = GetAudioSubsystem())
	{
		if (const UPGXAudioConfig* Config = AudioSub->GetAudioConfig())
		{
			const TSoftObjectPtr<UObject>& ChainRef = bEnableHDR ? Config->HDREffectChain : Config->LDREffectChain;
			if (!ChainRef.IsNull())
			{
				if (USoundEffectSubmixPreset* Preset = Cast<USoundEffectSubmixPreset>(ChainRef.LoadSynchronous()))
				{
					UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(World, Preset);
				}
			}
		}
	}
}

void UPGXAudioMixSubsystem::SetHDRAudioEnabled(bool bEnabled)
{
	if (bHDRAudioEnabled == bEnabled)
	{
		return;
	}

	bHDRAudioEnabled = bEnabled;
	PGX_LOG_INFO(LogPGXAudio, TEXT("SetHDRAudioEnabled — %s"), bEnabled ? TEXT("HDR") : TEXT("LDR"));
	ApplyHDREffectChainState(bHDRAudioEnabled);
}

void UPGXAudioMixSubsystem::ApplyHRTFStateInternal(bool bEnabled, bool bForceApply)
{
	if (!bForceApply && bHRTFEnabled == bEnabled)
	{
		// Even if local bool matches, keep global CVar synchronized in Multi-PIE contexts
		PGXAudioMixInternal::SyncGlobalHRTFCVar(bEnabled);
		return;
	}

	bHRTFEnabled = bEnabled;
	PGXAudioMixInternal::SyncGlobalHRTFCVar(bEnabled);

	PGX_LOG_INFO(LogPGXAudio, TEXT("SetHRTFEnabled — %s (CVar au.DisableBinauralSpatialization = %d)"),
		bEnabled ? TEXT("ON") : TEXT("OFF"), bEnabled ? 0 : 1);
}

void UPGXAudioMixSubsystem::SetHRTFEnabled(bool bEnabled)
{
	ApplyHRTFStateInternal(bEnabled, /*bForceApply=*/false);
}

void UPGXAudioMixSubsystem::RefreshAvailableAudioDevices()
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !FApp::CanEverRenderAudio() || !World->GetAudioDeviceRaw())
	{
		return;
	}

	FOnAudioOutputDevicesObtained Callback;
	Callback.BindDynamic(this, &UPGXAudioMixSubsystem::OnAvailableDevicesObtained);
	UAudioMixerBlueprintLibrary::GetAvailableAudioOutputDevices(World, Callback);
}

void UPGXAudioMixSubsystem::OnAvailableDevicesObtained(const TArray<FAudioOutputDeviceInfo>& AvailableDevices)
{
	CachedAudioDevices.Reset(AvailableDevices.Num());
	for (const FAudioOutputDeviceInfo& Info : AvailableDevices)
	{
		if (!Info.Name.IsEmpty())
		{
			CachedAudioDevices.Add(Info.Name);
		}
		if (Info.bIsCurrentDevice && CurrentAudioDevice.IsEmpty() && !Info.Name.IsEmpty())
		{
			CurrentAudioDevice = Info.Name;
		}
	}
}

TArray<FString> UPGXAudioMixSubsystem::GetAvailableAudioDevices() const
{
	return CachedAudioDevices;
}

FString UPGXAudioMixSubsystem::GetCurrentAudioDevice() const
{
	return CurrentAudioDevice.IsEmpty() ? TEXT("Default") : CurrentAudioDevice;
}

bool UPGXAudioMixSubsystem::SetAudioDevice(const FString& DeviceName)
{
	if (DeviceName.IsEmpty())
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World) || !FApp::CanEverRenderAudio() || !World->GetAudioDeviceRaw())
	{
		return false;
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("SetAudioDevice — Requesting switch to: %s"), *DeviceName);

	PendingDeviceName = DeviceName;
	FOnCompletedDeviceSwap CompletionDelegate;
	CompletionDelegate.BindDynamic(this, &UPGXAudioMixSubsystem::OnDeviceSwapCompleted);
	UAudioMixerBlueprintLibrary::SwapAudioOutputDevice(World, DeviceName, CompletionDelegate);

	return true;
}

void UPGXAudioMixSubsystem::OnDeviceSwapCompleted(const FSwapAudioOutputResult& SwapResult)
{
	const FString& CompletedTarget = !SwapResult.RequestedDeviceId.IsEmpty() ? SwapResult.RequestedDeviceId : PendingDeviceName;

	// Discard stale out-of-order async completion callbacks when a newer request superseded PendingDeviceName
	if (!PendingDeviceName.IsEmpty() && !SwapResult.RequestedDeviceId.IsEmpty() && SwapResult.RequestedDeviceId != PendingDeviceName)
	{
		PGX_LOG_VERBOSE(LogPGXAudio, TEXT("SetAudioDevice — Ignoring stale swap completion for '%s' (pending='%s')"),
			*SwapResult.RequestedDeviceId, *PendingDeviceName);
		return;
	}

	if (SwapResult.Result == ESwapAudioOutputDeviceResultState::Success && !CompletedTarget.IsEmpty())
	{
		CurrentAudioDevice = CompletedTarget;
		PGX_LOG_INFO(LogPGXAudio, TEXT("SetAudioDevice — Switch confirmed: %s"), *CurrentAudioDevice);
	}
	else
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SetAudioDevice — Switch FAILED for: %s (keeping: %s)"),
			*CompletedTarget, *CurrentAudioDevice);
	}
	PendingDeviceName.Empty();
}

void UPGXAudioMixSubsystem::LoadDuckingConfig()
{
	UPGXAudioSubsystem* AudioSub = GetAudioSubsystem();
	if (!IsValid(AudioSub))
	{
		return;
	}

	const UPGXAudioConfig* Config = AudioSub->GetAudioConfig();
	if (!Config || Config->GlobalDuckingConfig.IsNull())
	{
		return;
	}

	ActiveDuckingConfig = Config->GlobalDuckingConfig.LoadSynchronous();
	if (IsValid(ActiveDuckingConfig))
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("LoadDuckingConfig — Global ducking loaded: %s (%d rules)"),
			*ActiveDuckingConfig->GetName(), ActiveDuckingConfig->Rules.Num());
	}
}

void UPGXAudioMixSubsystem::RecalculateEffectiveVolumes()
{
	UPGXAudioBackend* Backend = GetActiveBackend();
	if (!IsValid(Backend))
	{
		return;
	}

	TMap<FGameplayTag, float> EffectiveValues;
	for (int32 i = 0; i < MixLayers.Num(); ++i)
	{
		if (!MixLayers[i].bActive)
		{
			continue;
		}

		for (const auto& Pair : MixLayers[i].ChannelValues)
		{
			if (Pair.Key.IsValid() && FMath::IsFinite(Pair.Value))
			{
				EffectiveValues.Add(Pair.Key, FMath::Clamp(Pair.Value, 0.0f, 1.0f));
			}
		}
	}

	// Apply winning layer overrides WITHOUT overwriting base channel volumes or unmuting muted channels
	for (const auto& Pair : EffectiveValues)
	{
		Backend->ApplyEffectiveChannelVolume(Pair.Key, Pair.Value);
	}
}

UPGXAudioSubsystem* UPGXAudioMixSubsystem::GetAudioSubsystem() const
{
	const UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return nullptr;
	}

	const UGameInstance* GI = World->GetGameInstance();
	return IsValid(GI) ? GI->GetSubsystem<UPGXAudioSubsystem>() : nullptr;
}

UPGXAudioBackend* UPGXAudioMixSubsystem::GetActiveBackend() const
{
	UPGXAudioSubsystem* AudioSub = GetAudioSubsystem();
	return IsValid(AudioSub) ? AudioSub->GetActiveBackend() : nullptr;
}

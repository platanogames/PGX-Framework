// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAudioSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXPlatformConfig.h"
#include "PGXAudioLog.h"
#include "PGXAudioConfig.h"
#include "PGXAudioSettings.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Utils/PGXConfigResolution.h"
#include "Base/PGXBaseMessaging.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/Tags/PGXBridgeTags.h"
#include "Backend/PGXAudioBackend.h"
#include "Backend/PGXAudioBackendLegacy.h"
#include "Backend/PGXAudioBackendModulation.h"
#include "Data/PGXAudioChannelConfig.h"
#include "Data/PGXSoundDefinition.h"
#include "Data/PGXAudioProfile.h"
#include "Data/PGXMusicPlaylist.h"
#include "Manager/PGXMusicManager.h"
#include "Manager/PGXSoundPool.h"
#include "Manager/PGXDialogueManager.h"
#include "Mix/PGXAudioMixSubsystem.h"
#include "Tags/PGXAudioTags.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "SoundControlBus.h"

namespace PGXAudioSubsystemInternal
{
	EPGXAudioBackendType ResolveConcreteBackendType(EPGXAudioBackendType RequestedType)
	{
		if (RequestedType == EPGXAudioBackendType::Auto)
		{
			return FModuleManager::Get().IsModuleLoaded(TEXT("AudioModulation"))
				? EPGXAudioBackendType::Modulation
				: EPGXAudioBackendType::Legacy;
		}
		return RequestedType;
	}
}

bool UPGXAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	if (IsRunningDedicatedServer())
	{
		return false;
	}
	if (const UGameInstance* GI = Cast<UGameInstance>(Outer))
	{
		if (GI->IsDedicatedServerInstance())
		{
			return false;
		}
	}
	return true;
}

void UPGXAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UPGXProfileSubsystem>();
	Collection.InitializeDependency<UPGXMessageSubsystem>();

	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXAudioSubsystem::Initialize — Starting audio system initialization"));
	AudioState = EPGXAudioState::Initializing;

	LoadConfig();

	const UPGXAudioSettings* Settings = GetDefault<UPGXAudioSettings>();
	if (Settings)
	{
		bDebugOverlay = Settings->bEnableDebugOverlay;
	}

	if (!AudioConfig)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("UPGXAudioSubsystem::Initialize — No UPGXAudioConfig found. Using Settings/defaults."));
	}

	EPGXAudioBackendType RequestedType = EPGXAudioBackendType::Auto;
	if (AudioConfig && AudioConfig->BackendType != EPGXAudioBackendType::Auto)
	{
		RequestedType = AudioConfig->BackendType;
	}
	else if (Settings && Settings->PreferredBackend != EPGXAudioBackendType::Auto)
	{
		RequestedType = Settings->PreferredBackend;
	}

	if (!CreateBackend(RequestedType))
	{
		PGX_LOG_ERROR(LogPGXAudio, TEXT("UPGXAudioSubsystem::Initialize — Failed to create audio backend!"));
		AudioState = EPGXAudioState::Error;
		return;
	}

	MusicManager = NewObject<UPGXMusicManager>(this);
	MusicManager->Initialize(this);

	SoundPool = NewObject<UPGXSoundPool>(this);
	const int32 PoolInitial = AudioConfig ? AudioConfig->SoundPoolInitialSize : 32;
	const int32 PoolMax = AudioConfig ? AudioConfig->SoundPoolMaxSize : 128;
	SoundPool->Initialize(PoolInitial, PoolMax);

	DialogueManager = NewObject<UPGXDialogueManager>(this);
	DialogueManager->Initialize(this);

	CacheAudioAssets();

	const int32 MaxHistory = AudioConfig ? AudioConfig->MaxEventHistorySize : MaxEventHistory;
	EventHistory.Reserve(MaxHistory);

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UPGXProfileSubsystem* ProfileSS = GI->GetSubsystem<UPGXProfileSubsystem>())
		{
			if (ProfileSS->IsProfileResolved())
			{
				ApplyProfileConstraints(ProfileSS->GetResolvedProfile());
			}
			ProfileSS->OnProfileChangedNative.AddUObject(this, &ThisClass::HandleProfileChanged);
		}
	}

	BindBridgeMessages();

	AudioState = EPGXAudioState::Ready;
	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXAudioSubsystem::Initialize — Audio system ready (Backend: %s)"),
		ActiveBackend ? *ActiveBackend->GetStatusText() : TEXT("None"));

	OnAudioSystemReady.Broadcast();
	OnAudioSystemReadyNative.Broadcast();
}

void UPGXAudioSubsystem::Deinitialize()
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXAudioSubsystem::Deinitialize — Shutting down audio system"));

	UnbindBridgeMessages();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UPGXProfileSubsystem* Profile = GI->GetSubsystem<UPGXProfileSubsystem>())
		{
			Profile->OnProfileChangedNative.RemoveAll(this);
		}
	}

	// Stop and release/destroy all tracked components safely
	for (UAudioComponent* Comp : TrackedAudioComponents)
	{
		if (IsValid(Comp))
		{
			Comp->OnAudioFinishedNative.RemoveAll(this);
			Comp->Stop();
			Comp->DestroyComponent();
		}
	}
	TrackedAudioComponents.Empty();

	if (DialogueManager)
	{
		DialogueManager->Deinitialize();
		DialogueManager = nullptr;
	}

	if (MusicManager)
	{
		MusicManager->Deinitialize();
		MusicManager = nullptr;
	}

	if (SoundPool)
	{
		SoundPool->Deinitialize();
		SoundPool = nullptr;
	}

	if (ActiveBackend)
	{
		ActiveBackend->ShutdownBackend();
		ActiveBackend = nullptr;
	}

	AudioConfig = nullptr;

	ActiveSoundsMap.Empty();
	HandleToComponentMap.Empty();
	SequentialVariantIndex.Empty();
	ChannelsMutedBeforeGlobalMute.Empty();
	EventHistory.Empty();
	CachedChannelConfigs.Empty();
	CachedProfiles.Empty();
	CachedSoundDefinitions.Empty();
	RetainedChannelConfigs.Empty();
	RetainedProfiles.Empty();
	RetainedSoundDefinitions.Empty();
	RetainedRoutingAssets.Empty();

	bGlobalMute = false;
	bDebugOverlay = false;
	bSystemAudioPaused = false;
	NextHandleId = 1;
	EnforcedAudioMemory_MB = 0;
	EnforcedMaxConcurrentSounds = 0;
	EnforcedSoundPoolMaxSize = 0;

	AudioState = EPGXAudioState::Uninitialized;

	Super::Deinitialize();
}

// ── Bridge Messages (L1 <-> L2) ──

void UPGXAudioSubsystem::BindBridgeMessages()
{
	UnbindBridgeMessages();

	TWeakObjectPtr<ThisClass> WeakThis(this);

	// 1. Audio play request bridge
	{
		FPGXMessageListenerHandle Handle = PGXBaseMessaging::Listen<FPGXBridgeAudioRequest>(
			this,
			TAG_PGX_Bridge_Audio_PlayRequest.GetTag(),
			[WeakThis](FGameplayTag /*Channel*/, const FPGXBridgeAudioRequest& Payload)
			{
				ThisClass* StrongThis = WeakThis.Get();
				if (!IsValid(StrongThis) || StrongThis->AudioState != EPGXAudioState::Ready)
				{
					return;
				}
				const UPGXSoundDefinition* Def = StrongThis->FindDefinitionByTag(Payload.SoundEventTag);
				if (!IsValid(Def))
				{
					return;
				}
				FPGXAudioPlayParams Params;
				Params.ChannelTag = Def->DefaultChannelTag;
				Params.ProfileTag = Def->DefaultProfileTag;
				if (Payload.Location.IsNearlyZero())
				{
					StrongThis->PlayResolved(Def, Params);
				}
				else if (!Payload.Location.ContainsNaN())
				{
					if (USoundBase* Sound = StrongThis->ResolveSound(Def, Params.ContextTags))
					{
						StrongThis->PlaySoundAtLocation(Sound, Payload.Location, FRotator::ZeroRotator, Params);
					}
				}
			});
		if (Handle.IsValid())
		{
			BridgeMessageHandles.Add(MoveTemp(Handle));
		}
	}

	// 2. Audio stop request bridge
	{
		FPGXMessageListenerHandle Handle = PGXBaseMessaging::Listen<FPGXBridgeAudioRequest>(
			this,
			TAG_PGX_Bridge_Audio_StopRequest.GetTag(),
			[WeakThis](FGameplayTag /*Channel*/, const FPGXBridgeAudioRequest& Payload)
			{
				ThisClass* StrongThis = WeakThis.Get();
				if (!IsValid(StrongThis) || StrongThis->AudioState != EPGXAudioState::Ready)
				{
					return;
				}
				if (!Payload.SoundEventTag.IsValid())
				{
					StrongThis->StopAllSounds(0.1f);
					return;
				}

				TArray<FPGXSoundHandle> MatchingHandles;
				for (const auto& Pair : StrongThis->ActiveSoundsMap)
				{
					if (Pair.Value.ChannelTag == Payload.SoundEventTag || Pair.Value.ProfileTag == Payload.SoundEventTag)
					{
						MatchingHandles.Add(Pair.Value.Handle);
					}
				}
				if (MatchingHandles.IsEmpty())
				{
					StrongThis->StopAllSounds(0.1f);
				}
				else
				{
					for (const FPGXSoundHandle& SoundHandle : MatchingHandles)
					{
						StrongThis->StopSound(SoundHandle, 0.1f);
					}
				}
			});
		if (Handle.IsValid())
		{
			BridgeMessageHandles.Add(MoveTemp(Handle));
		}
	}

	// 3. System Ceremony: PauseAudio
	const FGameplayTag PauseTag = FGameplayTag::RequestGameplayTag(FName("PGX.Event.System.PauseAudio"), false);
	if (PauseTag.IsValid())
	{
		FPGXMessageListenerHandle Handle = PGXBaseMessaging::Listen<FPGXMessage>(
			this,
			PauseTag,
			[WeakThis](FGameplayTag /*Channel*/, const FPGXMessage& /*Msg*/)
			{
				ThisClass* StrongThis = WeakThis.Get();
				if (!IsValid(StrongThis) || StrongThis->AudioState != EPGXAudioState::Ready)
				{
					return;
				}
				StrongThis->bSystemAudioPaused = true;
				StrongThis->PauseMusic();
				for (const auto& Pair : StrongThis->HandleToComponentMap)
				{
					if (UAudioComponent* Comp = Pair.Value.Get())
					{
						if (IsValid(Comp))
						{
							Comp->SetPaused(true);
						}
					}
				}
			});
		if (Handle.IsValid())
		{
			BridgeMessageHandles.Add(MoveTemp(Handle));
		}
	}

	// 4. System Ceremony: ResumeAudio
	const FGameplayTag ResumeTag = FGameplayTag::RequestGameplayTag(FName("PGX.Event.System.ResumeAudio"), false);
	if (ResumeTag.IsValid())
	{
		FPGXMessageListenerHandle Handle = PGXBaseMessaging::Listen<FPGXMessage>(
			this,
			ResumeTag,
			[WeakThis](FGameplayTag /*Channel*/, const FPGXMessage& /*Msg*/)
			{
				ThisClass* StrongThis = WeakThis.Get();
				if (!IsValid(StrongThis) || StrongThis->AudioState != EPGXAudioState::Ready)
				{
					return;
				}
				StrongThis->bSystemAudioPaused = false;
				StrongThis->ResumeMusic();
				for (const auto& Pair : StrongThis->HandleToComponentMap)
				{
					if (UAudioComponent* Comp = Pair.Value.Get())
					{
						if (IsValid(Comp))
						{
							Comp->SetPaused(false);
						}
					}
				}
			});
		if (Handle.IsValid())
		{
			BridgeMessageHandles.Add(MoveTemp(Handle));
		}
	}
}

void UPGXAudioSubsystem::UnbindBridgeMessages()
{
	PGXBaseMessaging::UnregisterAll(BridgeMessageHandles);
}

// ── Backend ──

EPGXAudioBackendType UPGXAudioSubsystem::GetActiveBackendType() const
{
	return ActiveBackend ? ActiveBackend->GetBackendType() : EPGXAudioBackendType::Auto;
}

bool UPGXAudioSubsystem::SwitchBackend(EPGXAudioBackendType NewType)
{
	const FPGXAudioBackendSwitchResult Result = SwitchBackendDetailed(NewType);
	return Result.bSuccess || Result.Status == EPGXAudioBackendSwitchStatus::AlreadyActive;
}

FPGXAudioBackendSwitchResult UPGXAudioSubsystem::SwitchBackendDetailed(EPGXAudioBackendType NewType)
{
	FPGXAudioBackendSwitchResult Result;
	Result.RequestedBackend = NewType;
	Result.PreservedActiveSoundCount = ActiveSoundsMap.Num();

	if (!IsValid(ActiveBackend))
	{
		Result.Status = EPGXAudioBackendSwitchStatus::Failed_NoBackend;
		Result.Message = TEXT("No active backend to switch from");
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SwitchBackend — %s"), *Result.Message);
		RecordEvent(TAG_PGX_Audio_Event_BackendSwitched, Result.Message, FGameplayTag(), FGameplayTag(), false);
		return Result;
	}

	const EPGXAudioBackendType OldType = ActiveBackend->GetBackendType();
	const EPGXAudioBackendType EffectiveTarget = PGXAudioSubsystemInternal::ResolveConcreteBackendType(NewType);
	Result.SourceBackend = OldType;
	Result.ActiveBackend = OldType;

	if (OldType == EffectiveTarget && ActiveBackend->IsOperational())
	{
		Result.bSuccess = true;
		Result.Status = EPGXAudioBackendSwitchStatus::AlreadyActive;
		Result.Message = FString::Printf(TEXT("Already using %s backend"), *ActiveBackend->GetStatusText());
		PGX_LOG_INFO(LogPGXAudio, TEXT("SwitchBackend — %s"), *Result.Message);
		return Result;
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("SwitchBackend — Switching from %s to %s"),
		*ActiveBackend->GetStatusText(), *UEnum::GetValueAsString(NewType));

	// Capture both DA-backed and dynamic channel states before shutdown
	TMap<FGameplayTag, TPair<float, bool>> SavedChannelMap;
	for (const FPGXAudioChannelSnapshot& Ch : GetAllChannelStates())
	{
		if (Ch.ChannelTag.IsValid())
		{
			SavedChannelMap.Add(Ch.ChannelTag, TPair<float, bool>(Ch.Volume, Ch.bMuted));
		}
	}
	for (const FGameplayTag& RegTag : ActiveBackend->GetRegisteredChannelTags())
	{
		if (RegTag.IsValid() && !SavedChannelMap.Contains(RegTag))
		{
			SavedChannelMap.Add(RegTag, TPair<float, bool>(
				ActiveBackend->GetChannelVolume(RegTag),
				ActiveBackend->IsChannelMuted(RegTag)));
		}
	}

	TMap<int32, TWeakObjectPtr<UAudioComponent>> SavedHandleToComponentMap = HandleToComponentMap;
	TMap<int32, FPGXActiveSoundInfo> SavedActiveSoundsMap = ActiveSoundsMap;

	auto RestoreSavedChannels = [this, &SavedChannelMap](int32& OutRestored)
	{
		OutRestored = 0;
		for (const auto& Pair : SavedChannelMap)
		{
			if (Pair.Key.IsValid() && IsValid(ActiveBackend))
			{
				ActiveBackend->SetChannelVolume(Pair.Key, Pair.Value.Key);
				ActiveBackend->SetChannelMuted(Pair.Key, Pair.Value.Value);
				++OutRestored;
			}
		}
	};

	ActiveBackend->ShutdownBackend();

	if (!CreateBackend(NewType))
	{
		PGX_LOG_ERROR(LogPGXAudio, TEXT("SwitchBackend — Failed to create new backend! Attempting rollback..."));
		if (!CreateBackend(OldType))
		{
			ActiveBackend = nullptr;
			AudioState = EPGXAudioState::Error;
			Result.Status = EPGXAudioBackendSwitchStatus::Failed_Rollback;
			Result.ActiveBackend = EPGXAudioBackendType::Auto;
			Result.Message = TEXT("Failed to create requested backend and rollback backend");
			RecordEvent(TAG_PGX_Audio_Event_BackendSwitched, Result.Message, FGameplayTag(), FGameplayTag(), false);
			return Result;
		}

		RestoreSavedChannels(Result.RestoredChannelCount);
		HandleToComponentMap = MoveTemp(SavedHandleToComponentMap);
		ActiveSoundsMap = MoveTemp(SavedActiveSoundsMap);

		if (UPGXAudioMixSubsystem* MixSub = FindMixSubsystem())
		{
			MixSub->ReapplyActiveMixLayers();
		}

		Result.Status = EPGXAudioBackendSwitchStatus::Failed_CreateTarget;
		Result.ActiveBackend = ActiveBackend ? ActiveBackend->GetBackendType() : EPGXAudioBackendType::Auto;
		Result.Message = TEXT("Failed to create requested backend; rolled back to source backend");
		RecordEvent(TAG_PGX_Audio_Event_BackendSwitched, Result.Message, FGameplayTag(), FGameplayTag(), false);
		return Result;
	}

	Result.ActiveBackend = ActiveBackend ? ActiveBackend->GetBackendType() : EPGXAudioBackendType::Auto;
#if WITH_DEV_AUTOMATION_TESTS
	if (bForceNextSwitchResultActiveBackendForTesting)
	{
		Result.ActiveBackend = ForcedNextSwitchResultActiveBackendForTesting;
		bForceNextSwitchResultActiveBackendForTesting = false;
	}
#endif
	if (NewType != EPGXAudioBackendType::Auto && Result.ActiveBackend != NewType)
	{
		// Rollback mismatched backend and restore saved channels cleanly
		if (IsValid(ActiveBackend))
		{
			ActiveBackend->ShutdownBackend();
		}
		if (!CreateBackend(OldType))
		{
			ActiveBackend = nullptr;
			AudioState = EPGXAudioState::Error;
		}
		else
		{
			int32 RestoredOnRollback = 0;
			RestoreSavedChannels(RestoredOnRollback);
			HandleToComponentMap = MoveTemp(SavedHandleToComponentMap);
			ActiveSoundsMap = MoveTemp(SavedActiveSoundsMap);
			if (UPGXAudioMixSubsystem* MixSub = FindMixSubsystem())
			{
				MixSub->ReapplyActiveMixLayers();
			}
		}

		Result.Status = EPGXAudioBackendSwitchStatus::Failed_TargetMismatch;
		Result.Message = FString::Printf(TEXT("Requested %s but resolved %s; rolled back to %s"),
			*UEnum::GetValueAsString(NewType), *UEnum::GetValueAsString(Result.ActiveBackend), *UEnum::GetValueAsString(OldType));
		Result.ActiveBackend = ActiveBackend ? ActiveBackend->GetBackendType() : EPGXAudioBackendType::Auto;
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SwitchBackend — %s"), *Result.Message);
		RecordEvent(TAG_PGX_Audio_Event_BackendSwitched, Result.Message, FGameplayTag(), FGameplayTag(), false);
		return Result;
	}

	RestoreSavedChannels(Result.RestoredChannelCount);
	HandleToComponentMap = MoveTemp(SavedHandleToComponentMap);
	ActiveSoundsMap = MoveTemp(SavedActiveSoundsMap);

	if (UPGXAudioMixSubsystem* MixSub = FindMixSubsystem())
	{
		MixSub->ReapplyActiveMixLayers();
	}

	Result.bSuccess = true;
	Result.Status = EPGXAudioBackendSwitchStatus::Success;
	Result.Message = FString::Printf(TEXT("Switch complete. Restored %d channels and preserved %d active sounds."),
		Result.RestoredChannelCount, Result.PreservedActiveSoundCount);
	PGX_LOG_INFO(LogPGXAudio, TEXT("SwitchBackend — %s"), *Result.Message);

	OnBackendSwitched.Broadcast(OldType, Result.ActiveBackend);
	OnBackendSwitchedNative.Broadcast(OldType, Result.ActiveBackend);

	RecordEvent(TAG_PGX_Audio_Event_BackendSwitched, Result.Message);
	return Result;
}

FString UPGXAudioSubsystem::GetBackendStatusText() const
{
	return ActiveBackend ? ActiveBackend->GetStatusText() : TEXT("No backend");
}

// ── Volume Control ──

void UPGXAudioSubsystem::SetChannelVolume(FGameplayTag ChannelTag, float Volume)
{
	if (!IsValid(ActiveBackend))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SetChannelVolume — No active backend for channel %s"), *ChannelTag.ToString());
		RecordEvent(TAG_PGX_Audio_Event_VolumeChanged, TEXT("No active backend"), ChannelTag, FGameplayTag(), false);
		return;
	}
	if (!ChannelTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SetChannelVolume — Invalid channel tag"));
		RecordEvent(TAG_PGX_Audio_Event_VolumeChanged, TEXT("Invalid channel tag"), ChannelTag, FGameplayTag(), false);
		return;
	}
	if (!FMath::IsFinite(Volume))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SetChannelVolume — Non-finite volume rejected for channel %s"), *ChannelTag.ToString());
		RecordEvent(TAG_PGX_Audio_Event_VolumeChanged, TEXT("Non-finite volume"), ChannelTag, FGameplayTag(), false);
		return;
	}

	const float ClampedVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	const float OldVolume = ActiveBackend->GetChannelVolume(ChannelTag);

	ActiveBackend->SetChannelVolume(ChannelTag, ClampedVolume);

	if (!FMath::IsNearlyEqual(OldVolume, ClampedVolume))
	{
		OnChannelVolumeChanged.Broadcast(ChannelTag, OldVolume, ClampedVolume);
		OnChannelVolumeChangedNative.Broadcast(ChannelTag, OldVolume, ClampedVolume);
		RecordEvent(TAG_PGX_Audio_Event_VolumeChanged, TEXT(""), ChannelTag);
	}
}

float UPGXAudioSubsystem::GetChannelVolume(FGameplayTag ChannelTag) const
{
	return ActiveBackend ? ActiveBackend->GetChannelVolume(ChannelTag) : 1.0f;
}

void UPGXAudioSubsystem::SetChannelMuted(FGameplayTag ChannelTag, bool bMuted)
{
	if (!IsValid(ActiveBackend))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SetChannelMuted — No active backend for channel %s"), *ChannelTag.ToString());
		RecordEvent(TAG_PGX_Audio_Event_MuteChanged, TEXT("No active backend"), ChannelTag, FGameplayTag(), false);
		return;
	}
	if (!ChannelTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("SetChannelMuted — Invalid channel tag"));
		RecordEvent(TAG_PGX_Audio_Event_MuteChanged, TEXT("Invalid channel tag"), ChannelTag, FGameplayTag(), false);
		return;
	}

	ActiveBackend->SetChannelMuted(ChannelTag, bMuted);

	OnMuteChanged.Broadcast(ChannelTag, bMuted);
	OnMuteChangedNative.Broadcast(ChannelTag, bMuted);
	RecordEvent(TAG_PGX_Audio_Event_MuteChanged, TEXT(""), ChannelTag);
}

bool UPGXAudioSubsystem::IsChannelMuted(FGameplayTag ChannelTag) const
{
	return ActiveBackend ? ActiveBackend->IsChannelMuted(ChannelTag) : false;
}

void UPGXAudioSubsystem::SetMuteAll(bool bMuted)
{
	if (bGlobalMute == bMuted)
	{
		return;
	}

	bGlobalMute = bMuted;
	PGX_LOG_INFO(LogPGXAudio, TEXT("SetMuteAll — %s"), bMuted ? TEXT("MUTED") : TEXT("UNMUTED"));

	if (IsValid(ActiveBackend))
	{
		if (bMuted)
		{
			ChannelsMutedBeforeGlobalMute.Empty();
			const TArray<FPGXAudioChannelSnapshot> Channels = GetAllChannelStates();
			for (const FPGXAudioChannelSnapshot& Ch : Channels)
			{
				if (!Ch.ChannelTag.IsValid())
				{
					continue;
				}
				const UPGXAudioChannelConfig* ChannelCfg = FindChannelConfig(Ch.ChannelTag);
				if (ChannelCfg && !ChannelCfg->bAffectedByGlobalMute)
				{
					continue;
				}
				if (ActiveBackend->IsChannelMuted(Ch.ChannelTag))
				{
					ChannelsMutedBeforeGlobalMute.Add(Ch.ChannelTag);
				}
				else
				{
					SetChannelMuted(Ch.ChannelTag, true);
				}
			}
		}
		else
		{
			const TArray<FPGXAudioChannelSnapshot> Channels = GetAllChannelStates();
			for (const FPGXAudioChannelSnapshot& Ch : Channels)
			{
				if (!Ch.ChannelTag.IsValid())
				{
					continue;
				}
				const UPGXAudioChannelConfig* ChannelCfg = FindChannelConfig(Ch.ChannelTag);
				if (ChannelCfg && !ChannelCfg->bAffectedByGlobalMute)
				{
					continue;
				}
				if (!ChannelsMutedBeforeGlobalMute.Contains(Ch.ChannelTag))
				{
					SetChannelMuted(Ch.ChannelTag, false);
				}
			}
			ChannelsMutedBeforeGlobalMute.Empty();
		}
	}

	RecordEvent(TAG_PGX_Audio_Event_MuteChanged, bMuted ? TEXT("GlobalMuteOn") : TEXT("GlobalMuteOff"));
}

TArray<FPGXAudioChannelSnapshot> UPGXAudioSubsystem::GetAllChannelStates() const
{
	TArray<FPGXAudioChannelSnapshot> Result;
	TSet<FGameplayTag> SeenChannels;

	for (const TObjectPtr<UPGXAudioChannelConfig>& ChannelConfig : RetainedChannelConfigs)
	{
		if (!IsValid(ChannelConfig) || !ChannelConfig->ChannelTag.IsValid())
		{
			continue;
		}
		SeenChannels.Add(ChannelConfig->ChannelTag);

		FPGXAudioChannelSnapshot Snapshot;
		Snapshot.ChannelTag = ChannelConfig->ChannelTag;
		Snapshot.DisplayName = ChannelConfig->ChannelDisplayName.ToString();
		Snapshot.Volume = ActiveBackend ? ActiveBackend->GetChannelVolume(ChannelConfig->ChannelTag) : ChannelConfig->DefaultVolume;
		Snapshot.bMuted = ActiveBackend ? ActiveBackend->IsChannelMuted(ChannelConfig->ChannelTag) : false;

		int32 SoundCount = 0;
		for (const auto& Pair : ActiveSoundsMap)
		{
			if (Pair.Value.ChannelTag == ChannelConfig->ChannelTag)
			{
				SoundCount++;
			}
		}
		Snapshot.ActiveSoundCount = SoundCount;
		Result.Add(Snapshot);
	}

	if (IsValid(ActiveBackend))
	{
		for (const FGameplayTag& DynamicTag : ActiveBackend->GetRegisteredChannelTags())
		{
			if (!DynamicTag.IsValid() || SeenChannels.Contains(DynamicTag))
			{
				continue;
			}
			FPGXAudioChannelSnapshot Snapshot;
			Snapshot.ChannelTag = DynamicTag;
			Snapshot.DisplayName = DynamicTag.GetTagName().ToString();
			Snapshot.Volume = ActiveBackend->GetChannelVolume(DynamicTag);
			Snapshot.bMuted = ActiveBackend->IsChannelMuted(DynamicTag);

			int32 SoundCount = 0;
			for (const auto& Pair : ActiveSoundsMap)
			{
				if (Pair.Value.ChannelTag == DynamicTag)
				{
					SoundCount++;
				}
			}
			Snapshot.ActiveSoundCount = SoundCount;
			Result.Add(Snapshot);
		}
	}

	return Result;
}

// ── Playback ──

FPGXSoundHandle UPGXAudioSubsystem::StartPlaybackInternal(USoundBase* Sound, const FPGXAudioPlayParams& Params, bool bSpatial3D,
	const FVector& Location, const FRotator& Rotation, USceneComponent* AttachComponent, FName AttachPointName)
{
	if (!IsValid(Sound))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlaySound — Invalid sound"));
		RecordEvent(TAG_PGX_Audio_Event_Play, TEXT("Invalid sound"), Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}
	if (AudioState != EPGXAudioState::Ready)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlaySound — Audio subsystem is not ready: %s"), *UEnum::GetValueAsString(AudioState));
		RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}
	if (!FMath::IsFinite(Params.VolumeMultiplier) || Params.VolumeMultiplier < 0.0f ||
		!FMath::IsFinite(Params.PitchMultiplier) || Params.PitchMultiplier <= 0.0f ||
		!FMath::IsFinite(Params.FadeInDuration) || Params.FadeInDuration < 0.0f)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlaySound — Invalid numeric play parameters rejected for %s"), *Sound->GetName());
		RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}
	if (bSpatial3D && (Location.ContainsNaN() || Rotation.ContainsNaN()))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlaySound — NaN location/rotation rejected for %s"), *Sound->GetName());
		RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}
	if (IsRunningDedicatedServer())
	{
		return FPGXSoundHandle::Invalid();
	}

	UWorld* World = nullptr;
	if (const UGameInstance* GI = GetGameInstance())
	{
		World = GI->GetWorld();
	}
	if (!IsValid(World) || World->GetNetMode() == NM_DedicatedServer)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlaySound — No valid client world for %s"), *Sound->GetName());
		RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}

	const UPGXAudioProfile* Profile = FindAudioProfile(Params.ProfileTag);
	const UPGXAudioChannelConfig* ChannelConfig = FindChannelConfig(Params.ChannelTag);

	// Enforce total and per-channel concurrency limits
	int32 GlobalCap = EnforcedMaxConcurrentSounds > 0 ? EnforcedMaxConcurrentSounds : 0;
	int32 ChannelCap = (ChannelConfig && ChannelConfig->MaxConcurrent > 0)
		? ChannelConfig->MaxConcurrent
		: (AudioConfig ? AudioConfig->DefaultMaxConcurrentPerChannel : 0);

	auto FindReclaimCandidate = [this, &Params](bool bMatchChannel) -> FPGXSoundHandle
	{
		const EPGXAudioConcurrencyPolicy Policy = AudioConfig
			? AudioConfig->DefaultConcurrencyPolicy
			: EPGXAudioConcurrencyPolicy::StopOldest;
		if (Policy == EPGXAudioConcurrencyPolicy::RejectNew)
		{
			return FPGXSoundHandle::Invalid();
		}

		const FPGXActiveSoundInfo* BestCandidate = nullptr;
		for (const auto& Pair : ActiveSoundsMap)
		{
			if (bMatchChannel && Pair.Value.ChannelTag != Params.ChannelTag)
			{
				continue;
			}
			if (Policy == EPGXAudioConcurrencyPolicy::StopLowestPriority)
			{
				if (Pair.Value.Priority > Params.Priority)
				{
					continue;
				}
				if (!BestCandidate || Pair.Value.Priority < BestCandidate->Priority ||
					(Pair.Value.Priority == BestCandidate->Priority && Pair.Value.Handle.StartTime < BestCandidate->Handle.StartTime))
				{
					BestCandidate = &Pair.Value;
				}
			}
			else
			{
				if (!BestCandidate || Pair.Value.Handle.StartTime < BestCandidate->Handle.StartTime)
				{
					BestCandidate = &Pair.Value;
				}
			}
		}
		return BestCandidate ? BestCandidate->Handle : FPGXSoundHandle::Invalid();
	};

	if (GlobalCap > 0 && ActiveSoundsMap.Num() >= GlobalCap)
	{
		const FPGXSoundHandle ReclaimHandle = FindReclaimCandidate(false);
		if (!ReclaimHandle.IsValid())
		{
			RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
			return FPGXSoundHandle::Invalid();
		}
		StopSound(ReclaimHandle, 0.0f);
	}

	if (ChannelCap > 0 && Params.ChannelTag.IsValid())
	{
		int32 ChannelActiveCount = 0;
		for (const auto& Pair : ActiveSoundsMap)
		{
			if (Pair.Value.ChannelTag == Params.ChannelTag)
			{
				ChannelActiveCount++;
			}
		}
		if (ChannelActiveCount >= ChannelCap)
		{
			const FPGXSoundHandle ReclaimHandle = FindReclaimCandidate(true);
			if (!ReclaimHandle.IsValid())
			{
				RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
				return FPGXSoundHandle::Invalid();
			}
			StopSound(ReclaimHandle, 0.0f);
		}
	}

	// Acquire reusable AudioComponent from SoundPool
	UAudioComponent* AudioComp = SoundPool ? SoundPool->AcquireComponent(World) : nullptr;
	if (!IsValid(AudioComp))
	{
		const FPGXSoundHandle ReclaimHandle = FindReclaimCandidate(false);
		if (ReclaimHandle.IsValid())
		{
			StopSound(ReclaimHandle, 0.0f);
			AudioComp = SoundPool ? SoundPool->AcquireComponent(World) : nullptr;
		}
	}

	if (!IsValid(AudioComp))
	{
		const int32 AvailableNow = SoundPool ? SoundPool->GetStats().Available : 0;
		OnPoolExhausted.Broadcast(1, AvailableNow);
		OnPoolExhaustedNative.Broadcast(1, AvailableNow);
		RecordEvent(TAG_PGX_Audio_Event_PoolExhausted, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
		RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}

	const float FinalVolume = Params.VolumeMultiplier * (Profile ? Profile->VolumeMultiplier : 1.0f);
	const float FinalPitch = Params.PitchMultiplier * (Profile ? Profile->PitchMultiplier : 1.0f);

	AudioComp->OnAudioFinishedNative.RemoveAll(this);
	AudioComp->SetSound(Sound);
	AudioComp->SetVolumeMultiplier(FinalVolume);
	AudioComp->SetPitchMultiplier(FinalPitch);
	AudioComp->bAutoDestroy = false;

	const bool bForce2D = !bSpatial3D || (Profile && Profile->bIs2D);
	AudioComp->bAllowSpatialization = !bForce2D;

	if (IsValid(AttachComponent))
	{
		AudioComp->AttachToComponent(AttachComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachPointName);
	}
	else if (bSpatial3D && !bForce2D)
	{
		AudioComp->SetWorldLocationAndRotation(Location, Rotation);
	}

	// Apply channel routing (SoundClassOverride + ControlBus modulation)
	if (ChannelConfig)
	{
		if (!ChannelConfig->SoundClassRef.IsNull())
		{
			if (USoundClass* SC = ChannelConfig->SoundClassRef.LoadSynchronous())
			{
				AudioComp->SoundClassOverride = SC;
				RetainedRoutingAssets.AddUnique(SC);
			}
		}
		if (!ChannelConfig->ControlBusRef.IsNull())
		{
			if (USoundControlBus* Bus = ChannelConfig->ControlBusRef.LoadSynchronous())
			{
				TSet<USoundModulatorBase*> Modulators;
				Modulators.Add(Bus);
				AudioComp->SetModulationRouting(Modulators, EModulationDestination::Volume, EModulationRouting::Override);
				RetainedRoutingAssets.AddUnique(Bus);
			}
		}
	}

	// Apply attenuation & concurrency from profile
	if (Profile && !Profile->AttenuationSettings.IsNull() && !bForce2D)
	{
		if (USoundAttenuation* Attenuation = Profile->AttenuationSettings.LoadSynchronous())
		{
			AudioComp->SetAttenuationSettings(Attenuation);
			RetainedRoutingAssets.AddUnique(Attenuation);
		}
	}
	AudioComp->ConcurrencySet.Reset();
	if (Profile && !Profile->ConcurrencySettings.IsNull())
	{
		if (USoundConcurrency* Concurrency = Profile->ConcurrencySettings.LoadSynchronous())
		{
			AudioComp->ConcurrencySet.Add(Concurrency);
			RetainedRoutingAssets.AddUnique(Concurrency);
		}
	}

	AudioComp->OnAudioFinishedNative.AddUObject(this, &UPGXAudioSubsystem::HandleAudioComponentFinished);

	const float FadeIn = Params.FadeInDuration > 0.0f
		? Params.FadeInDuration
		: (Profile ? FMath::Max(0.0f, Profile->FadeInDuration) : 0.0f);

	if (FApp::CanEverRenderAudio() && World->GetAudioDeviceRaw())
	{
		if (FadeIn > 0.0f)
		{
			AudioComp->FadeIn(FadeIn, FinalVolume);
		}
		else
		{
			AudioComp->Play();
		}
		if (bSystemAudioPaused)
		{
			AudioComp->SetPaused(true);
		}
	}

	FPGXSoundHandle Handle;
	Handle.Id = GenerateHandleId();
	Handle.ChannelTag = Params.ChannelTag;
	Handle.ProfileTag = Params.ProfileTag;
	Handle.StartTime = World->GetTimeSeconds() > 0.0 ? World->GetTimeSeconds() : FPlatformTime::Seconds();

	FPGXActiveSoundInfo Info;
	Info.Handle = Handle;
	Info.SoundName = Sound->GetName();
	Info.ChannelTag = Params.ChannelTag;
	Info.ProfileTag = Params.ProfileTag;
	Info.Priority = Params.Priority;
	Info.Location = bSpatial3D ? Location : FVector::ZeroVector;
	Info.bIs3D = !bForce2D;

	ActiveSoundsMap.Add(Handle.Id, Info);
	HandleToComponentMap.Add(Handle.Id, AudioComp);
	TrackedAudioComponents.AddUnique(AudioComp);

	RecordEvent(TAG_PGX_Audio_Event_Play, Sound->GetName(), Params.ChannelTag, Params.ProfileTag, true);
	UpdateDuckingState();

	OnSoundPlayed.Broadcast(Handle, Params.ProfileTag);
	OnSoundPlayedNative.Broadcast(Handle, Params.ProfileTag);

	return Handle;
}

FPGXSoundHandle UPGXAudioSubsystem::PlaySound2D(USoundBase* Sound, const FPGXAudioPlayParams& Params)
{
	return StartPlaybackInternal(Sound, Params, false, FVector::ZeroVector, FRotator::ZeroRotator, nullptr, NAME_None);
}

FPGXSoundHandle UPGXAudioSubsystem::PlaySoundAtLocation(USoundBase* Sound, FVector Location, FRotator Rotation, const FPGXAudioPlayParams& Params)
{
	return StartPlaybackInternal(Sound, Params, true, Location, Rotation, nullptr, NAME_None);
}

FPGXSoundHandle UPGXAudioSubsystem::PlaySoundAttached(USoundBase* Sound, USceneComponent* AttachComponent,
	FName AttachPointName, const FPGXAudioPlayParams& Params)
{
	if (!IsValid(AttachComponent))
	{
		const FString SoundName = IsValid(Sound) ? Sound->GetName() : TEXT("Invalid sound");
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlaySoundAttached — Invalid attach component for %s"), *SoundName);
		RecordEvent(TAG_PGX_Audio_Event_Play, SoundName, Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}

	return StartPlaybackInternal(
		Sound, Params, true, AttachComponent->GetComponentLocation(), AttachComponent->GetComponentRotation(),
		AttachComponent, AttachPointName);
}

void UPGXAudioSubsystem::HandleAudioComponentFinished(UAudioComponent* FinishedComp)
{
	if (!IsValid(FinishedComp))
	{
		TrackedAudioComponents.RemoveAll([](const TObjectPtr<UAudioComponent>& Ptr) { return !IsValid(Ptr); });
		return;
	}

	FinishedComp->OnAudioFinishedNative.RemoveAll(this);

	int32 FinishedHandleId = INDEX_NONE;
	for (const auto& Pair : HandleToComponentMap)
	{
		if (Pair.Value.Get() == FinishedComp)
		{
			FinishedHandleId = Pair.Key;
			break;
		}
	}

	FPGXSoundHandle FinishedHandle = FPGXSoundHandle::Invalid();
	FPGXActiveSoundInfo FinishedInfo;
	bool bHadActiveEntry = false;

	if (FinishedHandleId != INDEX_NONE)
	{
		HandleToComponentMap.Remove(FinishedHandleId);
		if (FPGXActiveSoundInfo* InfoPtr = ActiveSoundsMap.Find(FinishedHandleId))
		{
			FinishedInfo = *InfoPtr;
			FinishedHandle = InfoPtr->Handle;
			bHadActiveEntry = true;
			ActiveSoundsMap.Remove(FinishedHandleId);
		}
	}

	if (SoundPool && SoundPool->IsActivePooledComponent(FinishedComp))
	{
		SoundPool->ReleaseComponent(FinishedComp);
	}
	else if (!TrackedAudioComponents.Contains(FinishedComp) || !SoundPool)
	{
		FinishedComp->DestroyComponent();
	}
	TrackedAudioComponents.Remove(FinishedComp);

	if (bHadActiveEntry)
	{
		const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
		const double NowTime = (World && World->GetTimeSeconds() > 0.0) ? World->GetTimeSeconds() : FPlatformTime::Seconds();
		const float ElapsedDur = FMath::Max(0.0f, static_cast<float>(NowTime - FinishedHandle.StartTime));

		RecordEvent(TAG_PGX_Audio_Event_Stop, FinishedInfo.SoundName, FinishedInfo.ChannelTag, FinishedInfo.ProfileTag, true, ElapsedDur);
		UpdateDuckingState();

		OnSoundStopped.Broadcast(FinishedHandle, EPGXSoundStopReason::FadeComplete);
		OnSoundStoppedNative.Broadcast(FinishedHandle, EPGXSoundStopReason::FadeComplete);
	}
}

void UPGXAudioSubsystem::StopSound(FPGXSoundHandle Handle, float FadeOutDuration)
{
	if (!Handle.IsValid())
	{
		return;
	}

	const float SafeFadeOut = (FMath::IsFinite(FadeOutDuration) && FadeOutDuration > 0.0f) ? FadeOutDuration : 0.0f;

	FPGXActiveSoundInfo StoppedInfo;
	const bool bFoundInfo = ActiveSoundsMap.RemoveAndCopyValue(Handle.Id, StoppedInfo);

	TWeakObjectPtr<UAudioComponent> CompPtr;
	const bool bFoundComp = HandleToComponentMap.RemoveAndCopyValue(Handle.Id, CompPtr);

	// Idempotent stop: do not emit duplicate stop events/notifications for already stopped/unknown handles
	if (!bFoundInfo && !bFoundComp)
	{
		return;
	}

	if (UAudioComponent* Comp = CompPtr.Get(); IsValid(Comp))
	{
		const UPGXAudioProfile* Profile = FindAudioProfile(StoppedInfo.ProfileTag);
		const float EffectiveFade = SafeFadeOut > 0.0f ? SafeFadeOut : (Profile ? FMath::Max(0.0f, Profile->FadeOutDuration) : 0.0f);

		if (EffectiveFade > 0.0f && Comp->IsPlaying())
		{
			// Keep OnAudioFinishedNative bound so HandleAudioComponentFinished releases/destroys once fade completes
			Comp->FadeOut(EffectiveFade, 0.0f);
		}
		else
		{
			Comp->OnAudioFinishedNative.RemoveAll(this);
			Comp->Stop();
			if (SoundPool && SoundPool->IsActivePooledComponent(Comp))
			{
				SoundPool->ReleaseComponent(Comp);
			}
			else
			{
				Comp->DestroyComponent();
			}
			TrackedAudioComponents.Remove(Comp);
		}
	}

	const FPGXSoundHandle BroadcastHandle = bFoundInfo ? StoppedInfo.Handle : Handle;
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const double NowTime = (World && World->GetTimeSeconds() > 0.0) ? World->GetTimeSeconds() : FPlatformTime::Seconds();
	const float ElapsedDur = BroadcastHandle.StartTime > 0.0 ? FMath::Max(0.0f, static_cast<float>(NowTime - BroadcastHandle.StartTime)) : 0.0f;

	RecordEvent(TAG_PGX_Audio_Event_Stop, StoppedInfo.SoundName, BroadcastHandle.ChannelTag, BroadcastHandle.ProfileTag, true, ElapsedDur);
	UpdateDuckingState();

	OnSoundStopped.Broadcast(BroadcastHandle, EPGXSoundStopReason::Explicit);
	OnSoundStoppedNative.Broadcast(BroadcastHandle, EPGXSoundStopReason::Explicit);
}

void UPGXAudioSubsystem::StopAllSounds(float FadeOutDuration)
{
	TArray<FPGXSoundHandle> ActiveHandles;
	ActiveHandles.Reserve(ActiveSoundsMap.Num());
	for (const auto& Pair : ActiveSoundsMap)
	{
		ActiveHandles.Add(Pair.Value.Handle);
	}
	for (const auto& Pair : HandleToComponentMap)
	{
		if (!ActiveSoundsMap.Contains(Pair.Key))
		{
			FPGXSoundHandle Fallback;
			Fallback.Id = Pair.Key;
			ActiveHandles.Add(Fallback);
		}
	}

	for (const FPGXSoundHandle& Handle : ActiveHandles)
	{
		StopSound(Handle, FadeOutDuration);
	}
}

void UPGXAudioSubsystem::UpdateDuckingState()
{
	UPGXAudioMixSubsystem* MixSub = FindMixSubsystem();
	if (!IsValid(MixSub))
	{
		return;
	}

	TSet<FGameplayTag> ActiveChannels;
	for (const auto& Pair : ActiveSoundsMap)
	{
		if (Pair.Value.ChannelTag.IsValid())
		{
			ActiveChannels.Add(Pair.Value.ChannelTag);
		}
	}
	MixSub->EvaluateDuckingForActiveChannels(ActiveChannels);
}

// ── Resolution ──

USoundBase* UPGXAudioSubsystem::ResolveSoundInternal(const UPGXSoundDefinition* Definition, const FGameplayTagContainer& ContextTags,
	float* OutVolumeMultiplier, float* OutPitchMultiplier)
{
	if (OutVolumeMultiplier) { *OutVolumeMultiplier = 1.0f; }
	if (OutPitchMultiplier)  { *OutPitchMultiplier = 1.0f; }

	if (!IsValid(Definition))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("ResolveSound — Invalid SoundDefinition"));
		return nullptr;
	}
	if (Definition->Variants.Num() == 0)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("ResolveSound — SoundDefinition %s has no variants"), *Definition->GetName());
		return nullptr;
	}

	TArray<const FPGXSoundVariant*> SpecificMatches;
	TArray<const FPGXSoundVariant*> UniversalMatches;
	for (const FPGXSoundVariant& Variant : Definition->Variants)
	{
		if (Variant.ContextTags.IsEmpty())
		{
			UniversalMatches.Add(&Variant);
		}
		else if (ContextTags.HasAll(Variant.ContextTags))
		{
			SpecificMatches.Add(&Variant);
		}
	}

	// Prefer specific ContextTag matches over universal fallbacks
	TArray<const FPGXSoundVariant*>& Matches = !SpecificMatches.IsEmpty() ? SpecificMatches : UniversalMatches;
	if (Matches.IsEmpty())
	{
		Matches.Add(&Definition->Variants[0]);
	}

	const FPGXSoundVariant* Selected = nullptr;

	switch (Definition->SelectionMode)
	{
	case EPGXSoundSelectionMode::Random:
		Selected = Matches[FMath::RandRange(0, Matches.Num() - 1)];
		break;

	case EPGXSoundSelectionMode::Weighted:
		{
			float TotalWeight = 0.0f;
			for (const FPGXSoundVariant* M : Matches)
			{
				if (FMath::IsFinite(M->Weight) && M->Weight > 0.0f)
				{
					TotalWeight += M->Weight;
				}
			}
			if (TotalWeight <= 0.0f)
			{
				Selected = Matches[0];
				break;
			}
			float Roll = FMath::FRand() * TotalWeight;
			for (const FPGXSoundVariant* M : Matches)
			{
				if (!FMath::IsFinite(M->Weight) || M->Weight <= 0.0f)
				{
					continue;
				}
				Roll -= M->Weight;
				if (Roll <= 0.0f)
				{
					Selected = M;
					break;
				}
			}
			if (!Selected)
			{
				Selected = Matches.Last();
			}
		}
		break;

	case EPGXSoundSelectionMode::First:
		Selected = Matches[0];
		break;

	case EPGXSoundSelectionMode::Sequential:
		{
			int32& DefIndex = SequentialVariantIndex.FindOrAdd(FObjectKey(Definition), 0);
			Selected = Matches[DefIndex % Matches.Num()];
			DefIndex++;
		}
		break;
	}

	if (!Selected || Selected->Sounds.Num() == 0)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("ResolveSound — No sound assets matched definition %s"), *Definition->GetName());
		return nullptr;
	}

	if (OutVolumeMultiplier)
	{
		*OutVolumeMultiplier = (FMath::IsFinite(Selected->VolumeMultiplier) && Selected->VolumeMultiplier >= 0.0f)
			? Selected->VolumeMultiplier
			: 1.0f;
	}
	if (OutPitchMultiplier)
	{
		const float MinPitch = (FMath::IsFinite(Selected->PitchRange.X) && Selected->PitchRange.X > 0.0f)
			? static_cast<float>(Selected->PitchRange.X)
			: 1.0f;
		const float MaxPitch = (FMath::IsFinite(Selected->PitchRange.Y) && Selected->PitchRange.Y > 0.0f)
			? static_cast<float>(Selected->PitchRange.Y)
			: MinPitch;
		*OutPitchMultiplier = (MaxPitch > MinPitch)
			? FMath::FRandRange(MinPitch, MaxPitch)
			: MinPitch;
	}

	TArray<int32> NonNullIndices;
	for (int32 i = 0; i < Selected->Sounds.Num(); ++i)
	{
		if (!Selected->Sounds[i].IsNull())
		{
			NonNullIndices.Add(i);
		}
	}
	if (NonNullIndices.IsEmpty())
	{
		return nullptr;
	}

	const int32 PickedIndex = NonNullIndices[FMath::RandRange(0, NonNullIndices.Num() - 1)];
	USoundBase* LoadedSound = Selected->Sounds[PickedIndex].LoadSynchronous();
	if (IsValid(LoadedSound))
	{
		RetainedRoutingAssets.AddUnique(LoadedSound);
	}
	return LoadedSound;
}

USoundBase* UPGXAudioSubsystem::ResolveSound(const UPGXSoundDefinition* Definition, const FGameplayTagContainer& ContextTags)
{
	return ResolveSoundInternal(Definition, ContextTags, nullptr, nullptr);
}

FPGXSoundHandle UPGXAudioSubsystem::PlayResolved(const UPGXSoundDefinition* Definition, const FPGXAudioPlayParams& Params)
{
	float VariantVol = 1.0f;
	float VariantPitch = 1.0f;
	USoundBase* Sound = ResolveSoundInternal(Definition, Params.ContextTags, &VariantVol, &VariantPitch);
	if (!IsValid(Sound))
	{
		const FString DefinitionName = IsValid(Definition) ? Definition->GetName() : TEXT("Invalid SoundDefinition");
		RecordEvent(TAG_PGX_Audio_Event_Play, DefinitionName, Params.ChannelTag, Params.ProfileTag, false);
		return FPGXSoundHandle::Invalid();
	}

	FPGXAudioPlayParams ResolvedParams = Params;
	if (!ResolvedParams.ChannelTag.IsValid() && Definition)
	{
		ResolvedParams.ChannelTag = Definition->DefaultChannelTag;
	}
	if (!ResolvedParams.ProfileTag.IsValid() && Definition)
	{
		ResolvedParams.ProfileTag = Definition->DefaultProfileTag;
	}
	ResolvedParams.VolumeMultiplier *= VariantVol;
	ResolvedParams.PitchMultiplier *= VariantPitch;

	return PlaySound2D(Sound, ResolvedParams);
}

// ── Music & Dialogue Facades ──

void UPGXAudioSubsystem::PlayMusic(USoundBase* Music, float FadeInDuration)
{
	if (MusicManager) MusicManager->PlayMusic(Music, FadeInDuration);
}

void UPGXAudioSubsystem::StopMusic(float FadeOutDuration)
{
	if (MusicManager) MusicManager->StopMusic(FadeOutDuration);
}

void UPGXAudioSubsystem::PauseMusic()
{
	if (MusicManager) MusicManager->PauseMusic();
}

void UPGXAudioSubsystem::ResumeMusic()
{
	if (MusicManager) MusicManager->ResumeMusic();
}

void UPGXAudioSubsystem::CrossfadeTo(USoundBase* NewMusic, float CrossfadeDuration)
{
	if (MusicManager) MusicManager->CrossfadeTo(NewMusic, CrossfadeDuration);
}

void UPGXAudioSubsystem::PlayPlaylist(const UPGXMusicPlaylist* Playlist)
{
	if (MusicManager) MusicManager->PlayPlaylist(Playlist);
}

void UPGXAudioSubsystem::SetMusicState(FGameplayTag StateTag)
{
	if (MusicManager) MusicManager->SetMusicState(StateTag);
}

FGameplayTag UPGXAudioSubsystem::GetMusicState() const
{
	return MusicManager ? MusicManager->GetMusicState() : FGameplayTag();
}

EPGXMusicState UPGXAudioSubsystem::GetMusicPlaybackState() const
{
	return MusicManager ? MusicManager->GetState() : EPGXMusicState::Idle;
}

FString UPGXAudioSubsystem::GetCurrentTrackName() const
{
	return MusicManager ? MusicManager->GetCurrentTrackName() : TEXT("None");
}

bool UPGXAudioSubsystem::QueueDialogue(USoundBase* Sound, FText SubtitleText, float Duration,
	FGameplayTag SpeakerTag, FGameplayTag PriorityTag, EPGXDialogueInterruptPolicy Policy)
{
	return DialogueManager ? DialogueManager->QueueDialogue(Sound, SubtitleText, Duration, SpeakerTag, PriorityTag, Policy) : false;
}

void UPGXAudioSubsystem::StopDialogue(float FadeOutDuration)
{
	if (DialogueManager) DialogueManager->StopDialogue(FadeOutDuration);
}

void UPGXAudioSubsystem::ClearDialogueQueue()
{
	if (DialogueManager) DialogueManager->ClearDialogueQueue();
}

int32 UPGXAudioSubsystem::GetDialogueQueueCount() const
{
	return DialogueManager ? DialogueManager->GetDialogueQueueCount() : 0;
}

bool UPGXAudioSubsystem::IsDialoguePlaying() const
{
	return DialogueManager ? DialogueManager->IsDialoguePlaying() : false;
}

// ── Query ──

bool UPGXAudioSubsystem::IsSoundPlaying(FPGXSoundHandle Handle) const
{
	return Handle.IsValid() && ActiveSoundsMap.Contains(Handle.Id);
}

void UPGXAudioSubsystem::GetEnforcedProfileBudgets(int32& OutAudioMemoryMB, int32& OutMaxConcurrentSounds, int32& OutSoundPoolMaxSize) const
{
	OutAudioMemoryMB = EnforcedAudioMemory_MB;
	OutMaxConcurrentSounds = EnforcedMaxConcurrentSounds;
	OutSoundPoolMaxSize = EnforcedSoundPoolMaxSize;
}

FPGXSoundHandle UPGXAudioSubsystem::AllocateExternalSoundHandle(const FGameplayTag& ChannelTag, const FGameplayTag& ProfileTag, float /*Duration*/, const FString& SoundName)
{
	FPGXSoundHandle Handle;
	Handle.Id = GenerateHandleId();
	Handle.ChannelTag = ChannelTag;
	Handle.ProfileTag = ProfileTag;

	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	Handle.StartTime = (World && World->GetTimeSeconds() > 0.0) ? World->GetTimeSeconds() : FPlatformTime::Seconds();

	FPGXActiveSoundInfo Info;
	Info.Handle = Handle;
	Info.SoundName = SoundName;
	Info.ChannelTag = ChannelTag;
	Info.ProfileTag = ProfileTag;
	Info.Priority = 100;
	Info.bIs3D = false;

	ActiveSoundsMap.Add(Handle.Id, Info);
	UpdateDuckingState();
	return Handle;
}

void UPGXAudioSubsystem::NotifyExternalSoundStopped(FPGXSoundHandle Handle, EPGXSoundStopReason Reason)
{
	if (!Handle.IsValid())
	{
		return;
	}

	FPGXActiveSoundInfo RemovedInfo;
	if (!ActiveSoundsMap.RemoveAndCopyValue(Handle.Id, RemovedInfo))
	{
		return;
	}

	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const double NowTime = (World && World->GetTimeSeconds() > 0.0) ? World->GetTimeSeconds() : FPlatformTime::Seconds();
	const float ElapsedDur = RemovedInfo.Handle.StartTime > 0.0
		? FMath::Max(0.0f, static_cast<float>(NowTime - RemovedInfo.Handle.StartTime))
		: 0.0f;

	RecordEvent(TAG_PGX_Audio_Event_Stop, RemovedInfo.SoundName, RemovedInfo.ChannelTag, RemovedInfo.ProfileTag, true, ElapsedDur);
	UpdateDuckingState();

	OnSoundStopped.Broadcast(RemovedInfo.Handle, Reason);
	OnSoundStoppedNative.Broadcast(RemovedInfo.Handle, Reason);
}

void UPGXAudioSubsystem::RecordExternalAudioEvent(const FGameplayTag& EventTag, const FString& SoundName,
	const FGameplayTag& ChannelTag, const FGameplayTag& ProfileTag, bool bSuccess, float Duration)
{
	RecordEvent(EventTag, SoundName, ChannelTag, ProfileTag, bSuccess, Duration);
}

int32 UPGXAudioSubsystem::GetActiveSoundCount() const
{
	return ActiveSoundsMap.Num();
}

TArray<FPGXActiveSoundInfo> UPGXAudioSubsystem::GetActiveSounds() const
{
	TArray<FPGXActiveSoundInfo> Result;
	Result.Reserve(ActiveSoundsMap.Num());

	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const double Now = (World && World->GetTimeSeconds() > 0.0) ? World->GetTimeSeconds() : FPlatformTime::Seconds();
	for (const auto& Pair : ActiveSoundsMap)
	{
		FPGXActiveSoundInfo Info = Pair.Value;
		Info.Age = FMath::Max(0.0f, static_cast<float>(Now - Info.Handle.StartTime));
		Result.Add(Info);
	}

	return Result;
}

FPGXAudioSystemSnapshot UPGXAudioSubsystem::GetAudioSnapshot() const
{
	FPGXAudioSystemSnapshot Snapshot;
	Snapshot.State = AudioState;
	Snapshot.BackendType = GetActiveBackendType();
	Snapshot.Channels = GetAllChannelStates();
	Snapshot.ActiveSounds = GetActiveSounds();
	Snapshot.MusicState = GetMusicPlaybackState();
	Snapshot.PoolStats = GetPoolStatistics();
	Snapshot.MemoryInfo = GetMemoryEstimate();
	return Snapshot;
}

FPGXSoundPoolStats UPGXAudioSubsystem::GetPoolStatistics() const
{
	return SoundPool ? SoundPool->GetStats() : FPGXSoundPoolStats();
}

FPGXAudioMemoryInfo UPGXAudioSubsystem::GetMemoryEstimate() const
{
	FPGXAudioMemoryInfo Info = SoundPool ? SoundPool->GetMemoryInfo() : FPGXAudioMemoryInfo();
	Info.LoadedSoundCount = ActiveSoundsMap.Num();
	return Info;
}

TArray<FPGXAudioEventRecord> UPGXAudioSubsystem::GetEventHistory(int32 MaxCount) const
{
	if (!ShouldExposeEventHistory())
	{
		return TArray<FPGXAudioEventRecord>();
	}

	const int32 ResolvedMaxCount = FMath::Clamp(MaxCount, 0, GetResolvedMaxEventHistorySize());
	const int32 Count = FMath::Min(ResolvedMaxCount, EventHistory.Num());
	if (Count <= 0)
	{
		return TArray<FPGXAudioEventRecord>();
	}

	const int32 StartIdx = EventHistory.Num() - Count;
	TArray<FPGXAudioEventRecord> Result;
	Result.Reserve(Count);
	for (int32 i = StartIdx; i < EventHistory.Num(); ++i)
	{
		Result.Add(EventHistory[i]);
	}
	return Result;
}

// ── Internal ──

void UPGXAudioSubsystem::LoadConfig()
{
	const UPGXAudioSettings* Settings = GetDefault<UPGXAudioSettings>();
	AudioConfig = PGX::ResolveSingleConfig<UPGXAudioConfig>(Settings->ActiveConfig, TEXT("Audio"));

	if (IsValid(AudioConfig))
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("LoadConfig — Loaded config: %s"), *AudioConfig->GetPathName());
	}
}

void UPGXAudioSubsystem::CacheAudioAssets()
{
	const FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	const IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();
	const UPGXAudioSettings* Settings = GetDefault<UPGXAudioSettings>();

	// 1. ChannelConfigs: Settings::ChannelTable > AssetRegistry (including subclasses)
	{
		RetainedChannelConfigs.Empty();
		CachedChannelConfigs.Empty();

		if (Settings && !Settings->ChannelTable.IsNull())
		{
			TMap<FGameplayTag, TObjectPtr<UPGXAudioChannelConfig>> TableMap;
			PGX::ResolveMultiConfig<FPGXAudioChannelRow, UPGXAudioChannelConfig>(
				Settings->ChannelTable,
				TableMap,
				TEXT("Audio"),
				[](const FPGXAudioChannelRow& Row) { return Row.ChannelTag; },
				[](const FPGXAudioChannelRow& Row) { return Row.ConfigRef; });

			for (const auto& Pair : TableMap)
			{
				if (IsValid(Pair.Value))
				{
					RetainedChannelConfigs.Add(Pair.Value);
					CachedChannelConfigs.Add(Pair.Value);
					if (IsValid(ActiveBackend))
					{
						ActiveBackend->RegisterOrUpdateChannelConfig(Pair.Value);
					}
				}
			}
		}

		if (RetainedChannelConfigs.IsEmpty())
		{
			TArray<FAssetData> FoundAssets;
			AssetRegistry.GetAssetsByClass(UPGXAudioChannelConfig::StaticClass()->GetClassPathName(), FoundAssets, /*bSearchSubClasses=*/true);
			FoundAssets.Sort([](const FAssetData& Lhs, const FAssetData& Rhs)
			{
				return Lhs.PackageName.ToString() < Rhs.PackageName.ToString();
			});
			for (const FAssetData& AssetData : FoundAssets)
			{
				if (UPGXAudioChannelConfig* Config = Cast<UPGXAudioChannelConfig>(AssetData.GetAsset()))
				{
					RetainedChannelConfigs.Add(Config);
					CachedChannelConfigs.Add(Config);
					if (IsValid(ActiveBackend))
					{
						ActiveBackend->RegisterOrUpdateChannelConfig(Config);
					}
				}
			}
		}

		PGX_LOG_INFO(LogPGXAudio, TEXT("CacheAudioAssets — Cached %d ChannelConfigs"), RetainedChannelConfigs.Num());
	}

	// 2. AudioProfiles: Settings::ProfileTable > AssetRegistry (including subclasses)
	{
		RetainedProfiles.Empty();
		CachedProfiles.Empty();

		if (Settings && !Settings->ProfileTable.IsNull())
		{
			TMap<FGameplayTag, TObjectPtr<UPGXAudioProfile>> TableMap;
			PGX::ResolveMultiConfig<FPGXAudioProfileRow, UPGXAudioProfile>(
				Settings->ProfileTable,
				TableMap,
				TEXT("Audio"),
				[](const FPGXAudioProfileRow& Row) { return Row.ProfileTag; },
				[](const FPGXAudioProfileRow& Row) { return Row.ProfileRef; });

			for (const auto& Pair : TableMap)
			{
				if (Pair.Key.IsValid() && IsValid(Pair.Value))
				{
					RetainedProfiles.Add(Pair.Key, Pair.Value);
					CachedProfiles.Add(Pair.Key, Pair.Value);
				}
			}
		}

		if (RetainedProfiles.IsEmpty())
		{
			TArray<FAssetData> FoundAssets;
			AssetRegistry.GetAssetsByClass(UPGXAudioProfile::StaticClass()->GetClassPathName(), FoundAssets, /*bSearchSubClasses=*/true);
			FoundAssets.Sort([](const FAssetData& Lhs, const FAssetData& Rhs)
			{
				return Lhs.PackageName.ToString() < Rhs.PackageName.ToString();
			});
			for (const FAssetData& AssetData : FoundAssets)
			{
				if (UPGXAudioProfile* Profile = Cast<UPGXAudioProfile>(AssetData.GetAsset()))
				{
					if (Profile->ProfileTag.IsValid())
					{
						if (RetainedProfiles.Contains(Profile->ProfileTag))
						{
							PGX_LOG_WARNING(LogPGXAudio, TEXT("CacheAudioAssets — Duplicate AudioProfile tag %s ignored for %s"),
								*Profile->ProfileTag.ToString(), *Profile->GetPathName());
							continue;
						}
						RetainedProfiles.Add(Profile->ProfileTag, Profile);
						CachedProfiles.Add(Profile->ProfileTag, Profile);
					}
				}
			}
		}

		PGX_LOG_INFO(LogPGXAudio, TEXT("CacheAudioAssets — Cached %d AudioProfiles"), RetainedProfiles.Num());
	}

	// 3. SoundDefinitions (AssetRegistry including subclasses)
	{
		RetainedSoundDefinitions.Empty();
		CachedSoundDefinitions.Empty();

		TArray<FAssetData> FoundAssets;
		AssetRegistry.GetAssetsByClass(UPGXSoundDefinition::StaticClass()->GetClassPathName(), FoundAssets, /*bSearchSubClasses=*/true);
		FoundAssets.Sort([](const FAssetData& Lhs, const FAssetData& Rhs)
		{
			return Lhs.PackageName.ToString() < Rhs.PackageName.ToString();
		});
		for (const FAssetData& AssetData : FoundAssets)
		{
			if (UPGXSoundDefinition* Def = Cast<UPGXSoundDefinition>(AssetData.GetAsset()))
			{
				if (Def->SoundTag.IsValid())
				{
					if (RetainedSoundDefinitions.Contains(Def->SoundTag))
					{
						PGX_LOG_WARNING(LogPGXAudio, TEXT("CacheAudioAssets — Duplicate SoundDefinition tag %s ignored for %s"),
							*Def->SoundTag.ToString(), *Def->GetPathName());
						continue;
					}
					RetainedSoundDefinitions.Add(Def->SoundTag, Def);
					CachedSoundDefinitions.Add(Def->SoundTag, Def);
				}
			}
		}
		PGX_LOG_INFO(LogPGXAudio, TEXT("CacheAudioAssets — Cached %d SoundDefinitions"), RetainedSoundDefinitions.Num());
	}
}

bool UPGXAudioSubsystem::CreateBackend(EPGXAudioBackendType RequestedType)
{
	const EPGXAudioBackendType ResolvedType = PGXAudioSubsystemInternal::ResolveConcreteBackendType(RequestedType);

	if (RequestedType == EPGXAudioBackendType::Auto && ResolvedType == EPGXAudioBackendType::Legacy)
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("CreateBackend — AudioModulation not available, using Legacy"));
	}

	UPGXAudioBackend* NewBackend = nullptr;
	if (ResolvedType == EPGXAudioBackendType::Modulation)
	{
		NewBackend = NewObject<UPGXAudioBackendModulation>(this);
	}
	else
	{
		NewBackend = NewObject<UPGXAudioBackendLegacy>(this);
	}

	if (!NewBackend->InitializeBackend(AudioConfig))
	{
		if (ResolvedType == EPGXAudioBackendType::Modulation)
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("CreateBackend — Modulation init failed, falling back to Legacy"));
			NewBackend = NewObject<UPGXAudioBackendLegacy>(this);
			if (!NewBackend->InitializeBackend(AudioConfig))
			{
				PGX_LOG_ERROR(LogPGXAudio, TEXT("CreateBackend — Legacy fallback also failed!"));
				return false;
			}
		}
		else
		{
			PGX_LOG_ERROR(LogPGXAudio, TEXT("CreateBackend — Legacy backend init failed!"));
			return false;
		}
	}

	ActiveBackend = NewBackend;
	PGX_LOG_INFO(LogPGXAudio, TEXT("CreateBackend — Active: %s"), *ActiveBackend->GetStatusText());
	return true;
}

int32 UPGXAudioSubsystem::GetResolvedMaxEventHistorySize() const
{
	const int32 ConfiguredMax = AudioConfig ? AudioConfig->MaxEventHistorySize : MaxEventHistory;
	return FMath::Clamp(ConfiguredMax, 0, 1000);
}

bool UPGXAudioSubsystem::ShouldRecordEventHistory() const
{
#if UE_BUILD_SHIPPING
	return AudioConfig && AudioConfig->bRecordEventHistoryInShipping;
#else
	return true;
#endif
}

bool UPGXAudioSubsystem::ShouldExposeEventHistory() const
{
#if UE_BUILD_SHIPPING
	return AudioConfig && AudioConfig->bExposeEventHistoryInShipping;
#else
	return true;
#endif
}

bool UPGXAudioSubsystem::AreConsoleMutationsAllowed() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return AudioConfig && AudioConfig->bAllowConsoleMutations;
#endif
}

void UPGXAudioSubsystem::ExecuteConsoleCommand(const FString& CommandName, const TArray<FString>& Args, UWorld* World)
{
	if (CommandName == TEXT("pgx.audio.backend"))
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Audio Backend ==="));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Type: %s"), *UEnum::GetValueAsString(GetActiveBackendType()));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Status: %s"), *GetBackendStatusText());
		PGX_LOG_INFO(LogPGXAudio, TEXT("Operational: %s"), ActiveBackend && ActiveBackend->IsOperational() ? TEXT("YES") : TEXT("NO"));
		return;
	}
	if (CommandName == TEXT("pgx.audio.channels"))
	{
		const TArray<FPGXAudioChannelSnapshot> Channels = GetAllChannelStates();
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Audio Channels (%d) ==="), Channels.Num());
		for (const FPGXAudioChannelSnapshot& Ch : Channels)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("  %s [%s]: %.0f%% %s (sounds: %d)"),
				*Ch.DisplayName, *Ch.ChannelTag.ToString(), Ch.Volume * 100.0f,
				Ch.bMuted ? TEXT("[MUTED]") : TEXT(""), Ch.ActiveSoundCount);
		}
		return;
	}
	if (CommandName == TEXT("pgx.audio.debug"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.debug — Mutation blocked by audio debug policy"));
			return;
		}
		if (Args.Num() >= 1)
		{
			bDebugOverlay = Args[0].Equals(TEXT("on"), ESearchCase::IgnoreCase);
		}
		else
		{
			bDebugOverlay = !bDebugOverlay;
		}
		PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.debug — Debug overlay: %s"), bDebugOverlay ? TEXT("ON") : TEXT("OFF"));
		return;
	}
	if (CommandName == TEXT("pgx.audio.device"))
	{
		UPGXAudioMixSubsystem* MixSub = FindMixSubsystem(World);
		if (!MixSub)
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.device — No active world for MixSubsystem"));
			return;
		}
		if (Args.Num() >= 1)
		{
			if (!AreConsoleMutationsAllowed())
			{
				PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.device — Mutation blocked by audio debug policy"));
				return;
			}
			const FString DeviceName = FString::Join(Args, TEXT(" "));
			const bool bOk = MixSub->SetAudioDevice(DeviceName);
			PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.device — Set to '%s': %s"), *DeviceName, bOk ? TEXT("OK") : TEXT("FAILED"));
		}
		else
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("=== Audio Device ==="));
			PGX_LOG_INFO(LogPGXAudio, TEXT("Current: %s"), *MixSub->GetCurrentAudioDevice());
			const TArray<FString> Devices = MixSub->GetAvailableAudioDevices();
			PGX_LOG_INFO(LogPGXAudio, TEXT("Available (%d):"), Devices.Num());
			for (const FString& D : Devices)
			{
				PGX_LOG_INFO(LogPGXAudio, TEXT("  - %s"), *D);
			}
		}
		return;
	}
	if (CommandName == TEXT("pgx.audio.dialogue"))
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Dialogue Manager ==="));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Playing: %s | Queue: %d"),
			IsDialoguePlaying() ? TEXT("YES") : TEXT("NO"), GetDialogueQueueCount());
		return;
	}
	if (CommandName == TEXT("pgx.audio.ducking"))
	{
		UPGXAudioMixSubsystem* MixSub = FindMixSubsystem(World);
		if (!MixSub)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("=== Ducking Rules === (no active world)"));
			return;
		}
		const TArray<FPGXDuckingRule> Rules = MixSub->GetActiveDuckingRules();
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Ducking Rules (%d) — Enabled: %s ==="),
			Rules.Num(), MixSub->IsDuckingEnabled() ? TEXT("YES") : TEXT("NO"));
		for (const FPGXDuckingRule& R : Rules)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("  %s: %s -> %s (duck: %.0f%%, attack: %.2fs, release: %.2fs)"),
				*R.RuleName.ToString(), *R.TriggerChannelTag.ToString(),
				*R.TargetChannelTag.ToString(), R.DuckVolume * 100.0f,
				R.AttackTime, R.ReleaseTime);
		}
		return;
	}
	if (CommandName == TEXT("pgx.audio.hdr"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.hdr — Mutation blocked by audio debug policy"));
			return;
		}
		UPGXAudioMixSubsystem* MixSub = FindMixSubsystem(World);
		if (!MixSub)
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.hdr — No active world for MixSubsystem"));
			return;
		}
		if (Args.Num() >= 1)
		{
			MixSub->SetHDRAudioEnabled(Args[0].Equals(TEXT("on"), ESearchCase::IgnoreCase));
		}
		else
		{
			MixSub->SetHDRAudioEnabled(!MixSub->IsHDRAudioEnabled());
		}
		PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.hdr — HDR Audio: %s"), MixSub->IsHDRAudioEnabled() ? TEXT("ON") : TEXT("OFF"));
		return;
	}
	if (CommandName == TEXT("pgx.audio.history"))
	{
		const TArray<FPGXAudioEventRecord> Events = GetEventHistory(20);
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Event History (%d) ==="), Events.Num());
		for (const FPGXAudioEventRecord& E : Events)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("  [%.1f] %s %s %s"),
				E.Timestamp, *E.EventTag.ToString(),
				E.SoundName.IsEmpty() ? TEXT("") : *E.SoundName,
				E.bSuccess ? TEXT("") : TEXT("[FAILED]"));
		}
		return;
	}
	if (CommandName == TEXT("pgx.audio.hrtf"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.hrtf — Mutation blocked by audio debug policy"));
			return;
		}
		UPGXAudioMixSubsystem* MixSub = FindMixSubsystem(World);
		if (!MixSub)
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.hrtf — No active world for MixSubsystem"));
			return;
		}
		if (Args.Num() >= 1)
		{
			MixSub->SetHRTFEnabled(Args[0].Equals(TEXT("on"), ESearchCase::IgnoreCase));
		}
		else
		{
			MixSub->SetHRTFEnabled(!MixSub->IsHRTFEnabled());
		}
		PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.hrtf — HRTF: %s"), MixSub->IsHRTFEnabled() ? TEXT("ON") : TEXT("OFF"));
		return;
	}
	if (CommandName == TEXT("pgx.audio.memory"))
	{
		const FPGXAudioMemoryInfo Mem = GetMemoryEstimate();
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Audio Memory ==="));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Loaded: %d | Est. Memory: %.1f MB"), Mem.LoadedSoundCount, Mem.EstimatedMemoryBytes / (1024.0 * 1024.0));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Pool: %d/%d | Peak Concurrent: %d"), Mem.PoolInUse, Mem.PoolAllocated, Mem.PeakConcurrent);
		return;
	}
	if (CommandName == TEXT("pgx.audio.mix"))
	{
		UPGXAudioMixSubsystem* MixSub = FindMixSubsystem(World);
		if (!MixSub)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("=== Mix Layers === (no active world)"));
			return;
		}
		const TArray<FPGXMixLayerState> Layers = MixSub->GetAllMixLayerStates();
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Mix Layers (%d) ==="), Layers.Num());
		for (const FPGXMixLayerState& L : Layers)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("  %s: %s (%d channels) %s"),
				*UEnum::GetValueAsString(L.Layer),
				L.bActive ? TEXT("ACTIVE") : TEXT("inactive"),
				L.ChannelValues.Num(),
				L.SourceConfigName.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("[%s]"), *L.SourceConfigName));
		}
		return;
	}
	if (CommandName == TEXT("pgx.audio.music"))
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Music Manager ==="));
		PGX_LOG_INFO(LogPGXAudio, TEXT("State: %s"), *UEnum::GetValueAsString(GetMusicPlaybackState()));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Track: %s"), *GetCurrentTrackName());
		PGX_LOG_INFO(LogPGXAudio, TEXT("Music State Tag: %s"), *GetMusicState().ToString());
		return;
	}
	if (CommandName == TEXT("pgx.audio.mute"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.mute — Mutation blocked by audio debug policy"));
			return;
		}
		if (Args.Num() < 1)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("Usage: pgx.audio.mute <channel_tag|all>"));
			return;
		}
		if (Args[0].Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			SetMuteAll(!IsMuteAll());
			PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.mute — Global mute: %s"), IsMuteAll() ? TEXT("ON") : TEXT("OFF"));
		}
		else
		{
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
			if (!Tag.IsValid())
			{
				PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.mute — Invalid tag: %s"), *Args[0]);
				return;
			}
			const bool bNewMute = !IsChannelMuted(Tag);
			SetChannelMuted(Tag, bNewMute);
			PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.mute — %s: %s"), *Tag.ToString(), bNewMute ? TEXT("MUTED") : TEXT("UNMUTED"));
		}
		return;
	}
	if (CommandName == TEXT("pgx.audio.play"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.play — Mutation blocked by audio debug policy"));
			return;
		}
		if (Args.Num() < 1)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("Usage: pgx.audio.play <sound_definition_tag>"));
			return;
		}
		const FGameplayTag SoundTag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!SoundTag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.play — Invalid tag: %s"), *Args[0]);
			return;
		}

		const UPGXSoundDefinition* Def = FindDefinitionByTag(SoundTag);
		if (!Def)
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.play — No cached SoundDefinition found with tag: %s"), *SoundTag.ToString());
			return;
		}

		FPGXAudioPlayParams Params;
		Params.ChannelTag = Def->DefaultChannelTag;
		Params.ProfileTag = Def->DefaultProfileTag;
		FPGXSoundHandle H = PlayResolved(Def, Params);
		PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.play — Resolved %s -> Handle %d"), *SoundTag.ToString(), H.Id);
		return;
	}
	if (CommandName == TEXT("pgx.audio.playing"))
	{
		const TArray<FPGXActiveSoundInfo> Sounds = GetActiveSounds();
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Active Sounds (%d) ==="), Sounds.Num());
		for (const FPGXActiveSoundInfo& S : Sounds)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("  [%d] %s (ch: %s, age: %.1fs, 3D: %s, pri: %d)"),
				S.Handle.Id, *S.SoundName, *S.ChannelTag.ToString(), S.Age,
				S.bIs3D ? TEXT("Y") : TEXT("N"), S.Priority);
		}
		return;
	}
	if (CommandName == TEXT("pgx.audio.pool"))
	{
		const FPGXSoundPoolStats Stats = GetPoolStatistics();
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== Sound Pool ==="));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Capacity: %d | InUse: %d | Available: %d"), Stats.TotalCapacity, Stats.InUse, Stats.Available);
		PGX_LOG_INFO(LogPGXAudio, TEXT("Peak: %d | Misses: %d | Growths: %d"), Stats.PeakUsage, Stats.MissCount, Stats.GrowthEvents);
		return;
	}
	if (CommandName == TEXT("pgx.audio.set"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.set — Mutation blocked by audio debug policy"));
			return;
		}
		if (Args.Num() < 2)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("Usage: pgx.audio.set <channel_tag> <volume 0.0-1.0>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.set — Invalid tag: %s"), *Args[0]);
			return;
		}
		if (!FCString::IsNumeric(*Args[1]))
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.set — Invalid numeric volume: %s"), *Args[1]);
			return;
		}
		const float Vol = FCString::Atof(*Args[1]);
		if (!FMath::IsFinite(Vol))
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.set — Non-finite volume rejected: %s"), *Args[1]);
			return;
		}
		SetChannelVolume(Tag, Vol);
		PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.set — %s = %.0f%%"), *Tag.ToString(), FMath::Clamp(Vol, 0.0f, 1.0f) * 100.0f);
		return;
	}
	if (CommandName == TEXT("pgx.audio.status"))
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("=== PGX Audio Status ==="));
		PGX_LOG_INFO(LogPGXAudio, TEXT("State: %s"), *UEnum::GetValueAsString(AudioState));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Backend: %s"), *GetBackendStatusText());
		PGX_LOG_INFO(LogPGXAudio, TEXT("Active Sounds: %d"), GetActiveSoundCount());
		PGX_LOG_INFO(LogPGXAudio, TEXT("Global Mute: %s"), bGlobalMute ? TEXT("ON") : TEXT("OFF"));
		PGX_LOG_INFO(LogPGXAudio, TEXT("Music: %s (%s)"), *UEnum::GetValueAsString(GetMusicPlaybackState()), *GetCurrentTrackName());
		PGX_LOG_INFO(LogPGXAudio, TEXT("Dialogue Playing: %s (Queue: %d)"), IsDialoguePlaying() ? TEXT("YES") : TEXT("NO"), GetDialogueQueueCount());
		return;
	}
	if (CommandName == TEXT("pgx.audio.stop"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.stop — Mutation blocked by audio debug policy"));
			return;
		}
		StopAllSounds(0.5f);
		PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.stop — All sounds stopped"));
		return;
	}
	if (CommandName == TEXT("pgx.audio.switch"))
	{
		if (!AreConsoleMutationsAllowed())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.switch — Mutation blocked by audio debug policy"));
			return;
		}
		if (Args.Num() < 1)
		{
			PGX_LOG_INFO(LogPGXAudio, TEXT("Usage: pgx.audio.switch <Legacy|Modulation>"));
			return;
		}
		EPGXAudioBackendType Target;
		if (Args[0].Equals(TEXT("Legacy"), ESearchCase::IgnoreCase))
		{
			Target = EPGXAudioBackendType::Legacy;
		}
		else if (Args[0].Equals(TEXT("Modulation"), ESearchCase::IgnoreCase))
		{
			Target = EPGXAudioBackendType::Modulation;
		}
		else
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("pgx.audio.switch — Unknown type: %s (use Legacy or Modulation)"), *Args[0]);
			return;
		}
		const FPGXAudioBackendSwitchResult Result = SwitchBackendDetailed(Target);
		PGX_LOG_INFO(LogPGXAudio, TEXT("pgx.audio.switch — %s (%s)"),
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAILED"), *Result.Message);
		return;
	}
}

void UPGXAudioSubsystem::RecordEvent(const FGameplayTag& EventTag, const FString& SoundName,
	const FGameplayTag& ChannelTag, const FGameplayTag& ProfileTag,
	bool bSuccess, float Duration)
{
	if (!ShouldRecordEventHistory())
	{
		return;
	}

	const int32 ResolvedMaxHistory = GetResolvedMaxEventHistorySize();
	if (ResolvedMaxHistory <= 0)
	{
		return;
	}

	FPGXAudioEventRecord Record;
	Record.Timestamp = FPlatformTime::Seconds();
	Record.EventTag = EventTag;
	Record.SoundName = SoundName;
	Record.ChannelTag = ChannelTag;
	Record.ProfileTag = ProfileTag;
	Record.bSuccess = bSuccess;
	Record.Duration = (FMath::IsFinite(Duration) && Duration > 0.0f) ? Duration : 0.0f;

	while (EventHistory.Num() >= ResolvedMaxHistory)
	{
		EventHistory.RemoveAt(0, 1, EAllowShrinking::No);
	}
	EventHistory.Add(MoveTemp(Record));
}

int32 UPGXAudioSubsystem::GenerateHandleId()
{
	return NextHandleId++;
}

const UPGXAudioChannelConfig* UPGXAudioSubsystem::FindChannelConfig(const FGameplayTag& ChannelTag) const
{
	if (!ChannelTag.IsValid())
	{
		return nullptr;
	}
	for (const TObjectPtr<UPGXAudioChannelConfig>& ChannelCfg : RetainedChannelConfigs)
	{
		if (IsValid(ChannelCfg) && ChannelCfg->ChannelTag == ChannelTag)
		{
			return ChannelCfg.Get();
		}
	}
	return nullptr;
}

const UPGXAudioProfile* UPGXAudioSubsystem::FindAudioProfile(const FGameplayTag& ProfileTag) const
{
	if (!ProfileTag.IsValid())
	{
		return nullptr;
	}

	if (const TObjectPtr<UPGXAudioProfile>* Found = RetainedProfiles.Find(ProfileTag))
	{
		if (IsValid(*Found))
		{
			return Found->Get();
		}
	}
	return nullptr;
}

const UPGXSoundDefinition* UPGXAudioSubsystem::FindDefinitionByTag(const FGameplayTag& SoundTag) const
{
	if (!SoundTag.IsValid())
	{
		return nullptr;
	}

	if (const TObjectPtr<UPGXSoundDefinition>* Found = RetainedSoundDefinitions.Find(SoundTag))
	{
		if (IsValid(*Found))
		{
			return Found->Get();
		}
	}
	return nullptr;
}

// EN: IPGXTaggedRegistry facade — filters strictly to live valid entries
// ES: Fachada IPGXTaggedRegistry — filtra estrictamente entradas vivas validas
bool UPGXAudioSubsystem::HasEntryByTag(FGameplayTag Tag) const
{
	if (!Tag.IsValid())
	{
		return false;
	}
	if (const TObjectPtr<UPGXAudioProfile>* Found = RetainedProfiles.Find(Tag))
	{
		return IsValid(*Found);
	}
	return false;
}

int32 UPGXAudioSubsystem::GetCount() const
{
	int32 ValidCount = 0;
	for (const auto& Pair : RetainedProfiles)
	{
		if (Pair.Key.IsValid() && IsValid(Pair.Value))
		{
			++ValidCount;
		}
	}
	return ValidCount;
}

void UPGXAudioSubsystem::GetSnapshot(TArray<FGameplayTag>& OutTags) const
{
	OutTags.Reset();
	for (const auto& Pair : RetainedProfiles)
	{
		if (Pair.Key.IsValid() && IsValid(Pair.Value))
		{
			OutTags.Add(Pair.Key);
		}
	}
}

// ============================================================================
// EN: Test injection API (editor / automation)
// ES: API de inyeccion de test (editor / automatizacion)
// ============================================================================

#if WITH_EDITOR || WITH_DEV_AUTOMATION_TESTS
void UPGXAudioSubsystem::InjectTestChannelConfig(const UPGXAudioChannelConfig* Config)
{
	if (!IsValid(Config))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("[TestHarness] InjectTestChannelConfig — invalid Config"));
		return;
	}

	RetainedChannelConfigs.AddUnique(const_cast<UPGXAudioChannelConfig*>(Config));
	CachedChannelConfigs.AddUnique(Config);
	if (IsValid(ActiveBackend))
	{
		ActiveBackend->RegisterOrUpdateChannelConfig(Config);
	}
	PGX_LOG_INFO(LogPGXAudio, TEXT("[TestHarness] Injected test ChannelConfig: %s"), *Config->GetName());
}

void UPGXAudioSubsystem::ClearTestChannelConfigs()
{
	const int32 Before = RetainedChannelConfigs.Num();
	RetainedChannelConfigs.RemoveAll([](const TObjectPtr<UPGXAudioChannelConfig>& Cfg)
	{
		return !IsValid(Cfg) || Cfg->HasAnyFlags(RF_Transient);
	});
	CachedChannelConfigs.RemoveAll([](const TWeakObjectPtr<const UPGXAudioChannelConfig>& WeakCfg)
	{
		const UObject* Obj = WeakCfg.Get();
		return !IsValid(Obj) || Obj->HasAnyFlags(RF_Transient);
	});
	PGX_LOG_INFO(LogPGXAudio, TEXT("[TestHarness] ClearTestChannelConfigs — removed %d transient configs"),
		Before - RetainedChannelConfigs.Num());
}

void UPGXAudioSubsystem::InjectTestAudioConfig(const UPGXAudioConfig* Config)
{
	if (!IsValid(Config))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("[TestHarness] InjectTestAudioConfig — invalid config"));
		return;
	}
	AudioConfig = Config;
	PGX_LOG_INFO(LogPGXAudio, TEXT("[TestHarness] Injected test AudioConfig: %s"), *Config->GetName());
}

void UPGXAudioSubsystem::ClearTestAudioConfig()
{
	if (IsValid(AudioConfig) && AudioConfig->HasAnyFlags(RF_Transient))
	{
		PGX_LOG_INFO(LogPGXAudio, TEXT("[TestHarness] ClearTestAudioConfig — removed transient config"));
		AudioConfig = nullptr;
	}
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
void UPGXAudioSubsystem::InjectTestSoundDefinition(const UPGXSoundDefinition* Definition)
{
	if (!IsValid(Definition) || !Definition->SoundTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("[TestHarness] InjectTestSoundDefinition — invalid definition"));
		return;
	}

	if (RetainedSoundDefinitions.Contains(Definition->SoundTag))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("[TestHarness] InjectTestSoundDefinition — duplicate tag ignored: %s"),
			*Definition->SoundTag.ToString());
		return;
	}

	RetainedSoundDefinitions.Add(Definition->SoundTag, const_cast<UPGXSoundDefinition*>(Definition));
	CachedSoundDefinitions.Add(Definition->SoundTag, Definition);
	PGX_LOG_INFO(LogPGXAudio, TEXT("[TestHarness] Injected test SoundDefinition: %s"), *Definition->GetName());
}

void UPGXAudioSubsystem::ClearTestSoundDefinitions()
{
	const int32 Before = RetainedSoundDefinitions.Num();
	for (auto It = RetainedSoundDefinitions.CreateIterator(); It; ++It)
	{
		if (!IsValid(It.Value()) || It.Value()->HasAnyFlags(RF_Transient))
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = CachedSoundDefinitions.CreateIterator(); It; ++It)
	{
		const UObject* Obj = It.Value().Get();
		if (!IsValid(Obj) || Obj->HasAnyFlags(RF_Transient))
		{
			It.RemoveCurrent();
		}
	}
	PGX_LOG_INFO(LogPGXAudio, TEXT("[TestHarness] ClearTestSoundDefinitions — removed %d transient definitions"),
		Before - RetainedSoundDefinitions.Num());
}

void UPGXAudioSubsystem::ClearEventHistoryForTesting()
{
	EventHistory.Empty();
}

void UPGXAudioSubsystem::RecordEventForTesting(const FGameplayTag& EventTag, const FString& SoundName,
	const FGameplayTag& ChannelTag, const FGameplayTag& ProfileTag, bool bSuccess, float Duration)
{
	RecordEvent(EventTag, SoundName, ChannelTag, ProfileTag, bSuccess, Duration);
}

bool UPGXAudioSubsystem::AreConsoleMutationsAllowedForTesting() const
{
	return AreConsoleMutationsAllowed();
}

bool UPGXAudioSubsystem::ShouldRecordEventHistoryForTesting() const
{
	return ShouldRecordEventHistory();
}

bool UPGXAudioSubsystem::ShouldExposeEventHistoryForTesting() const
{
	return ShouldExposeEventHistory();
}

int32 UPGXAudioSubsystem::GetResolvedMaxEventHistorySizeForTesting() const
{
	return GetResolvedMaxEventHistorySize();
}

void UPGXAudioSubsystem::SetActiveBackendForTesting(UPGXAudioBackend* Backend)
{
	ActiveBackend = Backend;
}

void UPGXAudioSubsystem::ForceNextSwitchActiveBackendTypeForTesting(EPGXAudioBackendType ForcedType)
{
	ForcedNextSwitchResultActiveBackendForTesting = ForcedType;
	bForceNextSwitchResultActiveBackendForTesting = true;
}
#endif

// ============================================================================
// Profile Integration
// ============================================================================

void UPGXAudioSubsystem::ApplyProfileConstraints(const FPGXResolvedProfile& Profile)
{
	int32 ResolvedMem = Profile.Budgets.AudioMemory_MB;
	int32 ResolvedMaxConc = 0;
	int32 ResolvedPoolMax = 0;

	if (const UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(
		GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const auto& B = PlatformCfg->AudioBudgets;
			if (B.AudioMemory_MB > 0)
			{
				ResolvedMem = (ResolvedMem > 0) ? FMath::Min(ResolvedMem, B.AudioMemory_MB) : B.AudioMemory_MB;
			}
			ResolvedMaxConc = B.MaxConcurrentSounds;
			ResolvedPoolMax = B.SoundPoolMaxSize;
		}
	}

	EnforcedAudioMemory_MB = FMath::Max(0, ResolvedMem);
	EnforcedMaxConcurrentSounds = FMath::Max(0, ResolvedMaxConc);
	EnforcedSoundPoolMaxSize = FMath::Max(0, ResolvedPoolMax);

	if (IsValid(SoundPool) && EnforcedSoundPoolMaxSize > 0)
	{
		SoundPool->EnforceMaxCapacity(EnforcedSoundPoolMaxSize);
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("[AudioSubsystem] Profile constraints enforced — AudioMem=%dMB, MaxConcurrent=%d, PoolMax=%d"),
		EnforcedAudioMemory_MB, EnforcedMaxConcurrentSounds, EnforcedSoundPoolMaxSize);
}

void UPGXAudioSubsystem::HandleProfileChanged(const FPGXResolvedProfile& /*OldProfile*/, const FPGXResolvedProfile& NewProfile)
{
	ApplyProfileConstraints(NewProfile);
}

UPGXAudioMixSubsystem* UPGXAudioSubsystem::FindMixSubsystem(UWorld* PreferredWorld) const
{
	if (IsValid(PreferredWorld))
	{
		if (UPGXAudioMixSubsystem* PreferredMix = PreferredWorld->GetSubsystem<UPGXAudioMixSubsystem>())
		{
			return PreferredMix;
		}
	}

	if (const UGameInstance* GI = GetGameInstance())
	{
		if (UWorld* OwnWorld = GI->GetWorld())
		{
			if (UPGXAudioMixSubsystem* OwnMix = OwnWorld->GetSubsystem<UPGXAudioMixSubsystem>())
			{
				return OwnMix;
			}
		}
	}

	if (!GEngine)
	{
		return nullptr;
	}

	const TIndirectArray<FWorldContext>& WorldContexts = GEngine->GetWorldContexts();
	for (const FWorldContext& Context : WorldContexts)
	{
		if (Context.World() && (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE))
		{
			if (UPGXAudioMixSubsystem* MixSub = Context.World()->GetSubsystem<UPGXAudioMixSubsystem>())
			{
				return MixSub;
			}
		}
	}

	return nullptr;
}

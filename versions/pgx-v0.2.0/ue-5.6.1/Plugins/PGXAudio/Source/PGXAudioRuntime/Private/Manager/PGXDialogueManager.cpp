// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Manager/PGXDialogueManager.h"
#include "PGXAudioSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXAudioLog.h"
#include "Tags/PGXAudioTags.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"

void UPGXDialogueManager::Initialize(UPGXAudioSubsystem* InOwner)
{
	OwnerSubsystem = InOwner;
	bIsPlaying = false;
	PlaybackGeneration = 0;
	ActiveDialogueHandle = FPGXSoundHandle::Invalid();
	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXDialogueManager::Initialize — Dialogue manager ready"));
}

void UPGXDialogueManager::Deinitialize()
{
	StopDialogue(0.0f);
	ClearDialogueQueue();

	for (UAudioComponent* FadeComp : FadingOutComponents)
	{
		if (IsValid(FadeComp))
		{
			FadeComp->OnAudioFinishedNative.RemoveAll(this);
			FadeComp->Stop();
			FadeComp->DestroyComponent();
		}
	}
	FadingOutComponents.Empty();

	if (IsValid(DialogueAudioComponent))
	{
		DialogueAudioComponent->OnAudioFinished.RemoveAll(this);
		DialogueAudioComponent->Stop();
		DialogueAudioComponent->DestroyComponent();
		DialogueAudioComponent = nullptr;
	}

	ActiveDialogueHandle = FPGXSoundHandle::Invalid();
	OwnerSubsystem = nullptr;
	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXDialogueManager::Deinitialize — Dialogue manager shutdown"));
}

void UPGXDialogueManager::SyncRetainedQueue()
{
	RetainedQueuedSounds.Reset(DialogueQueue.Num());
	for (const FDialogueEntry& Entry : DialogueQueue)
	{
		if (USoundBase* Snd = Entry.Sound.Get())
		{
			RetainedQueuedSounds.Add(Snd);
		}
	}
}

bool UPGXDialogueManager::QueueDialogue(USoundBase* Sound, const FText& SubtitleText, float Duration,
	FGameplayTag SpeakerTag, FGameplayTag PriorityTag, EPGXDialogueInterruptPolicy Policy)
{
	if (!IsValid(Sound))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("QueueDialogue — Null sound asset"));
		return false;
	}

	if (IsRunningDedicatedServer())
	{
		return false;
	}

	const float SafeDuration = (FMath::IsFinite(Duration) && Duration > 0.0f) ? Duration : 0.0f;

	FDialogueEntry Entry;
	Entry.Sound = Sound;
	Entry.SubtitleText = SubtitleText;
	Entry.Duration = SafeDuration;
	Entry.SpeakerTag = SpeakerTag;
	Entry.PriorityTag = PriorityTag;
	Entry.Policy = Policy;

	if (bIsPlaying)
	{
		switch (Policy)
		{
		case EPGXDialogueInterruptPolicy::CanInterrupt:
			{
				PGX_LOG_INFO(LogPGXAudio, TEXT("QueueDialogue — Interrupting current dialogue for: %s"), *Sound->GetName());
				if (IsValid(OwnerSubsystem))
				{
					OwnerSubsystem->RecordExternalAudioEvent(
						TAG_PGX_Audio_Event_DialogueInterrupted,
						Sound->GetName(),
						TAG_PGX_Audio_Channel_Dialogue,
						TAG_PGX_Audio_Profile_Default,
						true,
						SafeDuration);
				}
				StopDialogue(0.1f);
				DialogueQueue.Insert(Entry, 0);
				SyncRetainedQueue();
				PlayNextInQueue();
				return bIsPlaying || !DialogueQueue.IsEmpty();
			}

		case EPGXDialogueInterruptPolicy::QueueBehind:
			{
				const int32 NewPriority = GetPriorityValue(PriorityTag);
				int32 InsertIdx = DialogueQueue.Num();
				for (int32 i = 0; i < DialogueQueue.Num(); ++i)
				{
					if (GetPriorityValue(DialogueQueue[i].PriorityTag) < NewPriority)
					{
						InsertIdx = i;
						break;
					}
				}
				DialogueQueue.Insert(Entry, InsertIdx);
				SyncRetainedQueue();
				PGX_LOG_INFO(LogPGXAudio, TEXT("QueueDialogue — Queued: %s (position %d)"), *Sound->GetName(), InsertIdx);
				return true;
			}

		case EPGXDialogueInterruptPolicy::DropIfPlaying:
			{
				PGX_LOG_INFO(LogPGXAudio, TEXT("QueueDialogue — Dropped (already playing): %s"), *Sound->GetName());
				return false;
			}
		}
	}
	else
	{
		DialogueQueue.Insert(Entry, 0);
		SyncRetainedQueue();
		PlayNextInQueue();
		return bIsPlaying || !DialogueQueue.IsEmpty();
	}

	return false;
}

void UPGXDialogueManager::StopDialogue(float FadeOutDuration)
{
	const float SafeFade = (FMath::IsFinite(FadeOutDuration) && FadeOutDuration > 0.0f) ? FadeOutDuration : 0.0f;
	PlaybackGeneration++;

	if (ActiveDialogueHandle.IsValid() && IsValid(OwnerSubsystem))
	{
		OwnerSubsystem->NotifyExternalSoundStopped(ActiveDialogueHandle, EPGXSoundStopReason::Explicit);
	}
	ActiveDialogueHandle = FPGXSoundHandle::Invalid();

	if (IsValid(DialogueAudioComponent))
	{
		DialogueAudioComponent->OnAudioFinished.RemoveAll(this);

		if (SafeFade > 0.0f && DialogueAudioComponent->IsPlaying())
		{
			UAudioComponent* FadingComp = DialogueAudioComponent;
			DialogueAudioComponent = nullptr;
			FadingOutComponents.Add(FadingComp);
			FadingComp->OnAudioFinishedNative.AddUObject(this, &UPGXDialogueManager::OnFadingOutComponentFinished);
			FadingComp->FadeOut(SafeFade, 0.0f);
		}
		else
		{
			DialogueAudioComponent->Stop();
			DialogueAudioComponent->DestroyComponent();
			DialogueAudioComponent = nullptr;
		}
	}
	bIsPlaying = false;
}

void UPGXDialogueManager::OnFadingOutComponentFinished(UAudioComponent* FinishedComp)
{
	if (IsValid(FinishedComp))
	{
		FinishedComp->OnAudioFinishedNative.RemoveAll(this);
		FadingOutComponents.Remove(FinishedComp);
		FinishedComp->DestroyComponent();
	}
	else
	{
		FadingOutComponents.RemoveAll([](const TObjectPtr<UAudioComponent>& Ptr) { return !IsValid(Ptr); });
	}
}

void UPGXDialogueManager::ClearDialogueQueue()
{
	DialogueQueue.Empty();
	RetainedQueuedSounds.Empty();
	PGX_LOG_INFO(LogPGXAudio, TEXT("ClearDialogueQueue — Queue cleared"));
}

void UPGXDialogueManager::PlayNextInQueue()
{
	while (!DialogueQueue.IsEmpty())
	{
		// Skip GC'd / invalid sounds iteratively
		if (!DialogueQueue[0].Sound.IsValid())
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("PlayNextInQueue — Sound was invalid/collected, skipping"));
			DialogueQueue.RemoveAt(0);
			SyncRetainedQueue();
			continue;
		}

		// Validate world BEFORE popping so lines are not silently lost during map transitions
		UWorld* World = nullptr;
		if (IsValid(OwnerSubsystem))
		{
			if (const UGameInstance* GI = OwnerSubsystem->GetGameInstance())
			{
				World = GI->GetWorld();
			}
		}

		if (!IsValid(World) || World->GetNetMode() == NM_DedicatedServer)
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("PlayNextInQueue — No valid world context; keeping entry queued"));
			bIsPlaying = false;
			return;
		}

		FDialogueEntry Entry = DialogueQueue[0];
		DialogueQueue.RemoveAt(0);
		SyncRetainedQueue();

		USoundBase* Sound = Entry.Sound.Get();
		if (!IsValid(Sound))
		{
			continue;
		}

		if (IsValid(DialogueAudioComponent))
		{
			DialogueAudioComponent->OnAudioFinished.RemoveAll(this);
			DialogueAudioComponent->Stop();
			DialogueAudioComponent->DestroyComponent();
			DialogueAudioComponent = nullptr;
		}

		UAudioComponent* SpawnedComp = nullptr;
		if (FApp::CanEverRenderAudio() && World->GetAudioDeviceRaw())
		{
			SpawnedComp = UGameplayStatics::SpawnSound2D(World, Sound, 1.0f, 1.0f, 0.0f, nullptr, false, false);
		}
		else
		{
			// Headless / -nosound: allocate dormant AudioComponent so queue/subtitle/stop contracts still operate deterministically
			SpawnedComp = NewObject<UAudioComponent>(World, NAME_None, RF_Transient);
			if (IsValid(SpawnedComp))
			{
				SpawnedComp->bAutoActivate = false;
				SpawnedComp->bAutoDestroy = false;
				SpawnedComp->SetSound(Sound);
				SpawnedComp->RegisterComponentWithWorld(World);
			}
		}

		if (!IsValid(SpawnedComp))
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("PlayNextInQueue — Failed to create dialogue audio component"));
			bIsPlaying = false;
			return;
		}

		DialogueAudioComponent = SpawnedComp;
		bIsPlaying = true;
		CurrentSpeakerTag = Entry.SpeakerTag;
		DialogueAudioComponent->OnAudioFinished.AddUniqueDynamic(this, &UPGXDialogueManager::OnDialogueFinished);

		const float SoundDuration = FMath::Max(0.0f, Sound->GetDuration());
		const float ResolvedDuration = (Entry.Duration > 0.0f && FMath::IsFinite(Entry.Duration))
			? Entry.Duration
			: SoundDuration;

		if (IsValid(OwnerSubsystem))
		{
			ActiveDialogueHandle = OwnerSubsystem->AllocateExternalSoundHandle(
				TAG_PGX_Audio_Channel_Dialogue, TAG_PGX_Audio_Profile_Default, ResolvedDuration, Sound->GetName());

			OwnerSubsystem->RecordExternalAudioEvent(
				TAG_PGX_Audio_Event_DialoguePlayed,
				Sound->GetName(),
				TAG_PGX_Audio_Channel_Dialogue,
				TAG_PGX_Audio_Profile_Default,
				true,
				ResolvedDuration);

			const uint32 PreBroadcastGen = ++PlaybackGeneration;
			const FPGXSoundHandle BroadcastHandle = ActiveDialogueHandle;

			OwnerSubsystem->OnDialogueSubtitle.Broadcast(Entry.SubtitleText, ResolvedDuration, Entry.SpeakerTag);
			if (PlaybackGeneration != PreBroadcastGen || !bIsPlaying)
			{
				return;
			}
			OwnerSubsystem->OnDialogueSubtitleNative.Broadcast(Entry.SubtitleText, ResolvedDuration, Entry.SpeakerTag);
			if (PlaybackGeneration != PreBroadcastGen || !bIsPlaying)
			{
				return;
			}
			OwnerSubsystem->OnSoundPlayed.Broadcast(BroadcastHandle, TAG_PGX_Audio_Profile_Default);
			if (PlaybackGeneration != PreBroadcastGen || !bIsPlaying)
			{
				return;
			}
			OwnerSubsystem->OnSoundPlayedNative.Broadcast(BroadcastHandle, TAG_PGX_Audio_Profile_Default);
		}

		PGX_LOG_INFO(LogPGXAudio, TEXT("PlayNextInQueue — Playing dialogue: %s (Speaker: %s, Dur: %.2fs)"),
			*Sound->GetName(), *Entry.SpeakerTag.ToString(), ResolvedDuration);
		return;
	}

	bIsPlaying = false;
}

void UPGXDialogueManager::OnDialogueFinished()
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("OnDialogueFinished — Dialogue completed"));

	if (ActiveDialogueHandle.IsValid() && IsValid(OwnerSubsystem))
	{
		OwnerSubsystem->NotifyExternalSoundStopped(ActiveDialogueHandle, EPGXSoundStopReason::FadeComplete);
	}
	ActiveDialogueHandle = FPGXSoundHandle::Invalid();

	if (IsValid(DialogueAudioComponent))
	{
		DialogueAudioComponent->OnAudioFinished.RemoveAll(this);
		DialogueAudioComponent->DestroyComponent();
		DialogueAudioComponent = nullptr;
	}

	bIsPlaying = false;

	if (IsValid(OwnerSubsystem))
	{
		PlayNextInQueue();
	}
}

int32 UPGXDialogueManager::GetPriorityValue(const FGameplayTag& PriorityTag) const
{
	if (PriorityTag == TAG_PGX_Audio_Dialogue_Priority_Critical) return 3;
	if (PriorityTag == TAG_PGX_Audio_Dialogue_Priority_High)     return 2;
	if (PriorityTag == TAG_PGX_Audio_Dialogue_Priority_Normal)   return 1;
	if (PriorityTag == TAG_PGX_Audio_Dialogue_Priority_Low)      return 0;
	return 1;
}

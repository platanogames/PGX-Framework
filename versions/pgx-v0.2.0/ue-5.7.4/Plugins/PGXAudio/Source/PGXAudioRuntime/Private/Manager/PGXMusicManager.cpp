// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Manager/PGXMusicManager.h"
#include "PGXAudioSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXAudioLog.h"
#include "PGXAudioConfig.h"
#include "Data/PGXMusicPlaylist.h"
#include "Tags/PGXAudioTags.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"

void UPGXMusicManager::Initialize(UPGXAudioSubsystem* InOwner)
{
	OwnerSubsystem = InOwner;
	CurrentState = EPGXMusicState::Idle;
	CurrentPlaylistIndex = -1;
	ShuffledIndices.Empty();
	ActiveMusicStateTag = FGameplayTag();
	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXMusicManager::Initialize — Music manager ready"));
}

void UPGXMusicManager::Deinitialize()
{
	auto CleanupComponent = [this](TObjectPtr<UAudioComponent>& CompPtr)
	{
		if (IsValid(CompPtr))
		{
			CompPtr->OnAudioFinished.RemoveAll(this);
			CompPtr->OnAudioFinishedNative.RemoveAll(this);
			CompPtr->Stop();
			CompPtr->DestroyComponent();
		}
		CompPtr = nullptr;
	};

	CleanupComponent(CurrentComponent);
	CleanupComponent(CrossfadeComponent);
	CleanupComponent(StoppingComponent);

	ActivePlaylist.Reset();
	RetainedActivePlaylist = nullptr;
	ShuffledIndices.Empty();
	CurrentPlaylistIndex = -1;
	ActiveMusicStateTag = FGameplayTag();
	CurrentState = EPGXMusicState::Idle;
	OwnerSubsystem = nullptr;

	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXMusicManager::Deinitialize — Music manager shutdown"));
}

void UPGXMusicManager::PlayMusic(USoundBase* Music, float FadeInDuration)
{
	if (!IsValid(Music))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlayMusic — Null music asset"));
		return;
	}

	const float SafeFadeIn = (FMath::IsFinite(FadeInDuration) && FadeInDuration > 0.0f) ? FadeInDuration : 0.0f;

	UAudioComponent* NewComp = CreateMusicComponent(Music);
	if (!IsValid(NewComp))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlayMusic — Failed to create audio component"));
		return;
	}

	if (IsValid(CrossfadeComponent))
	{
		CrossfadeComponent->OnAudioFinished.RemoveAll(this);
		CrossfadeComponent->Stop();
		CrossfadeComponent->DestroyComponent();
		CrossfadeComponent = nullptr;
	}

	if (IsValid(CurrentComponent))
	{
		CurrentComponent->OnAudioFinished.RemoveAll(this);
		CurrentComponent->Stop();
		CurrentComponent->DestroyComponent();
		CurrentComponent = nullptr;
	}

	CurrentComponent = NewComp;
	CurrentComponent->OnAudioFinished.AddUniqueDynamic(this, &UPGXMusicManager::OnTrackFinished);

	if (SafeFadeIn > 0.0f)
	{
		CurrentComponent->FadeIn(SafeFadeIn);
	}
	else
	{
		CurrentComponent->Play();
	}

	SetState(EPGXMusicState::Playing);
	PGX_LOG_INFO(LogPGXAudio, TEXT("PlayMusic — Playing: %s (fade: %.1fs)"), *Music->GetName(), SafeFadeIn);
}

void UPGXMusicManager::StopMusic(float FadeOutDuration)
{
	const float SafeFadeOut = (FMath::IsFinite(FadeOutDuration) && FadeOutDuration > 0.0f) ? FadeOutDuration : 0.0f;

	if (IsValid(CrossfadeComponent))
	{
		CrossfadeComponent->OnAudioFinished.RemoveAll(this);
		CrossfadeComponent->Stop();
		CrossfadeComponent->DestroyComponent();
		CrossfadeComponent = nullptr;
	}

	ActivePlaylist.Reset();
	RetainedActivePlaylist = nullptr;
	CurrentPlaylistIndex = -1;
	ShuffledIndices.Empty();

	if (!IsValid(CurrentComponent))
	{
		SetState(EPGXMusicState::Idle);
		return;
	}

	CurrentComponent->OnAudioFinished.RemoveAll(this);

	if (SafeFadeOut > 0.0f && CurrentComponent->IsPlaying())
	{
		if (IsValid(StoppingComponent))
		{
			StoppingComponent->OnAudioFinished.RemoveAll(this);
			StoppingComponent->Stop();
			StoppingComponent->DestroyComponent();
			StoppingComponent = nullptr;
		}

		StoppingComponent = CurrentComponent;
		CurrentComponent = nullptr;
		StoppingComponent->OnAudioFinished.AddUniqueDynamic(this, &UPGXMusicManager::OnStopFadeFinished);
		StoppingComponent->FadeOut(SafeFadeOut, 0.0f);
		SetState(EPGXMusicState::Stopping);
		PGX_LOG_INFO(LogPGXAudio, TEXT("StopMusic — Fading out (%.1fs)"), SafeFadeOut);
	}
	else
	{
		CurrentComponent->Stop();
		CurrentComponent->DestroyComponent();
		CurrentComponent = nullptr;
		SetState(EPGXMusicState::Idle);
		PGX_LOG_INFO(LogPGXAudio, TEXT("StopMusic — Stopped immediately"));
	}
}

void UPGXMusicManager::PauseMusic()
{
	if (IsValid(CurrentComponent) && (CurrentComponent->IsPlaying() || CurrentState == EPGXMusicState::Playing || CurrentState == EPGXMusicState::CrossFading))
	{
		CurrentComponent->SetPaused(true);
		SetState(EPGXMusicState::Paused);
		PGX_LOG_INFO(LogPGXAudio, TEXT("PauseMusic — Paused"));
	}
}

void UPGXMusicManager::ResumeMusic()
{
	if (IsValid(CurrentComponent) && CurrentState == EPGXMusicState::Paused)
	{
		CurrentComponent->SetPaused(false);
		SetState(EPGXMusicState::Playing);
		PGX_LOG_INFO(LogPGXAudio, TEXT("ResumeMusic — Resumed"));
	}
}

void UPGXMusicManager::CrossfadeTo(USoundBase* NewMusic, float CrossfadeDuration)
{
	if (!IsValid(NewMusic))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("CrossfadeTo — Null music asset"));
		return;
	}

	const float SafeFade = (FMath::IsFinite(CrossfadeDuration) && CrossfadeDuration > 0.0f) ? CrossfadeDuration : 0.0f;

	// Create replacement component BEFORE moving or tearing down CurrentComponent
	UAudioComponent* NewComp = CreateMusicComponent(NewMusic);
	if (!IsValid(NewComp))
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("CrossfadeTo — Failed to create audio component for %s"), *NewMusic->GetName());
		return;
	}

	// Destroy any orphaned prior crossfade component before starting a new transition
	if (IsValid(CrossfadeComponent))
	{
		CrossfadeComponent->OnAudioFinished.RemoveAll(this);
		CrossfadeComponent->Stop();
		CrossfadeComponent->DestroyComponent();
		CrossfadeComponent = nullptr;
	}

	const bool bHadPlayingTrack = IsValid(CurrentComponent) && CurrentComponent->IsPlaying();
	if (bHadPlayingTrack && SafeFade > 0.0f)
	{
		CrossfadeComponent = CurrentComponent;
		CurrentComponent = nullptr;
		CrossfadeComponent->OnAudioFinished.RemoveAll(this);
		CrossfadeComponent->OnAudioFinished.AddUniqueDynamic(this, &UPGXMusicManager::OnCrossfadeSourceFinished);
		CrossfadeComponent->FadeOut(SafeFade, 0.0f);
	}
	else if (IsValid(CurrentComponent))
	{
		CurrentComponent->OnAudioFinished.RemoveAll(this);
		CurrentComponent->Stop();
		CurrentComponent->DestroyComponent();
		CurrentComponent = nullptr;
	}

	CurrentComponent = NewComp;
	CurrentComponent->OnAudioFinished.AddUniqueDynamic(this, &UPGXMusicManager::OnTrackFinished);

	if (SafeFade > 0.0f)
	{
		CurrentComponent->FadeIn(SafeFade);
	}
	else
	{
		CurrentComponent->Play();
	}

	if (bHadPlayingTrack && SafeFade > 0.0f)
	{
		SetState(EPGXMusicState::CrossFading);
	}
	else
	{
		SetState(EPGXMusicState::Playing);
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("CrossfadeTo — %s (%.1fs)"), *NewMusic->GetName(), SafeFade);
}

void UPGXMusicManager::RebuildShuffleOrder(const UPGXMusicPlaylist* Playlist)
{
	if (!Playlist)
	{
		ShuffledIndices.Empty();
		return;
	}

	const int32 TrackCount = Playlist->Tracks.Num();
	ShuffledIndices.SetNum(TrackCount);
	for (int32 i = 0; i < TrackCount; ++i)
	{
		ShuffledIndices[i] = i;
	}
	for (int32 i = TrackCount - 1; i > 0; --i)
	{
		const int32 j = FMath::RandRange(0, i);
		ShuffledIndices.Swap(i, j);
	}
}

void UPGXMusicManager::PlayPlaylist(const UPGXMusicPlaylist* Playlist)
{
	if (!IsValid(Playlist) || Playlist->Tracks.Num() == 0)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("PlayPlaylist — Null or empty playlist"));
		return;
	}

	ActivePlaylist = Playlist;
	RetainedActivePlaylist = const_cast<UPGXMusicPlaylist*>(Playlist);
	CurrentPlaylistIndex = -1;

	if (Playlist->bShuffle)
	{
		RebuildShuffleOrder(Playlist);
	}
	else
	{
		ShuffledIndices.Empty();
	}

	PGX_LOG_INFO(LogPGXAudio, TEXT("PlayPlaylist — %s (%d tracks, loop=%s, shuffle=%s)"),
		*Playlist->GetName(), Playlist->Tracks.Num(),
		Playlist->bLoop ? TEXT("ON") : TEXT("OFF"),
		Playlist->bShuffle ? TEXT("ON") : TEXT("OFF"));

	AdvancePlaylist();
}

void UPGXMusicManager::SetMusicState(FGameplayTag StateTag)
{
	ActiveMusicStateTag = StateTag;
	PGX_LOG_INFO(LogPGXAudio, TEXT("SetMusicState — %s"), *StateTag.ToString());
}

FString UPGXMusicManager::GetCurrentTrackName() const
{
	if (IsValid(CurrentComponent) && IsValid(CurrentComponent->Sound))
	{
		return CurrentComponent->Sound->GetName();
	}
	return TEXT("None");
}

void UPGXMusicManager::SetState(EPGXMusicState NewState)
{
	if (CurrentState == NewState)
	{
		return;
	}

	const EPGXMusicState OldState = CurrentState;
	CurrentState = NewState;

	if (IsValid(OwnerSubsystem))
	{
		OwnerSubsystem->OnMusicStateChanged.Broadcast(OldState, NewState);
		OwnerSubsystem->OnMusicStateChangedNative.Broadcast(OldState, NewState);
	}
}

void UPGXMusicManager::OnTrackFinished()
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("OnTrackFinished — Track completed"));

	if (IsValid(CurrentComponent))
	{
		CurrentComponent->OnAudioFinished.RemoveAll(this);
		CurrentComponent->DestroyComponent();
		CurrentComponent = nullptr;
	}

	if (ActivePlaylist.IsValid() || IsValid(RetainedActivePlaylist))
	{
		AdvancePlaylist();
	}
	else
	{
		SetState(EPGXMusicState::Idle);
	}
}

void UPGXMusicManager::OnCrossfadeSourceFinished()
{
	PGX_LOG_INFO(LogPGXAudio, TEXT("OnCrossfadeSourceFinished — Crossfade source faded out"));

	if (IsValid(CrossfadeComponent))
	{
		CrossfadeComponent->OnAudioFinished.RemoveAll(this);
		CrossfadeComponent->DestroyComponent();
		CrossfadeComponent = nullptr;
	}

	if (CurrentState == EPGXMusicState::CrossFading)
	{
		SetState(IsValid(CurrentComponent) ? EPGXMusicState::Playing : EPGXMusicState::Idle);
	}
}

void UPGXMusicManager::OnStopFadeFinished()
{
	if (IsValid(StoppingComponent))
	{
		StoppingComponent->OnAudioFinished.RemoveAll(this);
		StoppingComponent->DestroyComponent();
		StoppingComponent = nullptr;
	}

	if (!IsValid(CurrentComponent))
	{
		SetState(EPGXMusicState::Idle);
	}
}

void UPGXMusicManager::AdvancePlaylist()
{
	const UPGXMusicPlaylist* Playlist = IsValid(RetainedActivePlaylist) ? RetainedActivePlaylist.Get() : ActivePlaylist.Get();
	if (!IsValid(Playlist) || Playlist->Tracks.Num() == 0)
	{
		ActivePlaylist.Reset();
		RetainedActivePlaylist = nullptr;
		CurrentPlaylistIndex = -1;
		SetState(EPGXMusicState::Idle);
		return;
	}

	const int32 TrackCount = Playlist->Tracks.Num();

	// Bounded iterative search prevents infinite recursion when all playlist tracks are null/broken
	for (int32 Attempt = 0; Attempt < TrackCount; ++Attempt)
	{
		CurrentPlaylistIndex++;

		if (CurrentPlaylistIndex >= TrackCount)
		{
			if (Playlist->bLoop)
			{
				CurrentPlaylistIndex = 0;
				if (Playlist->bShuffle)
				{
					RebuildShuffleOrder(Playlist);
				}
			}
			else
			{
				PGX_LOG_INFO(LogPGXAudio, TEXT("AdvancePlaylist — Playlist completed"));
				ActivePlaylist.Reset();
				RetainedActivePlaylist = nullptr;
				CurrentPlaylistIndex = -1;
				SetState(EPGXMusicState::Idle);
				return;
			}
		}

		if (Playlist->bShuffle && ShuffledIndices.Num() != TrackCount)
		{
			RebuildShuffleOrder(Playlist);
		}

		const int32 TrackIndex = Playlist->bShuffle && ShuffledIndices.IsValidIndex(CurrentPlaylistIndex)
			? ShuffledIndices[CurrentPlaylistIndex]
			: CurrentPlaylistIndex;

		if (!Playlist->Tracks.IsValidIndex(TrackIndex))
		{
			continue;
		}

		const FPGXMusicTrack& Track = Playlist->Tracks[TrackIndex];
		USoundBase* Music = !Track.Music.IsNull() ? Track.Music.LoadSynchronous() : nullptr;
		if (!IsValid(Music))
		{
			PGX_LOG_WARNING(LogPGXAudio, TEXT("AdvancePlaylist — Failed to load track %d"), TrackIndex);
			continue;
		}

		const float CrossfadeDur = (Track.CrossfadeDuration > 0.0f && FMath::IsFinite(Track.CrossfadeDuration))
			? Track.CrossfadeDuration
			: (FMath::IsFinite(Playlist->DefaultCrossfadeDuration) ? FMath::Max(0.0f, Playlist->DefaultCrossfadeDuration) : 0.0f);

		if (IsValid(CurrentComponent) && CurrentComponent->IsPlaying() && CrossfadeDur > 0.0f)
		{
			CrossfadeTo(Music, CrossfadeDur);
		}
		else
		{
			PlayMusic(Music, CrossfadeDur);
		}

		PGX_LOG_INFO(LogPGXAudio, TEXT("AdvancePlaylist — Track %d/%d: %s"),
			CurrentPlaylistIndex + 1, TrackCount, *Music->GetName());
		return;
	}

	PGX_LOG_WARNING(LogPGXAudio, TEXT("AdvancePlaylist — All %d tracks in playlist '%s' failed to load; stopping."),
		TrackCount, *Playlist->GetName());
	ActivePlaylist.Reset();
	RetainedActivePlaylist = nullptr;
	CurrentPlaylistIndex = -1;
	SetState(EPGXMusicState::Idle);
}

UAudioComponent* UPGXMusicManager::CreateMusicComponent(USoundBase* Sound)
{
	if (!IsValid(Sound) || IsRunningDedicatedServer())
	{
		return nullptr;
	}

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
		return nullptr;
	}

	if (FApp::CanEverRenderAudio() && World->GetAudioDeviceRaw())
	{
		UAudioComponent* Comp = UGameplayStatics::CreateSound2D(
			World, Sound, 1.0f, 1.0f, 0.0f, nullptr, /*bPersistAcrossLevelTransition=*/true, /*bAutoDestroy=*/false);
		if (IsValid(Comp))
		{
			Comp->bIsMusic = true;
			Comp->bIgnoreForFlushing = true;
		}
		return Comp;
	}

	// Headless / -nosound runtime keeps lifecycle deterministic without hardware audio device
	UAudioComponent* DormantComp = NewObject<UAudioComponent>(World, NAME_None, RF_Transient);
	if (IsValid(DormantComp))
	{
		DormantComp->bAutoActivate = false;
		DormantComp->bAutoDestroy = false;
		DormantComp->bIsMusic = true;
		DormantComp->bIgnoreForFlushing = true;
		DormantComp->SetSound(Sound);
		DormantComp->RegisterComponentWithWorld(World);
	}
	return DormantComp;
}

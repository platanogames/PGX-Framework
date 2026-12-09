// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLoadingStrategy_Video.h"
#include "Logging/PGXLogMacros.h"
#include "PGXLoadingRuntime.h"
#include "PGXLoadingProfile.h"
#include "PGXLoadingWidget.h"
#include "MediaPlayer.h"
#include "MediaSource.h"
#include "MediaTexture.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Misc/App.h"

void UPGXLoadingStrategy_Video::InitializeStrategy(UPGXLoadingProfile* Profile)
{
	Super::InitializeStrategy(Profile);

	Player = nullptr;
	LoadedSource = nullptr;
	MediaTex = nullptr;
	FallbackTexture = nullptr;
	bVideoReady = false;
	CurrentTipIndex = 0;
	TipTimer = 0.0f;

	if (IsRunningDedicatedServer() || !FApp::CanEverRender())
	{
		PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Strategy_Video: Non-rendering or server context — ready without media playback."));
		bReady = true;
		return;
	}

	TArray<FSoftObjectPath> PathsToLoad;
	if (Profile && !Profile->VideoSource.IsNull())
	{
		PathsToLoad.Add(Profile->VideoSource.ToSoftObjectPath());
	}
	if (Profile && Profile->BackgroundImages.Num() > 0 && !Profile->BackgroundImages[0].IsNull())
	{
		PathsToLoad.Add(Profile->BackgroundImages[0].ToSoftObjectPath());
	}

	if (PathsToLoad.IsEmpty())
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("Strategy_Video: No video source or fallback image — ready without video."));
		bReady = true;
		return;
	}

	FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
	AssetLoadHandle = StreamableManager.RequestAsyncLoad(
		PathsToLoad,
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnVideoSourceLoaded),
		FStreamableManager::AsyncLoadHighPriority
	);

	PGX_LOG_INFO(LogPGXLoading, TEXT("Strategy_Video: Async loading %d media/fallback asset(s)..."), PathsToLoad.Num());
}

void UPGXLoadingStrategy_Video::OnVideoSourceLoaded()
{
	if (CachedProfile)
	{
		if (!CachedProfile->VideoSource.IsNull())
		{
			LoadedSource = CachedProfile->VideoSource.Get();
		}
		if (CachedProfile->BackgroundImages.Num() > 0 && !CachedProfile->BackgroundImages[0].IsNull())
		{
			FallbackTexture = CachedProfile->BackgroundImages[0].Get();
		}
	}

	bReady = true;

	if (bActivated && IsValid(CachedWidget) && !IsValid(Player))
	{
		StartVideoOrFallback();
	}
}

void UPGXLoadingStrategy_Video::StartVideoOrFallback()
{
	if (!IsValid(CachedWidget))
	{
		return;
	}

	if (IsValid(LoadedSource) && FApp::CanEverRender() && !IsRunningDedicatedServer())
	{
		Player = NewObject<UMediaPlayer>(this);
		MediaTex = NewObject<UMediaTexture>(this);
		MediaTex->SetMediaPlayer(Player);
		MediaTex->UpdateResource();

		if (Player->OpenSource(LoadedSource))
		{
			bVideoReady = true;
			Player->SetLooping(true);
			Player->Play();
			CachedWidget->SetBackgroundTexture(MediaTex);
			PGX_LOG_INFO(LogPGXLoading, TEXT("Strategy_Video: Video playing and bound to widget."));
			return;
		}
		else
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("Strategy_Video: Failed to open video source — applying fallback image if available."));
			Player->Close();
			Player = nullptr;
			MediaTex = nullptr;
			bVideoReady = false;
		}
	}

	if (IsValid(FallbackTexture))
	{
		CachedWidget->SetBackgroundImage(FallbackTexture);
	}
}

void UPGXLoadingStrategy_Video::Activate(UPGXLoadingWidget* Widget)
{
	Super::Activate(Widget);

	if (!CachedWidget) return;

	StartVideoOrFallback();

	CachedWidget->SetProgressBarVisible(CachedProfile ? CachedProfile->bShowProgressBar : true);
	CachedWidget->SetSkipButtonVisible(CachedProfile ? CachedProfile->bAllowSkip : false);

	if (CachedProfile && CachedProfile->Tips.Num() > 0)
	{
		CachedWidget->SetTipText(CachedProfile->Tips[0]);
		CachedWidget->OnTipChanged(CachedProfile->Tips[0]);
	}

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Strategy_Video: Activated (video=%s)."),
		bVideoReady ? TEXT("playing") : TEXT("fallback/unavailable"));
}

void UPGXLoadingStrategy_Video::UpdateVisual(float DeltaTime)
{
	if (!bActivated) return;

	if (CachedProfile && CachedProfile->Tips.Num() > 1)
	{
		TipTimer += DeltaTime;
		const float TipInterval = FMath::Max(0.1f, CachedProfile->TipRotationInterval);
		if (TipTimer >= TipInterval)
		{
			CurrentTipIndex = (CurrentTipIndex + 1) % CachedProfile->Tips.Num();
			if (IsValid(CachedWidget))
			{
				CachedWidget->SetTipText(CachedProfile->Tips[CurrentTipIndex]);
				CachedWidget->OnTipChanged(CachedProfile->Tips[CurrentTipIndex]);
			}
			TipTimer = 0.0f;
		}
	}
}

void UPGXLoadingStrategy_Video::Deactivate()
{
	if (IsValid(Player))
	{
		Player->Close();
		Player = nullptr;
	}

	MediaTex = nullptr;
	LoadedSource = nullptr;
	FallbackTexture = nullptr;
	bVideoReady = false;

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Strategy_Video: Deactivated (MediaPlayer closed)."));
	Super::Deactivate();
}

FText UPGXLoadingStrategy_Video::GetCurrentTip() const
{
	if (!CachedProfile || CachedProfile->Tips.Num() == 0)
	{
		return FText::GetEmpty();
	}
	return CachedProfile->Tips[CurrentTipIndex % CachedProfile->Tips.Num()];
}

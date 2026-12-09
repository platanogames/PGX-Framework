// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLoadingStrategy_Slideshow.h"
#include "Logging/PGXLogMacros.h"
#include "PGXLoadingRuntime.h"
#include "PGXLoadingProfile.h"
#include "PGXLoadingWidget.h"
#include "Engine/Texture2D.h"
#include "Engine/StreamableManager.h"
#include "Engine/AssetManager.h"

void UPGXLoadingStrategy_Slideshow::InitializeStrategy(UPGXLoadingProfile* Profile)
{
	Super::InitializeStrategy(Profile);

	if (NextLoadHandle.IsValid())
	{
		NextLoadHandle->CancelHandle();
		NextLoadHandle.Reset();
	}

	CurrentTexture = nullptr;
	NextTexture = nullptr;
	CurrentImageIndex = 0;
	InitialImageIndex = INDEX_NONE;
	PendingNextImageIndex = INDEX_NONE;
	CurrentTipIndex = 0;
	SlideTimer = 0.0f;
	CrossfadeTimer = 0.0f;
	TipTimer = 0.0f;

	if (!Profile || Profile->BackgroundImages.Num() == 0)
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("Strategy_Slideshow: No background images — ready without images."));
		bReady = true;
		return;
	}

	for (int32 i = 0; i < Profile->BackgroundImages.Num(); ++i)
	{
		if (!Profile->BackgroundImages[i].IsNull())
		{
			InitialImageIndex = i;
			CurrentImageIndex = i;
			break;
		}
	}

	if (InitialImageIndex == INDEX_NONE)
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("Strategy_Slideshow: All BackgroundImages slots are null — ready without images."));
		bReady = true;
		return;
	}

	const FSoftObjectPath FirstPath = Profile->BackgroundImages[InitialImageIndex].ToSoftObjectPath();
	FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
	AssetLoadHandle = StreamableManager.RequestAsyncLoad(
		FirstPath,
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnFirstImageLoaded),
		FStreamableManager::AsyncLoadHighPriority
	);
}

void UPGXLoadingStrategy_Slideshow::LoadImageAtIndex(int32 Index)
{
	if (!CachedProfile || Index < 0 || Index >= CachedProfile->BackgroundImages.Num())
	{
		return;
	}

	const TSoftObjectPtr<UTexture2D>& SoftRef = CachedProfile->BackgroundImages[Index];
	if (SoftRef.IsNull())
	{
		return;
	}

	if (NextLoadHandle.IsValid())
	{
		NextLoadHandle->CancelHandle();
		NextLoadHandle.Reset();
	}

	PendingNextImageIndex = Index;
	FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
	NextLoadHandle = StreamableManager.RequestAsyncLoad(
		SoftRef.ToSoftObjectPath(),
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnNextImageLoaded)
	);
}

void UPGXLoadingStrategy_Slideshow::OnFirstImageLoaded()
{
	if (CachedProfile && CachedProfile->BackgroundImages.IsValidIndex(InitialImageIndex))
	{
		CurrentTexture = CachedProfile->BackgroundImages[InitialImageIndex].Get();
	}

	bReady = true;

	if (bActivated && IsValid(CachedWidget) && IsValid(CurrentTexture))
	{
		CachedWidget->SetBackgroundImage(CurrentTexture);
		CachedWidget->SetBackgroundOpacity(1.0f);
	}

	if (CachedProfile && CachedProfile->BackgroundImages.Num() > 1)
	{
		const int32 NextIndex = (CurrentImageIndex + 1) % CachedProfile->BackgroundImages.Num();
		LoadImageAtIndex(NextIndex);
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("Strategy_Slideshow: First image loaded."));
}

void UPGXLoadingStrategy_Slideshow::OnNextImageLoaded()
{
	if (!CachedProfile || CachedProfile->BackgroundImages.IsEmpty())
	{
		return;
	}

	const int32 TargetIndex = CachedProfile->BackgroundImages.IsValidIndex(PendingNextImageIndex)
		? PendingNextImageIndex
		: ((CurrentImageIndex + 1) % CachedProfile->BackgroundImages.Num());
	NextTexture = CachedProfile->BackgroundImages[TargetIndex].Get();

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Strategy_Slideshow: Next image [%d] pre-loaded."), TargetIndex);
}

void UPGXLoadingStrategy_Slideshow::Activate(UPGXLoadingWidget* Widget)
{
	Super::Activate(Widget);

	if (!CachedWidget) return;

	if (CurrentTexture)
	{
		CachedWidget->SetBackgroundImage(CurrentTexture);
		CachedWidget->SetBackgroundOpacity(1.0f);
	}

	CachedWidget->SetProgressBarVisible(CachedProfile ? CachedProfile->bShowProgressBar : true);
	CachedWidget->SetSkipButtonVisible(CachedProfile ? CachedProfile->bAllowSkip : false);

	if (CachedProfile && CachedProfile->Tips.Num() > 0)
	{
		CachedWidget->SetTipText(CachedProfile->Tips[0]);
		CachedWidget->OnTipChanged(CachedProfile->Tips[0]);
	}

	SlideTimer = 0.0f;
	CrossfadeTimer = 0.0f;
	TipTimer = 0.0f;

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Strategy_Slideshow: Activated with %d images."),
		CachedProfile ? CachedProfile->BackgroundImages.Num() : 0);
}

void UPGXLoadingStrategy_Slideshow::UpdateVisual(float DeltaTime)
{
	if (!bActivated || !CachedProfile) return;

	if (CrossfadeTimer > 0.0f && IsValid(CachedWidget))
	{
		CrossfadeTimer = FMath::Max(0.0f, CrossfadeTimer - DeltaTime);
		const float FadeDur = FMath::Max(0.05f, CachedProfile->SlideshowCrossfadeDuration);
		const float Alpha = 1.0f - (CrossfadeTimer / FadeDur);
		CachedWidget->SetBackgroundOpacity(Alpha);
	}

	if (CachedProfile->BackgroundImages.Num() > 1)
	{
		SlideTimer += DeltaTime;
		const float SlideInterval = FMath::Max(0.2f, CachedProfile->SlideshowInterval);
		if (SlideTimer >= SlideInterval)
		{
			AdvanceSlide();
			SlideTimer = 0.0f;
		}
	}

	if (CachedProfile->Tips.Num() > 1)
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

void UPGXLoadingStrategy_Slideshow::AdvanceSlide()
{
	if (!CachedProfile || CachedProfile->BackgroundImages.IsEmpty())
	{
		return;
	}

	// EN: Keep current slide visible until next slide texture is loaded instead of blanking out
	// ES: Mantener slide actual visible hasta que la siguiente textura cargue en vez de dejar en blanco
	if (IsValid(NextTexture))
	{
		CurrentTexture = NextTexture;
		NextTexture = nullptr;
		CurrentImageIndex = (PendingNextImageIndex != INDEX_NONE)
			? PendingNextImageIndex
			: ((CurrentImageIndex + 1) % CachedProfile->BackgroundImages.Num());

		if (IsValid(CachedWidget) && IsValid(CurrentTexture))
		{
			CachedWidget->SetBackgroundImage(CurrentTexture);
			CrossfadeTimer = FMath::Max(0.0f, CachedProfile->SlideshowCrossfadeDuration);
			if (CrossfadeTimer > 0.0f)
			{
				CachedWidget->SetBackgroundOpacity(0.0f);
			}
		}
	}

	const int32 NextIndex = (CurrentImageIndex + 1) % CachedProfile->BackgroundImages.Num();
	LoadImageAtIndex(NextIndex);

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Strategy_Slideshow: Advanced to slide %d."), CurrentImageIndex);
}

void UPGXLoadingStrategy_Slideshow::Deactivate()
{
	if (NextLoadHandle.IsValid())
	{
		NextLoadHandle->CancelHandle();
		NextLoadHandle.Reset();
	}

	CurrentTexture = nullptr;
	NextTexture = nullptr;

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Strategy_Slideshow: Deactivated."));
	Super::Deactivate();
}

FText UPGXLoadingStrategy_Slideshow::GetCurrentTip() const
{
	if (!CachedProfile || CachedProfile->Tips.Num() == 0)
	{
		return FText::GetEmpty();
	}
	return CachedProfile->Tips[CurrentTipIndex % CachedProfile->Tips.Num()];
}

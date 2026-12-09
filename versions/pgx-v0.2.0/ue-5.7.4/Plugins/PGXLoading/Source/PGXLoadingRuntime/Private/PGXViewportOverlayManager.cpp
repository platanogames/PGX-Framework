// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXViewportOverlayManager.h"
#include "Logging/PGXLogMacros.h"
#include "PGXLoadingRuntime.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/Layout/SBorder.h"

void UPGXViewportOverlayManager::ShowOverlay(int32 ZOrder, TSubclassOf<UUserWidget> WidgetClass)
{
	if (bOverlayActive)
	{
		PGX_LOG_VERBOSE(LogPGXLoading, TEXT("OverlayManager: ShowOverlay called but overlay already active — ignoring."));
		return;
	}

	if (IsRunningDedicatedServer() || !FSlateApplication::IsInitialized())
	{
		bOverlayActive = true;
		PGX_LOG_VERBOSE(LogPGXLoading, TEXT("OverlayManager: Headless/Server environment — skipping Slate viewport injection."));
		return;
	}

	UGameInstance* GI = GetTypedOuter<UGameInstance>();
	if (!GI)
	{
		UObject* CurrentOuter = GetOuter();
		while (CurrentOuter)
		{
			GI = Cast<UGameInstance>(CurrentOuter);
			if (GI) break;
			CurrentOuter = CurrentOuter->GetOuter();
		}
	}

	if (!IsValid(GI))
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("OverlayManager: Cannot find GameInstance — overlay skipped."));
		return;
	}

	UGameViewportClient* ViewportClient = GI->GetGameViewportClient();
	if (!IsValid(ViewportClient))
	{
		// EN: Standalone automation / headless contexts have no GameViewportClient — degrade without Error log
		// ES: Contextos headless / automation sin GameViewportClient degradan sin Error log
		bOverlayActive = true;
		PGX_LOG_VERBOSE(LogPGXLoading, TEXT("OverlayManager: GameViewportClient unavailable — running logical overlay state only."));
		return;
	}

	if (WidgetClass)
	{
		ActiveWidget = CreateWidget<UUserWidget>(GI, WidgetClass);
	}

	if (IsValid(ActiveWidget))
	{
		OverlaySlateWidget = ActiveWidget->TakeWidget();
		ViewportContentWidget = SNew(SWeakWidget).PossiblyNullContent(OverlaySlateWidget);
		ViewportClient->AddViewportWidgetContent(ViewportContentWidget.ToSharedRef(), ZOrder);
		ActiveWidget->SetRenderOpacity(1.0f);
	}
	else
	{
		SAssignNew(FadeOnlyBorder, SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
		ViewportContentWidget = FadeOnlyBorder;
		ViewportClient->AddViewportWidgetContent(ViewportContentWidget.ToSharedRef(), ZOrder);
	}

	bOverlayActive = true;

	PGX_LOG_INFO(LogPGXLoading, TEXT("OverlayManager: Overlay shown (ZOrder=%d, Class=%s)"),
		ZOrder, IsValid(ActiveWidget) ? *ActiveWidget->GetClass()->GetName() : TEXT("FadeOnly"));
}

void UPGXViewportOverlayManager::HideOverlay()
{
	if (!bOverlayActive)
	{
		return;
	}

	if (ViewportContentWidget.IsValid())
	{
		UGameInstance* GI = GetTypedOuter<UGameInstance>();
		if (!GI)
		{
			UObject* CurrentOuter = GetOuter();
			while (CurrentOuter)
			{
				GI = Cast<UGameInstance>(CurrentOuter);
				if (GI) break;
				CurrentOuter = CurrentOuter->GetOuter();
			}
		}

		if (IsValid(GI))
		{
			UGameViewportClient* ViewportClient = GI->GetGameViewportClient();
			if (IsValid(ViewportClient))
			{
				ViewportClient->RemoveViewportWidgetContent(ViewportContentWidget.ToSharedRef());
			}
		}
	}

	FadeOnlyBorder.Reset();
	OverlaySlateWidget.Reset();
	ViewportContentWidget.Reset();

	if (IsValid(ActiveWidget))
	{
		ActiveWidget->RemoveFromParent();
		ActiveWidget = nullptr;
	}

	bOverlayActive = false;

	PGX_LOG_INFO(LogPGXLoading, TEXT("OverlayManager: Overlay hidden."));
}

void UPGXViewportOverlayManager::SetOverlayOpacity(float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	if (IsValid(ActiveWidget))
	{
		ActiveWidget->SetRenderOpacity(ClampedAlpha);
	}
	if (FadeOnlyBorder.IsValid())
	{
		FadeOnlyBorder->SetBorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, ClampedAlpha));
	}
}

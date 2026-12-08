// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLoadingWidget.h"
#include "PGXLoadingRuntime.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Styling/SlateBrush.h"

void UPGXLoadingWidget::SetBackgroundImage(UTexture2D* Texture)
{
	if (IMG_Background && IsValid(Texture))
	{
		IMG_Background->SetBrushFromTexture(Texture, true);
	}
}

void UPGXLoadingWidget::SetBackgroundTexture(UTexture* Texture)
{
	if (IMG_Background && IsValid(Texture))
	{
		FSlateBrush Brush = IMG_Background->GetBrush();
		Brush.SetResourceObject(Texture);
		IMG_Background->SetBrush(Brush);
	}
}

void UPGXLoadingWidget::SetBackgroundOpacity(float Alpha)
{
	if (IMG_Background)
	{
		IMG_Background->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, FMath::Clamp(Alpha, 0.0f, 1.0f)));
	}
}

void UPGXLoadingWidget::SetBackgroundMaterial(UMaterialInterface* Material)
{
	if (IMG_Background && Material)
	{
		IMG_Background->SetBrushFromMaterial(Material);
	}
}

void UPGXLoadingWidget::SetProgressValue(float Progress)
{
	if (PB_Progress)
	{
		PB_Progress->SetPercent(FMath::Clamp(Progress, 0.0f, 1.0f));
	}
}

void UPGXLoadingWidget::SetTipText(const FText& TipText)
{
	if (TXT_Tip)
	{
		TXT_Tip->SetText(TipText);
	}
}

void UPGXLoadingWidget::SetStatusText(const FText& StatusText)
{
	if (TXT_Status)
	{
		TXT_Status->SetText(StatusText);
	}
}

void UPGXLoadingWidget::SetSkipButtonVisible(bool bVisible)
{
	if (BTN_Skip)
	{
		BTN_Skip->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UPGXLoadingWidget::SetProgressBarVisible(bool bVisible)
{
	if (PB_Progress)
	{
		PB_Progress->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UPGXLoadingWidget::BindSkipButton(const FSimpleDelegate& Callback)
{
	SkipCallback = Callback;
	if (BTN_Skip)
	{
		BTN_Skip->OnClicked.RemoveDynamic(this, &ThisClass::HandleSkipClicked);
		BTN_Skip->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSkipClicked);
	}
}

void UPGXLoadingWidget::SetContinueButtonVisible(bool bVisible)
{
	if (BTN_Continue)
	{
		BTN_Continue->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UPGXLoadingWidget::BindContinueButton(const FSimpleDelegate& Callback)
{
	ContinueCallback = Callback;
	if (BTN_Continue)
	{
		BTN_Continue->OnClicked.RemoveDynamic(this, &ThisClass::HandleContinueClicked);
		BTN_Continue->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleContinueClicked);
	}
}

void UPGXLoadingWidget::HandleSkipClicked()
{
	SkipCallback.ExecuteIfBound();
}

void UPGXLoadingWidget::HandleContinueClicked()
{
	ContinueCallback.ExecuteIfBound();
}

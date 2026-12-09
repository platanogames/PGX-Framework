// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
// EN: Tutorial overlay — arrow indicator + callout + action feedback + navigation UI.
// ES: Widget overlay de tutorial — indicador flecha + callout + feedback de acciones + UI de navegacion.

#include "SPGXTutorialOverlay.h"
#include "PGXTutorialRunner.h"
#include "PGXTutorialTypes.h"
#include "PGXTutorialActionExecutor.h"
#include "Style/PGXVisualTokens.h"

#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"
#include "Framework/Application/SlateApplication.h"

void SPGXTutorialOverlay::Construct(const FArguments& InArgs)
{
	WeakRunner = InArgs._Runner;
	SetVisibility(EVisibility::SelfHitTestInvisible);

	// EN: Initialize pending base path from runner
	// ES: Inicializar ruta base pendiente desde el runner
	PendingBasePath = FPGXTutorialRunner::GetBasePath();

	// EN: Canvas for positioning the callout dynamically
	// ES: Canvas para posicionar el callout dinamicamente
	ChildSlot
	[
		SAssignNew(CalloutCanvas, SCanvas)
	];

	// EN: Listen for step changes with weak Slate binding (S1 compliance)
	// ES: Escuchar cambios de paso con binding Slate debil (cumplimiento S1)
	if (TSharedPtr<FPGXTutorialRunner> Runner = WeakRunner.Pin())
	{
		Runner->OnStepChanged.BindSP(this, &SPGXTutorialOverlay::RebuildCallout);
		RebuildCallout();
	}
}

SPGXTutorialOverlay::~SPGXTutorialOverlay()
{
	if (TSharedPtr<FPGXTutorialRunner> Runner = WeakRunner.Pin())
	{
		Runner->OnStepChanged.Unbind();
	}
}

void SPGXTutorialOverlay::RebuildCallout()
{
	TSharedPtr<FPGXTutorialRunner> Runner = WeakRunner.Pin();
	if (!Runner.IsValid() || !Runner->IsActive())
	{
		if (CalloutCanvas.IsValid())
		{
			CalloutCanvas->ClearChildren();
		}
		CalloutWidget.Reset();
		return;
	}

	const FPGXTutorialStep* Step = Runner->GetCurrentStep();
	if (!Step) return;

	const FName TargetTab = Runner->GetActiveTargetTabId();

	// EN: When step changes, wait for layout if targeting a tab
	// ES: Al cambiar paso, esperar layout si apunta a un tab
	if (TargetTab != NAME_None)
	{
		bWaitingForLayout = true;
		LayoutWaitFrames = 2;
	}

	const FLinearColor Accent = Step->AccentColor;
	const int32 StepIdx = Runner->GetCurrentStepIndex() + 1;
	const int32 StepTotal = Runner->GetStepCount();
	const float Progress = Runner->GetProgress();
	const bool bIsLast = Runner->IsLastStep();
	const bool bIsFirst = Runner->IsFirstStep();
	const bool bIsConfigStep = (Step->Action == EPGXTutorialAction::ConfigBasePath);
	const bool bSpanish = (FPGXTutorialRunner::GetLanguage() == EPGXTutorialLanguage::Spanish);

	// EN: Get action result or local feedback for display
	// ES: Obtener resultado de accion o feedback local para mostrar
	const FPGXTutorialActionResult& ActionResult = Runner->GetLastActionResult();
	const bool bShowLocal = bHasLocalFeedback && !LocalFeedbackText.IsEmpty();
	const bool bHasFeedback = bShowLocal || !ActionResult.FeedbackText.IsEmpty();
	const bool bFeedbackSuccess = bShowLocal ? bLocalFeedbackSuccess : ActionResult.bSuccess;
	const FText DisplayFeedbackText = bShowLocal ? LocalFeedbackText : ActionResult.FeedbackText;

	// Clear one-shot local feedback after consuming it for this build
	bHasLocalFeedback = false;
	LocalFeedbackText = FText::GetEmpty();

	// EN: Localized step counter "Step 3 of 8" / "Paso 3 de 8"
	const FText CounterText = FText::Format(
		bSpanish
			? NSLOCTEXT("PGXTutorials", "StepCounterES", "Paso {0} de {1}")
			: NSLOCTEXT("PGXTutorials", "StepCounter", "Step {0} of {1}"),
		FText::AsNumber(StepIdx),
		FText::AsNumber(StepTotal)
	);

	TWeakPtr<SPGXTutorialOverlay> WeakSelf = StaticCastSharedRef<SPGXTutorialOverlay>(AsShared());

	// EN: Scrollable body content (feedback + description + optional base path field)
	// ES: Contenido desplazable (feedback + descripcion + campo opcional de ruta base)
	TSharedRef<SVerticalBox> ScrollBodyVBox = SNew(SVerticalBox);

	if (bHasFeedback)
	{
		FLinearColor FeedbackBg = bFeedbackSuccess
			? PGX::Semantic::Good * 0.5f
			: PGX::Semantic::Error * 0.625f;
		FeedbackBg.A = 0.8f;
		const FLinearColor FeedbackText = bFeedbackSuccess
			? PGX::Semantic::Good
			: PGX::Semantic::Error;

		ScrollBodyVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::MD)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(FeedbackBg)
			.Padding(FMargin(PGX::Spacing::MD, PGX::Spacing::MD))
			[
				SNew(STextBlock)
				.Text(DisplayFeedbackText)
				.Font(PGX::Font::Caption())
				.ColorAndOpacity(FeedbackText)
				.AutoWrapText(true)
				.LineHeightPercentage(1.4f)
			]
		];
	}

	ScrollBodyVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::LG)
	[
		SNew(STextBlock)
		.Text(Step->Description)
		.Font(PGX::Font::Body())
		.ColorAndOpacity(PGX::Text::Primary)
		.AutoWrapText(true)
		.LineHeightPercentage(1.5f)
	];

	if (bIsConfigStep)
	{
		PendingBasePath = FPGXTutorialRunner::GetBasePath();

		ScrollBodyVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::MD)
		[
			SNew(STextBlock)
			.Text(bSpanish
				? NSLOCTEXT("PGXTutorials", "BasePathLabelES", "Ruta base:")
				: NSLOCTEXT("PGXTutorials", "BasePathLabelEN", "Base path:"))
			.Font(PGX::Font::Caption())
			.ColorAndOpacity(PGX::Text::Secondary)
		];

		ScrollBodyVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::MD)
		[
			SNew(SEditableTextBox)
			.Text(FText::FromString(PendingBasePath))
			.Font(PGX::Font::Body())
			.OnTextChanged_Lambda([WeakSelf](const FText& NewText)
			{
				if (TSharedPtr<SPGXTutorialOverlay> Self = WeakSelf.Pin())
				{
					Self->PendingBasePath = NewText.ToString();
				}
			})
		];
	}

	// EN: Build the callout content vertical box
	// ES: Construir el vertical box del contenido del callout
	TSharedRef<SVerticalBox> ContentVBox = SNew(SVerticalBox)

		// -- Accent bar --
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::LG)
		[
			SNew(SBox).HeightOverride(PGX::Height::AccentBar)
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.ColorAndOpacity(Accent)
			]
		]

		// -- Title + Step counter inline --
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::MD)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(STextBlock)
				.Text(Step->Title)
				.Font(PGX::Font::PanelTitle())
				.ColorAndOpacity(Accent)
				.AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(PGX::Spacing::SM, 0, 0, 0)
			[
				SNew(STextBlock)
				.Text(CounterText)
				.Font(PGX::Font::Caption())
				.ColorAndOpacity(PGX::Text::Muted)
			]
		];

	// -- Target tab indicator (shows which panel to look at) --
	if (TargetTab != NAME_None)
	{
		FString TabLabel = TargetTab.ToString();
		TSharedPtr<SDockTab> LiveTab = FGlobalTabmanager::Get()->FindExistingLiveTab(TargetTab);
		if (LiveTab.IsValid())
		{
			TabLabel = LiveTab->GetTabLabel().ToString();
		}

		ContentVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::MD)
		[
			SNew(STextBlock)
			.Text(FText::Format(
				NSLOCTEXT("PGXTutorials", "TargetIndicator", "\u25B6 {0}"),
				FText::FromString(TabLabel)))
			.Font(PGX::Font::Caption())
			.ColorAndOpacity(Accent)
		];
	}

	// -- Separator between title section and body --
	ContentVBox->AddSlot().AutoHeight().Padding(0, PGX::Spacing::SM, 0, PGX::Spacing::LG)
	[
		SNew(SBox).HeightOverride(1.0f)
		[
			SNew(SImage)
			.Image(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.ColorAndOpacity(PGX::Border::Subtle)
		]
	];

	// -- Scrollable description/feedback area --
	ContentVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::LG)
	[
		SNew(SBox)
		.MaxDesiredHeight(340.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				ScrollBodyVBox
			]
		]
	];

	// -- Separator before progress --
	ContentVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::LG)
	[
		SNew(SBox).HeightOverride(1.0f)
		[
			SNew(SImage)
			.Image(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.ColorAndOpacity(PGX::Border::Subtle)
		]
	];

	// -- Progress bar (inner width accounts for left+right XXL=48px padding) --
	constexpr float InnerTrackWidth = CalloutWidth - (PGX::Spacing::XXL * 2.0f);
	ContentVBox->AddSlot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::XL)
	[
		SNew(SBox).HeightOverride(6.0f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.ColorAndOpacity(PGX::Surface::Active)
			]
			+ SOverlay::Slot()
			[
				SNew(SBox)
				.WidthOverride(InnerTrackWidth * FMath::Clamp(Progress, 0.0f, 1.0f))
				.HAlign(HAlign_Left)
				[
					SNew(SImage)
					.Image(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.ColorAndOpacity(Accent)
				]
			]
		]
	];

	// -- Navigation buttons --
	TSharedRef<SHorizontalBox> NavButtons = SNew(SHorizontalBox)

		// Back button
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, PGX::Spacing::MD, 0)
		[
			SNew(SButton)
			.Text(bSpanish
				? NSLOCTEXT("PGXTutorials", "BackES", "Atr\u00e1s")
				: NSLOCTEXT("PGXTutorials", "Back", "Back"))
			.IsEnabled(!bIsFirst)
			.OnClicked_Lambda([WeakSelf]() -> FReply
			{
				if (TSharedPtr<SPGXTutorialOverlay> Self = WeakSelf.Pin())
				{
					if (TSharedPtr<FPGXTutorialRunner> R = Self->WeakRunner.Pin())
					{
						R->PrevStep();
					}
				}
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			SNew(SSpacer)
		];

	// -- Cleanup button (last step only, if assets were created) --
	if (bIsLast && FPGXTutorialActionExecutor::HasCreatedAssets())
	{
		NavButtons->AddSlot().AutoWidth().Padding(0, 0, PGX::Spacing::SM, 0)
		[
			SNew(SButton)
			.Text(bSpanish
				? NSLOCTEXT("PGXTutorials", "CleanupES", "Limpiar assets")
				: NSLOCTEXT("PGXTutorials", "CleanupEN", "Clean up assets"))
			.OnClicked_Lambda([WeakSelf]() -> FReply
			{
				if (TSharedPtr<SPGXTutorialOverlay> Self = WeakSelf.Pin())
				{
					const FPGXTutorialActionResult CleanRes = FPGXTutorialActionExecutor::CleanupTutorialAssets();
					Self->bHasLocalFeedback = true;
					Self->bLocalFeedbackSuccess = CleanRes.bSuccess;
					Self->LocalFeedbackText = CleanRes.FeedbackText;
					Self->RebuildCallout();
				}
				return FReply::Handled();
			})
		];
	}

	// -- Close button --
	NavButtons->AddSlot().AutoWidth().Padding(0, 0, PGX::Spacing::MD, 0)
	[
		SNew(SButton)
		.Text(bSpanish
			? NSLOCTEXT("PGXTutorials", "CloseES", "Cerrar")
			: NSLOCTEXT("PGXTutorials", "Close", "Close"))
		.OnClicked_Lambda([WeakSelf]() -> FReply
		{
			if (TSharedPtr<SPGXTutorialOverlay> Self = WeakSelf.Pin())
			{
				if (TSharedPtr<FPGXTutorialRunner> R = Self->WeakRunner.Pin())
				{
					R->Close();
				}
			}
			return FReply::Handled();
		})
	];

	// -- Next/Finish button --
	FText NextText;
	if (bIsConfigStep)
	{
		NextText = bSpanish
			? NSLOCTEXT("PGXTutorials", "ContinueES", "Continuar")
			: NSLOCTEXT("PGXTutorials", "ContinueEN", "Continue");
	}
	else if (bIsLast)
	{
		NextText = bSpanish
			? NSLOCTEXT("PGXTutorials", "FinishES", "Finalizar")
			: NSLOCTEXT("PGXTutorials", "Finish", "Finish");
	}
	else
	{
		NextText = bSpanish
			? NSLOCTEXT("PGXTutorials", "NextES", "Siguiente")
			: NSLOCTEXT("PGXTutorials", "Next", "Next");
	}

	NavButtons->AddSlot().AutoWidth()
	[
		SNew(SButton)
		.Text(NextText)
		.OnClicked_Lambda([WeakSelf, bSpanish]() -> FReply
		{
			if (TSharedPtr<SPGXTutorialOverlay> Self = WeakSelf.Pin())
			{
				if (TSharedPtr<FPGXTutorialRunner> R = Self->WeakRunner.Pin())
				{
					const FPGXTutorialStep* CurrentStep = R->GetCurrentStep();
					if (CurrentStep && CurrentStep->Action == EPGXTutorialAction::ConfigBasePath)
					{
						if (!FPGXTutorialRunner::SetBasePath(Self->PendingBasePath))
						{
							Self->bHasLocalFeedback = true;
							Self->bLocalFeedbackSuccess = false;
							Self->LocalFeedbackText = bSpanish
								? NSLOCTEXT("PGXTutorials", "BadBasePathES", "La ruta base debe ser una subcarpeta v\u00e1lida bajo /Game/ sin espacios ni puntos.")
								: NSLOCTEXT("PGXTutorials", "BadBasePathEN", "Base path must be a valid subfolder under /Game/ without spaces, dots, or traversal.");
							Self->RebuildCallout();
							return FReply::Handled();
						}
					}
					R->NextStep();
				}
			}
			return FReply::Handled();
		})
	];

	ContentVBox->AddSlot().AutoHeight()
	[
		NavButtons
	];

	// EN: Wrap in callout box
	// ES: Envolver en caja del callout
	CalloutWidget =
		SNew(SBox)
		.WidthOverride(CalloutWidth)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.GroupBorder")))
			.BorderBackgroundColor(PGX::Surface::Elevated)
			.Padding(FMargin(PGX::Spacing::XXL, PGX::Spacing::XXL, PGX::Spacing::XXL, PGX::Spacing::XL))
			[
				ContentVBox
			]
		];

	// EN: Add to canvas
	// ES: Agregar al canvas
	if (CalloutCanvas.IsValid())
	{
		CalloutCanvas->ClearChildren();
		CalloutCanvas->AddSlot()
			.Position(TAttribute<FVector2D>::CreateLambda([WeakSelf]() -> FVector2D
			{
				TSharedPtr<SPGXTutorialOverlay> Self = WeakSelf.Pin();
				return Self.IsValid() ? Self->CalloutPosition : FVector2D::ZeroVector;
			}))
			.Size(FVector2D(CalloutWidth, CalloutHeight))
			[
				CalloutWidget.ToSharedRef()
			];
	}
}

void SPGXTutorialOverlay::UpdateTargetGeometry()
{
	bHasValidTarget = false;

	TSharedPtr<FPGXTutorialRunner> Runner = WeakRunner.Pin();
	if (!Runner.IsValid() || !Runner->IsActive()) return;

	// EN: If waiting for a newly opened tab to layout, count down frames
	// ES: Si esperamos que un tab recien abierto se layoutee, contar frames
	if (bWaitingForLayout)
	{
		if (LayoutWaitFrames > 0)
		{
			LayoutWaitFrames--;
			return;
		}
		bWaitingForLayout = false;
	}

	const FName TargetTab = Runner->GetActiveTargetTabId();
	if (TargetTab == NAME_None) return;

	TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(TargetTab);
	if (!Tab.IsValid()) return;

	// EN: Try tab content first (the panel body), fall back to the SDockTab itself
	// ES: Intentar contenido del tab primero (el cuerpo del panel), fallback al SDockTab mismo
	TSharedRef<SWidget> TabContent = Tab->GetContent();
	const FVector2D ContentSize = TabContent->GetTickSpaceGeometry().GetLocalSize();

	if (ContentSize.SizeSquared() > 0)
	{
		CachedTargetGeometry = TabContent->GetTickSpaceGeometry();
		bHasValidTarget = true;
	}
	else
	{
		const FVector2D TabSize = Tab->GetTickSpaceGeometry().GetLocalSize();
		if (TabSize.SizeSquared() > 0)
		{
			CachedTargetGeometry = Tab->GetTickSpaceGeometry();
			bHasValidTarget = true;
		}
	}
}

void SPGXTutorialOverlay::PositionCallout(const FGeometry& AllottedGeometry)
{
	const FVector2D WindowSize = AllottedGeometry.GetLocalSize();
	constexpr float Margin = PGX::Spacing::XXL; // 24px

	const float MaxX = FMath::Max(Margin, WindowSize.X - CalloutWidth - Margin);
	const float MaxY = FMath::Max(Margin, WindowSize.Y - CalloutHeight - Margin);

	// EN: Clamp positioning so callout never clips outside small editor viewports
	// ES: Limitar posicionamiento para que el callout nunca salga de viewports pequenos
	CalloutPosition = FVector2D(
		FMath::Clamp(WindowSize.X - CalloutWidth - Margin, Margin, MaxX),
		FMath::Clamp((WindowSize.Y - CalloutHeight) * 0.5f, Margin, MaxY));

	if (bHasValidTarget)
	{
		ArrowDir = EArrowDirection::Left;
		ArrowBasePosition = FVector2D(
			FMath::Max(ArrowChevronSize + 4.0f, CalloutPosition.X - Margin * 0.5f),
			CalloutPosition.Y + CalloutHeight * 0.35f);
	}
	else
	{
		ArrowDir = EArrowDirection::None;
		ArrowBasePosition = FVector2D::ZeroVector;
	}
}

void SPGXTutorialOverlay::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	TSharedPtr<FPGXTutorialRunner> Runner = WeakRunner.Pin();
	if (!Runner.IsValid() || !Runner->IsActive()) return;

	UpdateTargetGeometry();
	PositionCallout(AllottedGeometry);
	ArrowTime += InDeltaTime;
}

int32 SPGXTutorialOverlay::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	TSharedPtr<FPGXTutorialRunner> Runner = WeakRunner.Pin();
	if (!Runner.IsValid() || !Runner->IsActive())
	{
		return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	}

	int32 ChildLayerId = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	if (bHasValidTarget && ArrowDir != EArrowDirection::None)
	{
		ChildLayerId++;
		const float SinOffset = FMath::Sin(ArrowTime * ArrowBounceSpeed * 2.0f * UE_PI) * ArrowBounceAmplitude;

		const FPGXTutorialStep* Step = Runner->GetCurrentStep();
		const FLinearColor AccentColor = Step ? Step->AccentColor : FLinearColor::White;

		FVector2D OffsetDir = FVector2D::ZeroVector;
		TArray<FVector2D> ChevronPoints;

		switch (ArrowDir)
		{
		case EArrowDirection::Right:
			OffsetDir = FVector2D(SinOffset, 0.0f);
			ChevronPoints = { FVector2D(-ArrowChevronSize, -ArrowChevronSize), FVector2D(0.0f, 0.0f), FVector2D(-ArrowChevronSize, ArrowChevronSize) };
			break;
		case EArrowDirection::Left:
			OffsetDir = FVector2D(-SinOffset, 0.0f);
			ChevronPoints = { FVector2D(ArrowChevronSize, -ArrowChevronSize), FVector2D(0.0f, 0.0f), FVector2D(ArrowChevronSize, ArrowChevronSize) };
			break;
		case EArrowDirection::Up:
			OffsetDir = FVector2D(0.0f, -SinOffset);
			ChevronPoints = { FVector2D(-ArrowChevronSize, ArrowChevronSize), FVector2D(0.0f, 0.0f), FVector2D(ArrowChevronSize, ArrowChevronSize) };
			break;
		case EArrowDirection::Down:
			OffsetDir = FVector2D(0.0f, SinOffset);
			ChevronPoints = { FVector2D(-ArrowChevronSize, -ArrowChevronSize), FVector2D(0.0f, 0.0f), FVector2D(ArrowChevronSize, -ArrowChevronSize) };
			break;
		default:
			break;
		}

		const FVector2D FinalPos = ArrowBasePosition + OffsetDir;
		for (FVector2D& Pt : ChevronPoints)
		{
			Pt += FinalPos;
		}

		FSlateDrawElement::MakeLines(
			OutDrawElements, ChildLayerId,
			AllottedGeometry.ToPaintGeometry(),
			ChevronPoints,
			ESlateDrawEffect::None,
			AccentColor, true, ArrowLineThickness);
	}

	return ChildLayerId;
}

FReply SPGXTutorialOverlay::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return FReply::Unhandled();
}

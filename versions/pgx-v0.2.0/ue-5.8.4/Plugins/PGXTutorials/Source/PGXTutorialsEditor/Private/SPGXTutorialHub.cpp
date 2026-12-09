// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
// EN: Tutorial Hub — panel with language toggle, agent type badges, and per-system cards.
// ES: Tutorial Hub — panel con toggle de idioma, badges de tipo agente, y cards por sistema.

#include "SPGXTutorialHub.h"
#include "PGXTutorialCatalog.h"
#include "PGXTutorialRunner.h"
#include "Logging/PGXLogMacros.h"
#include "Style/PGXVisualTokens.h"
#include "Widgets/SPGXPanelHeader.h"
#include "Widgets/SPGXSectionDivider.h"
#include "Widgets/SPGXFooterBar.h"

#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Images/SImage.h"
#include "Styling/AppStyle.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Modules/ModuleManager.h"

#define LOCTEXT_NAMESPACE "PGXTutorialHub"

DEFINE_LOG_CATEGORY_STATIC(LogPGXTutorialHub, Log, All);

// ============================================================================
// Construction
// ============================================================================

void SPGXTutorialHub::Construct(const FArguments& InArgs)
{
	WeakRunner = InArgs._Runner;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.GroupBorder")))
		.BorderBackgroundColor(PGX::Surface::Base)
		.Padding(0)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(ContentBox, SVerticalBox)
			]
		]
	];

	RebuildContent();
}

void SPGXTutorialHub::RebuildContent()
{
	if (!ContentBox.IsValid()) return;
	ContentBox->ClearChildren();

	const EPGXTutorialLanguage Lang = FPGXTutorialRunner::GetLanguage();
	const bool bSpanish = (Lang == EPGXTutorialLanguage::Spanish);
	TWeakPtr<SPGXTutorialHub> WeakSelf = StaticCastSharedRef<SPGXTutorialHub>(AsShared());

	// -- Panel header --
	ContentBox->AddSlot().AutoHeight()
	[
		SNew(SPGXPanelHeader)
		.SystemColor(PGX::Semantic::Info)
		.Title(LOCTEXT("HubTitle", "PGX Tutorials"))
		.Subtitle(bSpanish
			? LOCTEXT("HubSubES", "Tutoriales guiados para cada sistema del framework")
			: LOCTEXT("HubSubEN", "Guided tutorials for every framework system"))
	];

	// -- Language toggle row --
	ContentBox->AddSlot().AutoHeight().Padding(PGX::Spacing::XL, PGX::Spacing::LG, PGX::Spacing::XL, PGX::Spacing::MD)
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, PGX::Spacing::MD, 0)
		[
			SNew(STextBlock)
			.Text(bSpanish
				? LOCTEXT("LangLabelES", "Idioma:")
				: LOCTEXT("LangLabel", "Language:"))
			.Font(PGX::Font::Body())
			.ColorAndOpacity(PGX::Text::Secondary)
		]

		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, PGX::Spacing::SM, 0)
		[
			SNew(SButton)
			.Text(LOCTEXT("LangEN", "English"))
			.ButtonColorAndOpacity(!bSpanish ? PGX::Surface::Active : PGX::Surface::Raised)
			.OnClicked_Lambda([WeakSelf]() -> FReply
			{
				FPGXTutorialRunner::SetLanguage(EPGXTutorialLanguage::English);
				if (TSharedPtr<SPGXTutorialHub> Self = WeakSelf.Pin())
				{
					Self->RebuildContent();
				}
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton)
			.Text(FText::FromString(TEXT("Espa\u00f1ol")))
			.ButtonColorAndOpacity(bSpanish ? PGX::Surface::Active : PGX::Surface::Raised)
			.OnClicked_Lambda([WeakSelf]() -> FReply
			{
				FPGXTutorialRunner::SetLanguage(EPGXTutorialLanguage::Spanish);
				if (TSharedPtr<SPGXTutorialHub> Self = WeakSelf.Pin())
				{
					Self->RebuildContent();
				}
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			SNew(SSpacer)
		]

		// EN: Keep hub open toggle / ES: Toggle mantener hub abierto
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(PGX::Spacing::XL, 0, 0, 0)
		[
			SNew(SCheckBox)
			.IsChecked(FPGXTutorialRunner::GetKeepHubOpen() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
			.OnCheckStateChanged_Lambda([](ECheckBoxState NewState)
			{
				FPGXTutorialRunner::SetKeepHubOpen(NewState == ECheckBoxState::Checked);
			})
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(PGX::Spacing::SM, 0, 0, 0)
		[
			SNew(STextBlock)
			.Text(bSpanish
				? LOCTEXT("KeepHubES", "Mantener hub abierto")
				: LOCTEXT("KeepHubEN", "Keep hub open"))
			.Font(PGX::Font::Caption())
			.ColorAndOpacity(PGX::Text::Secondary)
		]
	];

	// -- Onboarding section --
	ContentBox->AddSlot().AutoHeight().Padding(PGX::Spacing::XL, 0, PGX::Spacing::XL, PGX::Spacing::SM)
	[
		SNew(SPGXSectionDivider)
		.Title(LOCTEXT("OnboardingSection", "Onboarding"))
		.AccentColor(PGX::Semantic::Info)
	];

	const TArray<FPGXTutorialCatalogEntry>& Catalog = PGX::Tutorials::Catalog::GetAllEntries();

	TSharedRef<SWrapBox> OnboardingWrap = SNew(SWrapBox).UseAllottedSize(true);
	TSharedRef<SWrapBox> SystemWrap = SNew(SWrapBox).UseAllottedSize(true);

	for (const FPGXTutorialCatalogEntry& Card : Catalog)
	{
		const FText Title = bSpanish ? FText::FromString(Card.TitleES) : FText::FromString(Card.TitleEN);
		const FText Desc = bSpanish ? FText::FromString(Card.DescES) : FText::FromString(Card.DescEN);
		const int32 StepCount = Card.Generator ? Card.Generator(Lang).Num() : 0;
		const bool bModuleLoaded = !Card.RequiredRuntimeModule
			|| FModuleManager::Get().IsModuleLoaded(FName(Card.RequiredRuntimeModule));

		TSharedRef<SWidget> CardWidget = BuildTutorialCard(
			Title, Desc, StepCount, Card.Color, Card.Id, Card.AgentType, bModuleLoaded);

		if (FString(Card.Id).StartsWith(TEXT("T")))
		{
			OnboardingWrap->AddSlot().Padding(0, 0, PGX::Spacing::MD, PGX::Spacing::MD)
			[
				CardWidget
			];
		}
		else
		{
			SystemWrap->AddSlot().Padding(0, 0, PGX::Spacing::MD, PGX::Spacing::MD)
			[
				CardWidget
			];
		}
	}

	ContentBox->AddSlot().AutoHeight().Padding(PGX::Spacing::XL, 0, PGX::Spacing::XL, PGX::Spacing::LG)
	[
		OnboardingWrap
	];

	// -- System Deep Dives section --
	ContentBox->AddSlot().AutoHeight().Padding(PGX::Spacing::XL, 0, PGX::Spacing::XL, PGX::Spacing::SM)
	[
		SNew(SPGXSectionDivider)
		.Title(bSpanish
			? LOCTEXT("SystemSectionES", "Sistemas Individuales")
			: LOCTEXT("SystemSectionEN", "System Deep Dives"))
		.AccentColor(PGX::Semantic::Info)
	];

	ContentBox->AddSlot().AutoHeight().Padding(PGX::Spacing::XL, 0, PGX::Spacing::XL, PGX::Spacing::LG)
	[
		SystemWrap
	];

	// -- Footer --
	ContentBox->AddSlot().AutoHeight()
	[
		SNew(SPGXFooterBar)
		.StatusText(FText::Format(
			bSpanish
				? LOCTEXT("FooterES", "{0} tutoriales disponibles")
				: LOCTEXT("FooterEN", "{0} tutorials available"),
			FText::AsNumber(Catalog.Num())))
	];
}

TSharedRef<SWidget> SPGXTutorialHub::BuildTutorialCard(
	const FText& Title,
	const FText& Description,
	int32 StepCount,
	const FLinearColor& Color,
	const FString& TutorialId,
	EPGXTutorialAgentType AgentType,
	bool bModuleLoaded)
{
	const bool bSpanish = (FPGXTutorialRunner::GetLanguage() == EPGXTutorialLanguage::Spanish);
	TWeakPtr<SPGXTutorialHub> WeakSelf = StaticCastSharedRef<SPGXTutorialHub>(AsShared());

	const int32 EstMinutes = FMath::Max(1, (StepCount + 1) / 2);
	const FText MetaText = FText::Format(
		bSpanish
			? LOCTEXT("CardMetaES", "{0} pasos \u00b7 ~{1} min")
			: LOCTEXT("CardMetaEN", "{0} steps \u00b7 ~{1} min"),
		FText::AsNumber(StepCount),
		FText::AsNumber(EstMinutes));

	const bool bIsConstructor = (AgentType == EPGXTutorialAgentType::Constructor);
	const FText BadgeText = bIsConstructor
		? (bSpanish ? LOCTEXT("ConstructorES", "Constructor") : LOCTEXT("ConstructorEN", "Constructor"))
		: (bSpanish ? LOCTEXT("GuideES", "Gu\u00eda") : LOCTEXT("GuideEN", "Guide"));

	FLinearColor BadgeBg = bIsConstructor
		? PGX::Semantic::Good * 0.4f
		: PGX::Semantic::Info * 0.4f;
	BadgeBg.A = 0.6f;
	const FLinearColor BadgeTextColor = bIsConstructor
		? PGX::Semantic::Good
		: PGX::Semantic::Info;

	TSharedRef<SHorizontalBox> BadgeRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(BadgeBg)
			.Padding(FMargin(PGX::Spacing::SM, 2.0f))
			[
				SNew(STextBlock)
				.Text(BadgeText)
				.Font(PGX::Font::Badge())
				.ColorAndOpacity(BadgeTextColor)
			]
		];

	if (!bModuleLoaded)
	{
		FLinearColor WarnBg = PGX::Semantic::Warn * 0.35f;
		WarnBg.A = 0.7f;
		BadgeRow->AddSlot().AutoWidth().Padding(PGX::Spacing::XS, 0, 0, 0)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(WarnBg)
			.Padding(FMargin(PGX::Spacing::SM, 2.0f))
			[
				SNew(STextBlock)
				.Text(bSpanish ? LOCTEXT("ModuleMissingES", "Sin m\u00f3dulo") : LOCTEXT("ModuleMissingEN", "Inactive"))
				.Font(PGX::Font::Badge())
				.ColorAndOpacity(PGX::Semantic::Warn)
			]
		];
	}

	return SNew(SBox)
		.WidthOverride(190.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.DarkGroupBorder")))
			.BorderBackgroundColor(PGX::Surface::Raised)
			.Padding(0)
			[
				SNew(SVerticalBox)

				// -- Accent bar --
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(PGX::Height::AccentBar)
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.ColorAndOpacity(Color)
					]
				]

				// -- Card body --
				+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::SM)
					[
						BadgeRow
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::SM)
					[
						SNew(STextBlock)
						.Text(Title)
						.Font(PGX::Font::SubHeader())
						.ColorAndOpacity(Color)
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::SM)
					[
						SNew(STextBlock)
						.Text(Description)
						.Font(PGX::Font::Caption())
						.ColorAndOpacity(PGX::Text::Secondary)
						.AutoWrapText(true)
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, PGX::Spacing::MD)
					[
						SNew(STextBlock)
						.Text(MetaText)
						.Font(PGX::Font::Caption())
						.ColorAndOpacity(PGX::Text::Muted)
					]

					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SButton)
						.Text(bSpanish ? LOCTEXT("StartES", "Iniciar") : LOCTEXT("StartEN", "Start"))
						.HAlign(HAlign_Center)
						.OnClicked_Lambda([WeakSelf, TutorialId]() -> FReply
						{
							if (TSharedPtr<SPGXTutorialHub> Self = WeakSelf.Pin())
							{
								Self->LaunchTutorial(TutorialId);
							}
							return FReply::Handled();
						})
					]
				]
			]
		];
}

void SPGXTutorialHub::LaunchTutorial(const FString& TutorialId)
{
	TSharedPtr<FPGXTutorialRunner> Runner = WeakRunner.Pin();
	if (!Runner.IsValid())
	{
		PGX_LOG_WARNING(LogPGXTutorialHub, TEXT("Cannot launch tutorial '%s' — runner no longer valid."), *TutorialId);
		return;
	}

	const FPGXTutorialCatalogEntry* Entry = PGX::Tutorials::Catalog::FindById(TutorialId);
	if (!Entry || !Entry->Generator)
	{
		PGX_LOG_WARNING(LogPGXTutorialHub, TEXT("Tutorial '%s' is not registered in catalog."), *TutorialId);
		return;
	}

	const TArray<FPGXTutorialStep> Steps = Entry->Generator(FPGXTutorialRunner::GetLanguage());
	if (Steps.Num() == 0)
	{
		PGX_LOG_WARNING(LogPGXTutorialHub,
			TEXT("Tutorial '%s' generated zero steps."), *TutorialId);
		return;
	}

	if (!FPGXTutorialRunner::GetKeepHubOpen())
	{
		if (TSharedPtr<SDockTab> HubTab = FGlobalTabmanager::Get()->FindExistingLiveTab(FName(TEXT("PGXTutorialsHub"))))
		{
			HubTab->RequestCloseTab();
		}
	}

	Runner->StartTutorial(Steps);
}

#undef LOCTEXT_NAMESPACE

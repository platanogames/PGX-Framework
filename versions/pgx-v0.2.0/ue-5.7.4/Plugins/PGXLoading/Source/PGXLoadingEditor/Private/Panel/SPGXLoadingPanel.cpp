// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Panel/SPGXLoadingPanel.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PGXLevelFlowSubsystem.h"
#include "PGXLoadingSubsystem.h"
#include "Style/PGXVisualTokens.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Widgets/SPGXPremiumShell.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PGXLoadingPanel"

void SPGXLoadingPanel::Construct(const FArguments& /*InArgs*/)
{
	ChildSlot
	[
		SNew(SPGXPremiumShell)
		.SystemColor(PGX::System::Loading)
		.Title(LOCTEXT("PGXLoadingShellTitle", "PGX Loading + LevelFlow"))
		.Subtitle(LOCTEXT(
			"PGXLoadingShellSubtitle",
			"Live LoadingScreen & LevelFlow subsystem status"))
		.bShowFooter(true)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(PGX::Spacing::XL, PGX::Spacing::LG, PGX::Spacing::XL, PGX::Spacing::SM)
			[
				SNew(STextBlock)
				.Text(this, &SPGXLoadingPanel::GetLiveSummaryText)
				.Font(PGX::Font::Body())
				.ColorAndOpacity(FSlateColor(PGX::Text::Primary))
				.AutoWrapText(true)
			]
		]
	];
}

FText SPGXLoadingPanel::GetLiveSummaryText() const
{
	if (!GEngine)
	{
		return LOCTEXT("NoEngineText", "Engine unavailable.");
	}

	UWorld* ActivePIEWorld = nullptr;
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		if ((Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game) && IsValid(Ctx.World()))
		{
			ActivePIEWorld = Ctx.World();
			break;
		}
	}

	if (!ActivePIEWorld)
	{
		return LOCTEXT("NoActiveSessionText",
			"No active PIE/Game session. Start Play-In-Editor to inspect live LoadingScreen state, active context, and LevelFlow transitions.");
	}

	const UPGXLoadingSubsystem* Loading = FPGXSubsystemResolver::GetGISubsystem<UPGXLoadingSubsystem>(ActivePIEWorld);
	const UPGXLevelFlowSubsystem* LevelFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXLevelFlowSubsystem>(ActivePIEWorld);

	const int32 LoadingState = Loading ? static_cast<int32>(Loading->GetCurrentState()) : -1;
	const float Progress = Loading ? Loading->GetProgress().TotalProgress : 0.0f;
	const FString CtxStr = (Loading && Loading->GetCurrentContext().IsValid()) ? Loading->GetCurrentContext().ToString() : TEXT("None");
	const int32 FlowState = LevelFlow ? static_cast<int32>(LevelFlow->GetTransitionState()) : -1;
	const FString LevelName = LevelFlow ? LevelFlow->GetCurrentLevelTag().ToString() : TEXT("None");

	return FText::FromString(FString::Printf(
		TEXT("Loading State: %d | Progress: %.0f%% | Context: %s\nLevelFlow State: %d | Current Level: %s"),
		LoadingState, Progress * 100.0f, *CtxStr, FlowState, *LevelName));
}

#undef LOCTEXT_NAMESPACE

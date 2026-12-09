// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Panel/SPGXAbilityPanel.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilitySubsystem.h"
#include "Style/PGXVisualTokens.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SPGXPanelHeader.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PGXAbilityPanel"

void SPGXAbilityPanel::Construct(const FArguments& /*InArgs*/)
{
	ChildSlot
	[
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SPGXPanelHeader)
			.SystemColor(PGX::System::Ability)
			.Title(LOCTEXT("PGXAbilityHeaderTitle", "PGX Ability"))
			.Subtitle(LOCTEXT("PGXAbilityHeaderSubtitle", "Runtime components, active abilities, and bounded effect history"))
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(PGX::Spacing::XL, PGX::Spacing::LG, PGX::Spacing::XL, PGX::Spacing::LG)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, PGX::Spacing::MD)
			[
				SAssignNew(StatusTextBlock, STextBlock)
				.Font(PGX::Font::Body())
				.ColorAndOpacity(FSlateColor(PGX::Text::Secondary))
				.AutoWrapText(true)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(LOCTEXT("PGXAbilityRefresh", "Refresh"))
				.OnClicked(this, &SPGXAbilityPanel::OnRefreshClicked)
			]
		]
	];

	if (StatusTextBlock.IsValid())
	{
		StatusTextBlock->SetText(GetStatusText());
	}
}

FReply SPGXAbilityPanel::OnRefreshClicked()
{
	if (StatusTextBlock.IsValid())
	{
		StatusTextBlock->SetText(GetStatusText());
	}
	return FReply::Handled();
}

FText SPGXAbilityPanel::GetStatusText() const
{
	if (!GEngine)
	{
		return LOCTEXT("PGXAbilityNoEngine", "Engine unavailable.");
	}

	int32 ContextCount = 0;
	int32 TotalComponents = 0;
	int32 TotalActiveAbilities = 0;
	int32 TotalHistoryEntries = 0;

	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
		{
			if (const UPGXAbilitySubsystem* Subsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Context.World()))
			{
				++ContextCount;
				TotalComponents += Subsystem->GetRegisteredComponentCount();
				TotalActiveAbilities += Subsystem->GetActiveAbilityCount();
				TotalHistoryEntries += Subsystem->GetRecentEffectHistory().Num();
			}
		}
	}

	if (ContextCount == 0)
	{
		return LOCTEXT("PGXAbilityNoSubsystem", "UPGXAbilitySubsystem unavailable — start PIE or Game session to inspect PGXAbility runtime state.");
	}

	if (TotalComponents == 0)
	{
		return LOCTEXT("PGXAbilityEmptyState", "Subsystem ready. 0 UPGXAbilityComponent instances registered.\n\nAdd a PGXAbilityComponent to an actor in PIE to inspect live abilities and effects.");
	}

	return FText::Format(
		LOCTEXT("PGXAbilitySnapshot", "Subsystems active: {0}\nRegistered components: {1}\nAggregate active abilities: {2}\nRecent effect history entries: {3}"),
		FText::AsNumber(ContextCount),
		FText::AsNumber(TotalComponents),
		FText::AsNumber(TotalActiveAbilities),
		FText::AsNumber(TotalHistoryEntries));
}

#undef LOCTEXT_NAMESPACE

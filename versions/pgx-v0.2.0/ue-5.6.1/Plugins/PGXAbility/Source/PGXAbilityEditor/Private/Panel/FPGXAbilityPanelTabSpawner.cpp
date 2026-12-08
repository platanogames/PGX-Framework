// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Panel/FPGXAbilityPanelTabSpawner.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Panel/SPGXAbilityPanel.h"
#include "Style/PGXEditorStyle.h"
#include "Utils/PGXTabRegistration.h"
#include "Widgets/Docking/SDockTab.h"
#include "Workspace/PGXWorkspaceMenu.h"

#define LOCTEXT_NAMESPACE "PGXAbilityPanel"

const FName FPGXAbilityPanelTabSpawner::TabId(TEXT("PGXAbilityPanel"));

void FPGXAbilityPanelTabSpawner::Register()
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	PGX::Editor::RegisterNomadTab(
		TabId,
		FOnSpawnTab::CreateStatic(&FPGXAbilityPanelTabSpawner::SpawnTab),
		LOCTEXT("PGXAbilityPanelTab", "Ability"),
		LOCTEXT("PGXAbilityPanelTooltip", "Inspect PGX Ability subsystem: active abilities, registered components, and effect history"),
		ETabSpawnerMenuType::Enabled,
		FPGXWorkspaceMenu::GetSystemPanelsGroup(),
		FSlateIcon(FPGXEditorStyle::GetStyleSetName(), "PGXEditor.Icon.AbilityPanel"));
}

void FPGXAbilityPanelTabSpawner::Unregister()
{
	PGX::Editor::UnregisterNomadTab(TabId);
}

TSharedRef<SDockTab> FPGXAbilityPanelTabSpawner::SpawnTab(const FSpawnTabArgs& /*Args*/)
{
	return SNew(SDockTab)
		.TabRole(NomadTab)
		[
			SNew(SPGXAbilityPanel)
		];
}

#undef LOCTEXT_NAMESPACE

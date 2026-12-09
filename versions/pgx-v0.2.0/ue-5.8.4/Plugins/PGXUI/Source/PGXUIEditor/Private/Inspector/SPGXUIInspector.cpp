// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Inspector/SPGXUIInspector.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "PGXNotificationProfile.h"
#include "PGXScreenDefinition.h"
#include "PGXUIConfig.h"
#include "PGXWidgetPoolProfile.h"
#include "Style/PGXEditorStyle.h"
#include "Utils/PGXTabRegistration.h"
#include "Widgets/Docking/SDockTab.h"
#include "Workspace/PGXWorkspaceMenu.h"

#define LOCTEXT_NAMESPACE "PGXUIInspector"

const FName SPGXUIInspector::TabId(TEXT("PGXUIInspector"));

void SPGXUIInspector::Construct(const FArguments& /*InArgs*/)
{
	BuildInspectorLayout();
}

void SPGXUIInspector::RegisterTabSpawner()
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	PGX::Editor::RegisterNomadTab(
		TabId,
		FOnSpawnTab::CreateStatic(&SPGXUIInspector::SpawnTab),
		LOCTEXT("TabTitle", "UI Inspector"),
		LOCTEXT("TabTooltip", "Read-only PGXUI inspector"),
		ETabSpawnerMenuType::Enabled,
		FPGXWorkspaceMenu::GetInspectorsGroup(),
		FSlateIcon(FPGXEditorStyle::GetStyleSetName(), "PGXEditor.Icon.UI"));
}

void SPGXUIInspector::UnregisterTabSpawner()
{
	PGX::Editor::UnregisterNomadTab(TabId);
}

TSharedRef<SDockTab> SPGXUIInspector::SpawnTab(const FSpawnTabArgs& /*Args*/)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[
			SNew(SPGXUIInspector)
		];
}

FText SPGXUIInspector::GetInspectorTitle() const
{
	return LOCTEXT("Header", "PGXUI Inspector");
}

TArray<TPair<FText, UClass*>> SPGXUIInspector::GetObservableClasses() const
{
	return {
		{ LOCTEXT("PGXUI0Label", "UI Config"),              UPGXUIConfig::StaticClass() },
		{ LOCTEXT("PGXUI1Label", "Screen Definition"),      UPGXScreenDefinition::StaticClass() },
		{ LOCTEXT("PGXUI2Label", "Notification Profile"),   UPGXNotificationProfile::StaticClass() },
		{ LOCTEXT("PGXUI3Label", "Widget Pool Profile"),    UPGXWidgetPoolProfile::StaticClass() },
	};
}

TArray<TPair<FText, FText>> SPGXUIInspector::GetDeferredCards() const
{
	return {
		{ LOCTEXT("PGXUIDeferred0Label", "Config Resolution"),
		  LOCTEXT("PGXUIDeferred0Detail", "UPGXUISubsystem resolves ActiveConfig from UPGXUISettings on Initialize with transient defaults as fallback.") },
		{ LOCTEXT("PGXUIDeferred1Label", "Presentation Scope"),
		  LOCTEXT("PGXUIDeferred1Detail", "Themes, localization tables, and advanced animation blueprints remain outside the runtime core inspector surface.") },
	};
}

#undef LOCTEXT_NAMESPACE

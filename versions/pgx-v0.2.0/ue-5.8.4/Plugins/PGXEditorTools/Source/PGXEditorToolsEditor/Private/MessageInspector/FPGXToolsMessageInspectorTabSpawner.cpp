// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#include "MessageInspector/FPGXToolsMessageInspectorTabSpawner.h"
#include "MessageInspector/SPGXToolsMessageInspectorTab.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Workspace/PGXWorkspaceMenu.h"
#include "Style/PGXEditorStyle.h"
#include "Utils/PGXTabRegistration.h"

#define LOCTEXT_NAMESPACE "PGXMessageInspector"

const FName FPGXToolsMessageInspectorTabSpawner::TabId(TEXT("PGXMessageInspector"));

void FPGXToolsMessageInspectorTabSpawner::Register()
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	PGX::Editor::RegisterNomadTab(
		TabId,
		FOnSpawnTab::CreateStatic(&FPGXToolsMessageInspectorTabSpawner::SpawnTab)
	)
	.SetDisplayName(LOCTEXT("TabTitle", "Messages"))
	.SetTooltipText(LOCTEXT("TabTooltip", "Inspect PGX Message System: channels, listeners, history"))
	.SetMenuType(ETabSpawnerMenuType::Enabled)
	.SetGroup(FPGXWorkspaceMenu::GetInspectorsGroup())
	.SetIcon(FSlateIcon(FPGXEditorStyle::GetStyleSetName(), "PGXEditor.Icon.Message"));
}

void FPGXToolsMessageInspectorTabSpawner::Unregister()
{
	if (FSlateApplication::IsInitialized())
	{
		PGX::Editor::UnregisterNomadTab(TabId);
	}
}

TSharedRef<SDockTab> FPGXToolsMessageInspectorTabSpawner::SpawnTab(const FSpawnTabArgs& /*Args*/)
{
	return SNew(SDockTab)
		.TabRole(NomadTab)
		[
			SNew(SPGXToolsMessageInspectorTab)
		];
}

#undef LOCTEXT_NAMESPACE

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocsTabSpawner.h"
#include "Widgets/SDocWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Style/PGXEditorStyle.h"
#include "Workspace/PGXWorkspaceMenu.h"
#include "Utils/PGXTabRegistration.h"

#define LOCTEXT_NAMESPACE "PGXDocs"

const FName FPGXDocsTabSpawner::TabId(TEXT("PGXDocs"));

void FPGXDocsTabSpawner::Register()
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	PGX::Editor::RegisterNomadTab(
		TabId,
		FOnSpawnTab::CreateStatic(&FPGXDocsTabSpawner::SpawnTab),
		LOCTEXT("PGXDocsTab", "Docs"),
		LOCTEXT("PGXDocsTooltip", "Open the PGX Documentation Viewer"),
		ETabSpawnerMenuType::Enabled,
		FPGXWorkspaceMenu::GetToolsGroup(),
		FSlateIcon(FPGXEditorStyle::GetStyleSetName(), "PGXEditor.Icon.Docs")
	);
}

void FPGXDocsTabSpawner::Unregister()
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	PGX::Editor::UnregisterNomadTab(TabId);
}

TSharedRef<SDockTab> FPGXDocsTabSpawner::SpawnTab(const FSpawnTabArgs& /*Args*/)
{
	return SNew(SDockTab)
		.TabRole(NomadTab)
		[
			SNew(SDocWindow)
		];
}

#undef LOCTEXT_NAMESPACE

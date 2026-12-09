// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
// EN: PGXTutorials module — startup/shutdown + Hub NomadTab + console commands.
// ES: Modulo PGXTutorials — startup/shutdown + NomadTab Hub + comandos de consola.

#include "PGXTutorialsModule.h"
#include "Logging/PGXLogMacros.h"
#include "PGXTutorialCatalog.h"
#include "PGXTutorialRunner.h"
#include "SPGXTutorialHub.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Workspace/PGXWorkspaceMenu.h"
#include "Style/PGXEditorStyle.h"
#include "Utils/PGXTabRegistration.h"

#define LOCTEXT_NAMESPACE "PGXTutorials"

DEFINE_LOG_CATEGORY_STATIC(LogPGXTutorialsModule, Log, All);

// ============================================================================
// Startup / Shutdown
// ============================================================================

void FPGXTutorialsEditorModule::StartupModule()
{
	PGX_LOG_INFO(LogPGXTutorialsModule, TEXT("PGXTutorials module starting up."));

	TutorialRunner = MakeShared<FPGXTutorialRunner>();
	FPGXTutorialRunner::LoadLanguagePreference();
	FPGXTutorialRunner::LoadBasePathPreference();
	FPGXTutorialRunner::LoadKeepHubOpenPreference();

	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		RegisterHubTab();
	}

	RegisterConsoleCommands();

	PGX_LOG_INFO(LogPGXTutorialsModule,
		TEXT("PGXTutorials module started. Use 'pgx.tutorials.hub' to open the Tutorial Hub."));
}

void FPGXTutorialsEditorModule::ShutdownModule()
{
	UE_LOG(LogPGXTutorialsModule, Log, TEXT("PGXTutorials module shutting down."));

	if (FSlateApplication::IsInitialized())
	{
		if (TSharedPtr<SDockTab> HubTab = FGlobalTabmanager::Get()->FindExistingLiveTab(FName(TEXT("PGXTutorialsHub"))))
		{
			HubTab->RequestCloseTab();
		}
		PGX::Editor::UnregisterNomadTab(TEXT("PGXTutorialsHub"));
	}

	if (TutorialRunner.IsValid() && TutorialRunner->IsActive())
	{
		TutorialRunner->Close();
	}
	TutorialRunner.Reset();

	UnregisterConsoleCommands();
}

// ============================================================================
// Hub NomadTab Registration
// ============================================================================

void FPGXTutorialsEditorModule::RegisterHubTab()
{
	TWeakPtr<FPGXTutorialRunner> WeakRunner(TutorialRunner);

	PGX::Editor::RegisterNomadTab(
		TEXT("PGXTutorialsHub"),
		FOnSpawnTab::CreateLambda([WeakRunner](const FSpawnTabArgs&) -> TSharedRef<SDockTab>
		{
			return SNew(SDockTab)
				.TabRole(ETabRole::NomadTab)
				.Label(LOCTEXT("HubTabLabel", "PGX Tutorials"))
				[
					SNew(SPGXTutorialHub)
					.Runner(WeakRunner)
				];
		}))
		.SetDisplayName(LOCTEXT("HubTabDisplay", "Tutorials"))
		.SetTooltipText(LOCTEXT("HubTabTooltip", "Launch guided tutorials for every PGX system"))
		.SetMenuType(ETabSpawnerMenuType::Enabled)
		.SetGroup(FPGXWorkspaceMenu::GetRoot())
		// Use the dedicated tutorials panel brush; the general tutorials brush remains available to console contexts.
		.SetIcon(FSlateIcon(FPGXEditorStyle::GetStyleSetName(), "PGXEditor.Icon.TutorialsPanel"));
}

// ============================================================================
// Console Commands (22 total: hub + demo + 20 catalog aliases)
// ============================================================================

void FPGXTutorialsEditorModule::RegisterConsoleCommands()
{
	auto RegisterCmd = [this](const TCHAR* Name, const TCHAR* Help, TFunction<void()> Func) -> IConsoleCommand*
	{
		return IConsoleManager::Get().RegisterConsoleCommand(Name, Help,
			FConsoleCommandDelegate::CreateLambda(MoveTemp(Func)), ECVF_Default);
	};

	auto InvokeHubSafe = []()
	{
		if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
		{
			UE_LOG(LogPGXTutorialsModule, Warning, TEXT("Tutorial Hub cannot be opened in headless/commandlet mode."));
			return;
		}
		if (FGlobalTabmanager::Get()->HasTabSpawner(FName(TEXT("PGXTutorialsHub"))))
		{
			FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("PGXTutorialsHub")));
		}
	};

	ConsoleCommands.Add(RegisterCmd(
		TEXT("pgx.tutorials.hub"),
		TEXT("Opens the PGX Tutorial Hub."),
		InvokeHubSafe));

	ConsoleCommands.Add(RegisterCmd(
		TEXT("pgx.tutorials.demo"),
		TEXT("Opens the PGX Tutorial Hub (legacy alias)."),
		InvokeHubSafe));

	for (const FPGXTutorialCatalogEntry& Entry : PGX::Tutorials::Catalog::GetAllEntries())
	{
		ConsoleCommands.Add(RegisterCmd(Entry.ConsoleCommand, Entry.ConsoleHelp, InvokeHubSafe));
	}

	PGX_LOG_INFO(LogPGXTutorialsModule, TEXT("Registered %d tutorial console commands."), ConsoleCommands.Num());
}

void FPGXTutorialsEditorModule::UnregisterConsoleCommands()
{
	for (IConsoleCommand* Cmd : ConsoleCommands)
	{
		if (Cmd)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Cmd);
		}
	}
	ConsoleCommands.Empty();
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXTutorialsEditorModule, PGXTutorialsEditor)

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXEditorToolsEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "Dashboard/FPGXHubTabSpawner.h"
#include "LogViewer/FPGXLogViewerTabSpawner.h"
#include "SaveInspector/FPGXSaveInspectorTabSpawner.h"
#include "GameFlowInspector/FPGXGameFlowInspectorTabSpawner.h"
#include "PSOTools/FPGXPSOAutoPopulatorTabSpawner.h"
#include "PSOInspector/FPGXPSOInspectorTabSpawner.h"
#include "LevelFlowInspector/FPGXLevelFlowInspectorTabSpawner.h"
#include "LoadingInspector/FPGXLoadingInspectorTabSpawner.h"
#include "ProfileInspector/FPGXProfileInspectorTabSpawner.h"
#include "MGOSInspector/FPGXMGOSInspectorTabSpawner.h"
#include "Observer/FPGXSystemObserverTabSpawner.h"
#include "MessageInspector/FPGXToolsMessageInspectorTabSpawner.h"
#include "EventDebugger/FPGXEventDebuggerTabSpawner.h"
#include "PlatformHealth/FPGXPlatformHealthTabSpawner.h"
#include "Browser/FPGXDataRegistryBrowserTabSpawner.h"
#include "Browser/FPGXConfigDashboardTabSpawner.h"
#include "TestDashboard/FPGXTestDashboardTabSpawner.h"

DEFINE_LOG_CATEGORY(LogPGXEditorTools);

#define LOCTEXT_NAMESPACE "FPGXEditorToolsEditorModule"

void FPGXEditorToolsEditorModule::StartupModule()
{
	UE_LOG(LogPGXEditorTools, Log, TEXT("PGXEditorToolsEditor: Module starting..."));

	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogPGXEditorTools, Log, TEXT("PGXEditorToolsEditor: Skipping NomadTab registration in headless/commandlet environment."));
		return;
	}

	// Register PGX Hub tab
	FPGXHubTabSpawner::Register();

	// Register PGX Log Viewer tab
	FPGXLogViewerTabSpawner::Register();

	// Register PGX Save Inspector tab
	FPGXSaveInspectorTabSpawner::Register();

	// Register PGX GameFlow Inspector tab
	FPGXGameFlowInspectorTabSpawner::Register();

	// Register PGX PSO Auto-Populator tab
	FPGXPSOAutoPopulatorTabSpawner::Register();

	// Register PGX PSO Inspector tab
	FPGXPSOInspectorTabSpawner::Register();

	// Register PGX LevelFlow Inspector tab
	FPGXLevelFlowInspectorTabSpawner::Register();

	// Register PGX Loading Inspector tab
	FPGXLoadingInspectorTabSpawner::Register();

	// Register PGX Profile Inspector tab (BEFORE MGOS and System Observer)
	FPGXProfileInspectorTabSpawner::Register();

	// Register PGX MGOS Inspector tab (position 10, BEFORE System Observer)
	FPGXMGOSInspectorTabSpawner::Register();

	// Register PGX Data Registry Browser tab
	FPGXDataRegistryBrowserTabSpawner::Register();

	// Register PGX Config Dashboard tab
	FPGXConfigDashboardTabSpawner::Register();

	// Register PGX Test Dashboard tab
	FPGXTestDashboardTabSpawner::Register();

	// Register PGX Message Inspector tab
	FPGXToolsMessageInspectorTabSpawner::Register();

	// Register PGX Event Debugger tab
	FPGXEventDebuggerTabSpawner::Register();

	// Register PGX Platform Health Dashboard tab
	FPGXPlatformHealthTabSpawner::Register();

	// Register PGX System Observer tab (always last)
	FPGXSystemObserverTabSpawner::Register();

	bTabsRegistered = true;

	UE_LOG(LogPGXEditorTools, Log, TEXT("PGXEditorToolsEditor: Module started - 17 NomadTabs registered."));
}

void FPGXEditorToolsEditorModule::ShutdownModule()
{
	if (bTabsRegistered && FSlateApplication::IsInitialized())
	{
		// EN: Unregister in LIFO order / ES: Desregistrar en orden LIFO
		FPGXSystemObserverTabSpawner::Unregister();
		FPGXPlatformHealthTabSpawner::Unregister();
		FPGXEventDebuggerTabSpawner::Unregister();
		FPGXToolsMessageInspectorTabSpawner::Unregister();
		FPGXTestDashboardTabSpawner::Unregister();
		FPGXConfigDashboardTabSpawner::Unregister();
		FPGXDataRegistryBrowserTabSpawner::Unregister();
		FPGXMGOSInspectorTabSpawner::Unregister();
		FPGXProfileInspectorTabSpawner::Unregister();
		FPGXLoadingInspectorTabSpawner::Unregister();
		FPGXLevelFlowInspectorTabSpawner::Unregister();
		FPGXPSOInspectorTabSpawner::Unregister();
		FPGXPSOAutoPopulatorTabSpawner::Unregister();
		FPGXGameFlowInspectorTabSpawner::Unregister();
		FPGXSaveInspectorTabSpawner::Unregister();
		FPGXLogViewerTabSpawner::Unregister();
		FPGXHubTabSpawner::Unregister();
	}
	bTabsRegistered = false;

	UE_LOG(LogPGXEditorTools, Log, TEXT("PGXEditorToolsEditor: Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXEditorToolsEditorModule, PGXEditorToolsEditor)

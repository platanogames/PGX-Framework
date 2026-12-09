// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocsEditorModule.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocsTabSpawner.h"
#include "PGXDocsModule.h"
#include "PGXDocSystem.h"
#include "PGXDocsSettings.h"
#include "Render/FDocWatcher.h"
#include "Framework/Application/SlateApplication.h"

#define LOCTEXT_NAMESPACE "FPGXDocsEditorModule"

static TUniquePtr<FDocWatcher> GDocWatcher;
static bool GbDocsEditorInitialized = false;

void FPGXDocsEditorModule::StartupModule()
{
	// EN: Skip tab registration, disk scanning, and directory watchers in commandlets or headless runs without Slate
	// ES: Omitir registro de tabs, escaneo de disco y watchers en commandlets o ejecucion headless sin Slate
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocsEditor: Skipped UI/watcher startup (commandlet or uninitialized Slate)"));
		return;
	}

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocsEditor: Module starting..."));

	// EN: Register the Documentation Viewer NomadTab / ES: Registrar el NomadTab del visor de documentacion
	FPGXDocsTabSpawner::Register();

	// EN: Start file watcher if live reload enabled / ES: Iniciar file watcher si live reload esta habilitado
	const UPGXDocsSettings* Settings = UPGXDocsSettings::Get();
	if (Settings && Settings->bEnableLiveReload)
	{
		FDocSystem::Get().Initialize();
		GDocWatcher = MakeUnique<FDocWatcher>();
		GDocWatcher->Start(FDocSystem::Get().GetRegistry().GetDocRootPaths());
	}

	GbDocsEditorInitialized = true;
	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocsEditor: Module started — Documentation tab registered"));
}

void FPGXDocsEditorModule::ShutdownModule()
{
	if (!GbDocsEditorInitialized)
	{
		return;
	}

	// EN: 1. Stop file watcher first so no callbacks fire during teardown
	// ES: 1. Detener file watcher primero para que no disparen callbacks durante el cierre
	if (GDocWatcher.IsValid())
	{
		GDocWatcher->Stop();
		GDocWatcher.Reset();
	}

	// EN: 2. Unregister NomadTab (closes open SDocWindow instances while FDocSystem is still alive)
	// ES: 2. Desregistrar NomadTab (cierra ventanas SDocWindow abiertas mientras FDocSystem sigue vivo)
	FPGXDocsTabSpawner::Unregister();

	// EN: 3. Shut down FDocSystem after UI widgets have detached
	// ES: 3. Apagar FDocSystem despues de que los widgets UI se hayan desvinculado
	FDocSystem::Get().Shutdown();

	GbDocsEditorInitialized = false;
	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocsEditor: Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXDocsEditorModule, PGXDocsEditor)

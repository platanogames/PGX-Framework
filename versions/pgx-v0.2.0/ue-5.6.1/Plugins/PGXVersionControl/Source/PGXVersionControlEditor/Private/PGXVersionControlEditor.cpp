// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXVersionControlEditor.h"
#include "Logging/PGXLogMacros.h"
#include "Inspector/FPGXVersionControlInspectorTabSpawner.h"
#include "Framework/Application/SlateApplication.h"

#define LOCTEXT_NAMESPACE "FPGXVersionControlEditorModule"

PGX_DEFINE_PLUGIN_LOG(VersionControl);

void FPGXVersionControlEditorModule::StartupModule()
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGXVersionControlEditor: Skipping inspector tab registration in headless/commandlet mode."));
		return;
	}

	// EN: Register NomadTab spawner (before SystemObserver in PGXEditorTools)
	// ES: Registrar spawner NomadTab (antes de SystemObserver en PGXEditorTools)
	FPGXVersionControlInspectorTabSpawner::Register();
	bTabRegistered = true;

	PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGXVersionControlEditor: Module started — Inspector tab registered."));
}

void FPGXVersionControlEditorModule::ShutdownModule()
{
	// EN: Unregister NomadTab spawner safely only if registered and Slate is active
	// ES: Desregistrar spawner NomadTab de forma segura solo si se registro y Slate esta activo
	if (bTabRegistered)
	{
		if (FSlateApplication::IsInitialized())
		{
			FPGXVersionControlInspectorTabSpawner::Unregister();
		}
		bTabRegistered = false;
	}

	PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGXVersionControlEditor: Module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXVersionControlEditorModule, PGXVersionControlEditor)

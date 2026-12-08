// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXRegistryEditorModule.h"
#include "Inspector/FPGXRegistryValidationTabSpawner.h"
#include "Framework/Application/SlateApplication.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogPGXRegistryEditor);

#define LOCTEXT_NAMESPACE "PGXRegistryEditor"

void FPGXRegistryEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		FPGXRegistryValidationTabSpawner::Register();
	}
}

void FPGXRegistryEditorModule::ShutdownModule()
{
	if (FSlateApplication::IsInitialized())
	{
		FPGXRegistryValidationTabSpawner::Unregister();
	}
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXRegistryEditorModule, PGXRegistryEditor)

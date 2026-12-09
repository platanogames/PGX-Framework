// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAIEditor.h"
#include "Inspector/SPGXAIInspector.h"
#include "Framework/Application/SlateApplication.h"
#include "Modules/ModuleManager.h"

void FPGXAIEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXAIInspector::RegisterTabSpawner();
	}
}

void FPGXAIEditorModule::ShutdownModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXAIInspector::UnregisterTabSpawner();
	}
}

IMPLEMENT_MODULE(FPGXAIEditorModule, PGXAIEditor)

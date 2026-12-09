// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXVehiclesEditor.h"
#include "Inspector/SPGXVehiclesInspector.h"
#include "Framework/Application/SlateApplication.h"
#include "Modules/ModuleManager.h"

void FPGXVehiclesEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXVehiclesInspector::RegisterTabSpawner();
	}
}

void FPGXVehiclesEditorModule::ShutdownModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXVehiclesInspector::UnregisterTabSpawner();
	}
}

IMPLEMENT_MODULE(FPGXVehiclesEditorModule, PGXVehiclesEditor)

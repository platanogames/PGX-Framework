// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXGameFlowEditor.h"
#include "Inspector/SPGXGameFlowInspector.h"
#include "Framework/Application/SlateApplication.h"

void FPGXGameFlowEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXGameFlowInspector::RegisterTabSpawner();
		bTabSpawnerRegistered = true;
	}
}

void FPGXGameFlowEditorModule::ShutdownModule()
{
	if (bTabSpawnerRegistered)
	{
		if (FSlateApplication::IsInitialized())
		{
			SPGXGameFlowInspector::UnregisterTabSpawner();
		}
		bTabSpawnerRegistered = false;
	}
}

IMPLEMENT_MODULE(FPGXGameFlowEditorModule, PGXGameFlowEditor)

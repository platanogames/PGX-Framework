// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXMGOSEditor.h"
#include "Inspector/SPGXMGOSInspector.h"
#include "Framework/Application/SlateApplication.h"

void FPGXMGOSEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXMGOSInspector::RegisterTabSpawner();
	}
}

void FPGXMGOSEditorModule::ShutdownModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXMGOSInspector::UnregisterTabSpawner();
	}
}

IMPLEMENT_MODULE(FPGXMGOSEditorModule, PGXMGOSEditor)

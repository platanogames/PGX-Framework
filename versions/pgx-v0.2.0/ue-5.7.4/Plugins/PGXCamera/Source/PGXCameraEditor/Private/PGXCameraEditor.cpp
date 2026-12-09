// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXCameraEditor.h"
#include "Panel/FPGXCameraPanelTabSpawner.h"
#include "Framework/Application/SlateApplication.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FPGXCameraEditorModule, PGXCameraEditor)

void FPGXCameraEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		FPGXCameraPanelTabSpawner::Register();
	}
}

void FPGXCameraEditorModule::ShutdownModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		FPGXCameraPanelTabSpawner::Unregister();
	}
}

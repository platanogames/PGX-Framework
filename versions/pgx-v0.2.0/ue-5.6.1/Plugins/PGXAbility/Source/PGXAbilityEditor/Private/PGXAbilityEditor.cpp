// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilityEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "Panel/FPGXAbilityPanelTabSpawner.h"

#define LOCTEXT_NAMESPACE "FPGXAbilityEditorModule"

void FPGXAbilityEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		FPGXAbilityPanelTabSpawner::Register();
	}
}

void FPGXAbilityEditorModule::ShutdownModule()
{
	FPGXAbilityPanelTabSpawner::Unregister();
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXAbilityEditorModule, PGXAbilityEditor)

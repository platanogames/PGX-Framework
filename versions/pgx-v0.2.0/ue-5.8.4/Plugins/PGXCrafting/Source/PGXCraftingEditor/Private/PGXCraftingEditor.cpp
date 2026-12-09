// Copyright PGX Framework. All Rights Reserved.

#include "PGXCraftingEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "Inspector/SPGXCraftingInspector.h"
#include "Misc/App.h"

void FPGXCraftingEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXCraftingInspector::RegisterTabSpawner();
		bTabSpawnerRegistered = true;
	}
}

void FPGXCraftingEditorModule::ShutdownModule()
{
	if (bTabSpawnerRegistered)
	{
		SPGXCraftingInspector::UnregisterTabSpawner();
		bTabSpawnerRegistered = false;
	}
}

IMPLEMENT_MODULE(FPGXCraftingEditorModule, PGXCraftingEditor)

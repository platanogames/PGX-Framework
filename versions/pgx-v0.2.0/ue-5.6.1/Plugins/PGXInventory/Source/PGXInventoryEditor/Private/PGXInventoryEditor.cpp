// Copyright PGX Framework. All Rights Reserved.

#include "PGXInventoryEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "Panel/FPGXInventoryPanelTabSpawner.h"

#define LOCTEXT_NAMESPACE "PGXInventory"

IMPLEMENT_MODULE(FPGXInventoryEditorModule, PGXInventoryEditor)

void FPGXInventoryEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		FPGXInventoryPanelTabSpawner::Register();
		bTabRegistered = true;
	}
}

void FPGXInventoryEditorModule::ShutdownModule()
{
	if (bTabRegistered)
	{
		FPGXInventoryPanelTabSpawner::Unregister();
		bTabRegistered = false;
	}
}

#undef LOCTEXT_NAMESPACE

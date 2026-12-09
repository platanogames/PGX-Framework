// Copyright PGX Framework. All Rights Reserved.

#include "PGXTradeEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "Inspector/SPGXTradeInspector.h"

void FPGXTradeEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXTradeInspector::RegisterTabSpawner();
		bTabSpawnerRegistered = true;
	}
}

void FPGXTradeEditorModule::ShutdownModule()
{
	if (bTabSpawnerRegistered)
	{
		SPGXTradeInspector::UnregisterTabSpawner();
		bTabSpawnerRegistered = false;
	}
}

IMPLEMENT_MODULE(FPGXTradeEditorModule, PGXTradeEditor)

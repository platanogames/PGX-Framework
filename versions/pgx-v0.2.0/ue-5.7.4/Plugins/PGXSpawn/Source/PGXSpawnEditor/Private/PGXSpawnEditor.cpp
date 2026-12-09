// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "Inspector/SPGXSpawnInspector.h"

void FPGXSpawnEditorModule::StartupModule()
{
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXSpawnInspector::RegisterTabSpawner();
		bTabSpawnerRegistered = true;
	}
}

void FPGXSpawnEditorModule::ShutdownModule()
{
	if (bTabSpawnerRegistered)
	{
		SPGXSpawnInspector::UnregisterTabSpawner();
		bTabSpawnerRegistered = false;
	}
}

IMPLEMENT_MODULE(FPGXSpawnEditorModule, PGXSpawnEditor)

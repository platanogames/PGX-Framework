// Copyright PGX Framework. All Rights Reserved.

#include "PGXInteractionEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "Inspector/SPGXInteractionPanel.h"

void FPGXInteractionEditorModule::StartupModule()
{
	// EN: Register NomadTab spawner only in interactive Editor sessions (never in commandlets).
	// ES: Registrar el spawner del NomadTab solo en sesiones Editor interactivas (nunca en commandlets).
	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		SPGXInteractionPanel::RegisterTabSpawner();
		bTabSpawnerRegistered = true;
	}
}

void FPGXInteractionEditorModule::ShutdownModule()
{
	if (bTabSpawnerRegistered)
	{
		SPGXInteractionPanel::UnregisterTabSpawner();
		bTabSpawnerRegistered = false;
	}
}

IMPLEMENT_MODULE(FPGXInteractionEditorModule, PGXInteractionEditor)

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "PGXLogMacros.h"

PGX_DECLARE_PLUGIN_LOG_API(PGXVERSIONCONTROLEDITOR_API, VersionControl);

/**
 * EN: PGXVersionControlEditor module. Git overlay with changelist grouping for organized commits.
 * ES: Modulo PGXVersionControlEditor. Overlay Git con agrupacion de changelists para commits organizados.
 */
class FPGXVersionControlEditorModule : public IModuleInterface
{
public:
	void StartupModule() override;
	void ShutdownModule() override;

private:
	bool bTabRegistered = false;
};

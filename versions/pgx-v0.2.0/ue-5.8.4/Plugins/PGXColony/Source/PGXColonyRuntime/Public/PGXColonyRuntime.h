// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"
#include "Logging/PGXLogMacros.h"

PGX_DECLARE_LOG_CATEGORY(PGXCOLONYRUNTIME_API, LogPGXColony);

/**
 * EN: Module bootstrap for PGXColonyRuntime. The colony-state framework lives here:
 *     survivor / settlement / role / task / need primitives + subsystem registry. Detailed
 *     surface owned by `UPGXColonySubsystem` and the data-driven `UPGXColonyConfig` /
 *     `UPGXColonySettings` resolution chain.
 * ES: Bootstrap del modulo PGXColonyRuntime. El framework de estado de colonia vive aqui.
 */
class FPGXColonyRuntimeModule : public IModuleInterface
{
public:
	void StartupModule() override;
	void ShutdownModule() override;
};

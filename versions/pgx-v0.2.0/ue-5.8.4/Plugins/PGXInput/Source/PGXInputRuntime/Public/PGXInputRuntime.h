// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Logging/PGXLogMacros.h"
#include "Modules/ModuleManager.h"

/**
 * EN: Shared log category for the PGXInputRuntime module.
 * ES: Categoria de log compartida para el modulo PGXInputRuntime.
 */
PGX_DECLARE_LOG_CATEGORY(PGXINPUTRUNTIME_API, LogPGXInput);

/**
 * EN: PGXInput runtime module interface.
 *     Provides input abstraction over Enhanced Input with context management,
 *     device detection, and input buffering.
 *
 * ES: Interfaz del modulo runtime de PGXInput.
 *     Proporciona abstraccion de input sobre Enhanced Input con gestion de contextos,
 *     deteccion de dispositivos y buffering de input.
 */
class FPGXInputRuntimeModule : public IModuleInterface
{
public:
	/** EN: Called when the module is loaded into memory / ES: Se llama cuando el modulo se carga en memoria */
	void StartupModule() override;

	/** EN: Called when the module is unloaded from memory / ES: Se llama cuando el modulo se descarga de memoria */
	void ShutdownModule() override;
};

// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

PGXINVENTORYRUNTIME_API DECLARE_LOG_CATEGORY_EXTERN(LogPGXInventory, Log, All);

/**
 * EN: PGXInventory runtime module.
 *     Data-driven item and inventory system with components and containers.
 *     Provides item definitions, instanced items, inventory management,
 *     and container actors.
 *
 * ES: Modulo runtime de PGXInventory.
 *     Sistema de items e inventario data-driven con componentes y contenedores.
 *     Proporciona definiciones de items, items instanciados, gestion de inventario
 *     y actores contenedores.
 */
class FPGXInventoryRuntimeModule : public IModuleInterface
{
public:
	/** EN: Called when the module is loaded into memory / ES: Se llama cuando el modulo se carga en memoria */
	void StartupModule() override;

	/** EN: Called when the module is unloaded from memory / ES: Se llama cuando el modulo se descarga de memoria */
	void ShutdownModule() override;
};

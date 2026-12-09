// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once

#include "CoreMinimal.h"
#include "Logging/PGXLogMacros.h"
#include "Modules/ModuleManager.h"

/** EN: Shared log category for the entire PGXAbilityRuntime module. / ES: Categoria de log compartida para todo el modulo PGXAbilityRuntime. */
PGX_DECLARE_LOG_CATEGORY(PGXABILITYRUNTIME_API, LogPGXAbility);

/**
 * EN: PGX Ability runtime module.
 *     Provides a facade layer over Unreal's Gameplay Ability System (GAS),
 *     encapsulating attributes, abilities, and effects behind the PGX API.
 *
 * ES: Modulo runtime de PGX Ability.
 *     Proporciona una capa facade sobre el Gameplay Ability System (GAS) de Unreal.
 */
class FPGXAbilityRuntimeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};

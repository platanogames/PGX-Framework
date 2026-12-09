// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

/**
 * EN: Native gameplay tags for the PGX LevelFlow System.
 *     Declared with PGXLOADINGRUNTIME_API for cross-DLL visibility and defined via
 *     UE_DEFINE_GAMEPLAY_TAG in Private/Tags/PGXLevelFlowTags.cpp.
 *     Level tags identify loadable levels; State tags reflect transition status.
 *     Ownership: LevelFlow system. State tags fixed, not dev-extensible.
 * ES: Tags nativos de gameplay para el Sistema LevelFlow de PGX.
 *     Declarados con PGXLOADINGRUNTIME_API para visibilidad cross-DLL y definidos
 *     via UE_DEFINE_GAMEPLAY_TAG en Private/Tags/PGXLevelFlowTags.cpp.
 *     Tags de nivel identifican niveles cargables; tags de estado reflejan status de transicion.
 */

// -- State tags (transition pipeline states) --
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_LevelFlow_State_Idle;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_LevelFlow_State_Loading;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_LevelFlow_State_PostLoad;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_LevelFlow_State_Complete;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_LevelFlow_State_Failed;

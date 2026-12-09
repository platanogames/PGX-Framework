// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

/**
 * EN: Native gameplay tags for the PGX Loading Screen System.
 *     Declared with PGXLOADINGRUNTIME_API for cross-DLL visibility and defined via
 *     UE_DEFINE_GAMEPLAY_TAG in Private/Tags/PGXLoadingTags.cpp.
 *     Context tags trigger loading by scenario; State tags reflect loading screen status.
 *     Ownership: Loading system. Context tags dev-extensible, State tags fixed.
 * ES: Tags nativos de gameplay para el Sistema de Pantalla de Carga PGX.
 *     Declarados con PGXLOADINGRUNTIME_API para visibilidad cross-DLL y definidos
 *     via UE_DEFINE_GAMEPLAY_TAG en Private/Tags/PGXLoadingTags.cpp.
 *     Tags de contexto activan la carga por escenario; tags de estado reflejan el status.
 */

// -- Context tags (trigger loading by context) --
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_Context_Default;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_Context_LevelTransition;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_Context_NetworkWait;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_Context_Streaming;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_Context_Initialization;

// -- State tags (current loading screen state) --
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_State_Idle;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_State_Active;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_State_WaitingClose;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_State_Complete;

// -- PSO bridge tags (owned by Loading listener; broadcast by PSO via message bus) --
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_PSO_State;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_PSO_Progress;
extern PGXLOADINGRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_PSO_Complete;

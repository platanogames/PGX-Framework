// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"

// EN: Framework-owned canonical GameFlow lifecycle states.
//     Projects may extend PGX.GameFlow.State.* but must not replace these states.
//     Exported via PGXGAMEFLOWRUNTIME_API so L2/Tool modules resolve tags across DLLs.
// ES: Estados canonicos de ciclo de vida GameFlow propiedad del framework.
//     Los proyectos pueden extender PGX.GameFlow.State.* pero no reemplazar estos estados.
//     Exportados via PGXGAMEFLOWRUNTIME_API para que otros modulos resuelvan entre DLLs.

extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_Boot;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_MainMenu;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_Loading;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_InWorld;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_Paused;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_Sleeping;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_Cinematic;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_State_Shutdown;

// EN: Canonical GameFlow channel tags for cross-module bridge payloads.
// ES: Tags canonicos de canales GameFlow para payloads bridge entre modulos.

extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_Global;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_UI;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_Characters;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_AI;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_Cameras;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_Systems;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_LevelLogic;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_Channel_Actors;

// EN: Metadata tags for transition-source classification carried in bridge payloads.
// ES: Tags de metadata para clasificar el origen de transiciones en payloads bridge.

extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource_Player;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource_System;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource_Save_Restore;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource_Console;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource_Editor;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource_Project;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_GameFlow_TransitionSource_Debug;

// EN: Loading -> GameFlow command channels. Declared in GameFlow to avoid a reverse L2 dependency from GameFlow to Loading.
// ES: Canales de comando Loading -> GameFlow. Declarados en GameFlow para evitar dependencia L2 inversa.
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_GameFlow_SetState;
extern PGXGAMEFLOWRUNTIME_API FNativeGameplayTag TAG_PGX_Loading_GameFlow_Revert;

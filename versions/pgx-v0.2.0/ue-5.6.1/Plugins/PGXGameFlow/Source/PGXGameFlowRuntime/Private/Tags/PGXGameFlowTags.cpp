// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Tags/PGXGameFlowTags.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State, "PGX.GameFlow.State");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_Boot, "PGX.GameFlow.State.Boot");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_MainMenu, "PGX.GameFlow.State.MainMenu");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_Loading, "PGX.GameFlow.State.Loading");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_InWorld, "PGX.GameFlow.State.InWorld");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_Paused, "PGX.GameFlow.State.Paused");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_Sleeping, "PGX.GameFlow.State.Sleeping");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_Cinematic, "PGX.GameFlow.State.Cinematic");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_State_Shutdown, "PGX.GameFlow.State.Shutdown");

UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel, "PGX.GameFlow.Channel");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_Global, "PGX.GameFlow.Channel.Global");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_UI, "PGX.GameFlow.Channel.UI");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_Characters, "PGX.GameFlow.Channel.Characters");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_AI, "PGX.GameFlow.Channel.AI");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_Cameras, "PGX.GameFlow.Channel.Cameras");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_Systems, "PGX.GameFlow.Channel.Systems");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_LevelLogic, "PGX.GameFlow.Channel.LevelLogic");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_Channel_Actors, "PGX.GameFlow.Channel.Actors");

UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource, "PGX.GameFlow.TransitionSource");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource_Player, "PGX.GameFlow.TransitionSource.Player");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource_System, "PGX.GameFlow.TransitionSource.System");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource_Save_Restore, "PGX.GameFlow.TransitionSource.Save.Restore");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource_Console, "PGX.GameFlow.TransitionSource.Console");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource_Editor, "PGX.GameFlow.TransitionSource.Editor");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource_Project, "PGX.GameFlow.TransitionSource.Project");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_GameFlow_TransitionSource_Debug, "PGX.GameFlow.TransitionSource.Debug");

UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Loading_GameFlow_SetState, "PGX.Loading.GameFlow.SetState");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Loading_GameFlow_Revert, "PGX.Loading.GameFlow.Revert");

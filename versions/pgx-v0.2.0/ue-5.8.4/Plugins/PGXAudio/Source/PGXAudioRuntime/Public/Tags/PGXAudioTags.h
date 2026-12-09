// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "NativeGameplayTags.h"

/**
 * EN: Native gameplay tags for the PGX Audio System.
 *     Exported with PGXAUDIORUNTIME_API for safe cross-DLL linkage.
 *     Definitions live in Private/Tags/PGXAudioTags.cpp.
 *     Ownership: Audio system. Channel/Profile dev-extensible; Event/Mix/Backend fixed.
 *
 * ES: Tags nativos de gameplay para el Sistema PGX Audio.
 *     Exportados con PGXAUDIORUNTIME_API para enlace seguro entre DLLs.
 *     Definiciones en Private/Tags/PGXAudioTags.cpp.
 */

// -- Channel tags --
// EN: Audio channels for volume control and routing / ES: Canales de audio para control de volumen y enrutamiento
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Channel_Master;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Channel_Music;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Channel_SFX;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Channel_Voice;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Channel_Ambient;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Channel_UI;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Channel_Dialogue;

// -- Profile tags --
// EN: Audio playback profiles / ES: Perfiles de reproduccion de audio
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Profile_Default;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Profile_UI;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Profile_SFX3D;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Profile_SFXAttached;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Profile_Ambient3D;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Profile_Voice3D;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Profile_Music;

// -- Mix layer tags --
// EN: 5-layer mix model identifiers / ES: Identificadores del modelo de mezcla de 5 capas
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Mix_Layer_DefaultBase;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Mix_Layer_Level;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Mix_Layer_Ducking;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Mix_Layer_LoadingScreen;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Mix_Layer_User;

// -- Dialogue priority tags --
// EN: Priority levels for dialogue queue / ES: Niveles de prioridad para cola de dialogo
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Dialogue_Priority_Low;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Dialogue_Priority_Normal;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Dialogue_Priority_High;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Dialogue_Priority_Critical;

// -- Backend tags --
// EN: Backend type identifiers / ES: Identificadores de tipo de backend
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Backend_Legacy;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Backend_Modulation;

// -- Event tags --
// EN: Audio event categories for history tracking / ES: Categorias de eventos de audio para seguimiento de historial
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_Play;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_Stop;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_VolumeChanged;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_MuteChanged;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_MusicTransition;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_BackendSwitched;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_PoolExhausted;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_DuckingActivated;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_DuckingDeactivated;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_MixLayerChanged;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_DialoguePlayed;
extern PGXAUDIORUNTIME_API FNativeGameplayTag TAG_PGX_Audio_Event_DialogueInterrupted;

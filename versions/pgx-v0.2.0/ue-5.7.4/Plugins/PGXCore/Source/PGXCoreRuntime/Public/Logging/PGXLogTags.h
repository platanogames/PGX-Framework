// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once
#include "NativeGameplayTags.h"

/**
 * EN: Native gameplay tags for the PGX Log Subsystem.
 *     Using UE_DECLARE_GAMEPLAY_TAG_EXTERN / UE_DEFINE_GAMEPLAY_TAG pattern.
 *     Definitions in Private/Tags/PGXLogTags.cpp.
 *     Used for filtering, categorization, and Config DA profile matching.
 *     Ownership: Log system. Not dev-extensible.
 * ES: Tags nativos de gameplay para el PGX Log Subsystem.
 *     Usando patron UE_DECLARE_GAMEPLAY_TAG_EXTERN / UE_DEFINE_GAMEPLAY_TAG.
 *     Definiciones en Private/Tags/PGXLogTags.cpp.
 *     Usados para filtrado, categorizacion y matching de perfiles de Config DA.
 */

// EN: Log verbosity level tags / ES: Tags de nivel de verbosity de log
// Detailed trace logging
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Verbose;
// Development diagnostics
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Debug;
// Operational messages
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Info;
// Potential issues
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Warning;
// Errors needing attention
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Error;
// Unrecoverable errors
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Fatal;

// EN: Log context tags (what system generated the log) / ES: Tags de contexto de log (que sistema genero el log)
// Core framework logs
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Context_Core;
// Editor tool logs
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Context_Editor;
// Gameplay system logs
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Context_Gameplay;
// File/network IO logs
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Context_IO;
// Multiplayer/online logs
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Context_Network;

// ═══════════════════════════════════════════════════════════════
// EN: Log Domain Tags — identify which PGX subsystem produced the log entry.
//     Used by the polymorphic Log Viewer to select domain-specific renderers.
//     Hierarchy: PGX.Log.Domain.{System}
//     Ownership: Log system. Not dev-extensible (devs create UPGXLogDomainConfig DAs instead).
//
// ES: Tags de Dominio de Log — identifican cual subsistema PGX produjo la entrada.
//     Usados por el Log Viewer polimorfico para seleccionar renderers especificos de dominio.
//     Jerarquia: PGX.Log.Domain.{Sistema}
//     Propiedad: Sistema Log. No extensible por devs (devs crean DAs UPGXLogDomainConfig).
// ═══════════════════════════════════════════════════════════════

extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_Audio;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_Save;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_GameFlow;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_PSO;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_LevelFlow;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_Loading;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_Profile;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_MGOS;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_DataRegistry;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_Construction;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_Message;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_EventHandler;
extern PGXCORERUNTIME_API FNativeGameplayTag TAG_PGX_Log_Domain_Generic;

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "NativeGameplayTags.h"

// EN: Native gameplay tags owned by PGXUI. Registered as the canonical PGXUI GameplayTag structure.
//     All exported declarations use extern PGXUIRUNTIME_API FNativeGameplayTag to guarantee safe cross-DLL linkage.
//
// ES: Tags nativos de gameplay propiedad de PGXUI. Registrados como estructura canonica de PGXUI.

// ============================================================
// Compatibility leaves
// ============================================================
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Default;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Info;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_View_Default;

// ============================================================
// Canonical tag tree
// ============================================================

// --- Root anchor ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI;

// --- Context branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Context;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Context_State;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Context_State_Active;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Context_State_Suspended;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Context_Scope;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Context_Scope_Game;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Context_Scope_Editor;

// --- Screen branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Type;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Type_Default;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Layer;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Layer_HUD;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Layer_Menu;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Layer_Modal;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_State;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_State_Open;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_State_Closed;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Result;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Result_Confirmed;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Screen_Result_Cancelled;

// --- Notification branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Category;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Category_Default;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Priority;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Priority_Low;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Priority_Normal;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Priority_High;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_State;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_State_Queued;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_State_Dismissed;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Source;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Notification_Source_System;

// --- WidgetPool branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_WidgetPool;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_WidgetPool_Type;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_WidgetPool_Type_Default;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_WidgetPool_State;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_WidgetPool_State_Available;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_WidgetPool_State_Acquired;

// --- View branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_View;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_View_Source;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_View_Source_Default;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_View_Binding;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_View_Binding_Default;

// --- Loading branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Loading;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Loading_State;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Loading_State_Idle;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Loading_State_InProgress;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Loading_State_Complete;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Loading_Source;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Loading_Source_LevelChange;

// --- Theme branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Theme;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Theme_Token;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Theme_Token_Default;

// --- Accessibility branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Accessibility;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Accessibility_Profile;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Accessibility_Profile_Default;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Accessibility_Violation;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Accessibility_Violation_MissingLabel;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Accessibility_Violation_LowContrast;

// --- Suspension branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Suspension;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Suspension_Quiescent;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Suspension_Resumed;

// --- Provenance branch ---
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Provenance;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Provenance_Source;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Provenance_Source_Default;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Provenance_Outcome;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Provenance_Outcome_Success;
extern PGXUIRUNTIME_API FNativeGameplayTag TAG_PGX_UI_Provenance_Outcome_Failure;

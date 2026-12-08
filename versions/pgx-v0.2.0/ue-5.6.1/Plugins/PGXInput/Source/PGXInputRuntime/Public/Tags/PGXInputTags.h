// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

/**
 * EN: Native gameplay tags owned by PGXInput. Use RequestGameplayTag for cross-module runtime lookup.
 * ES: Tags nativos propiedad de PGXInput. Usar RequestGameplayTag para lookup runtime cross-module.
 */

// -- Context tags --
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Context_Default;
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Context_Menu;
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Context_Gameplay;

// -- Action tags --
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Action_Move;
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Action_Look;
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Action_Jump;

// -- Device tags --
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Device_KeyboardMouse;
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Device_Gamepad;
extern PGXINPUTRUNTIME_API FNativeGameplayTag TAG_PGX_Input_Device_Touch;

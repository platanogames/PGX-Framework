// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

/** EN: Native tags owned by PGXCrafting / ES: Tags nativos propiedad de PGXCrafting */
extern PGXCRAFTINGRUNTIME_API FNativeGameplayTag TAG_PGX_Crafting_Recipe_Default;
extern PGXCRAFTINGRUNTIME_API FNativeGameplayTag TAG_PGX_Crafting_Category_Generic;
extern PGXCRAFTINGRUNTIME_API FNativeGameplayTag TAG_PGX_Crafting_Resource_Input;
extern PGXCRAFTINGRUNTIME_API FNativeGameplayTag TAG_PGX_Crafting_Resource_Output;
extern PGXCRAFTINGRUNTIME_API FNativeGameplayTag TAG_PGX_Crafting_Event_Changed;

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
extern PGXCRAFTINGRUNTIME_API FNativeGameplayTag TAG_PGX_Crafting_Source_Automation;
#endif
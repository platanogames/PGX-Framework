// Copyright PGX Framework. All Rights Reserved.

#include "Tags/PGXCraftingTags.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Crafting_Recipe_Default, "PGX.Crafting.Recipe.Default");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Crafting_Category_Generic, "PGX.Crafting.Category.Generic");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Crafting_Resource_Input, "PGX.Crafting.Resource.Input");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Crafting_Resource_Output, "PGX.Crafting.Resource.Output");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Crafting_Event_Changed, "PGX.Crafting.Event.Changed");

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Crafting_Source_Automation, "PGX.Crafting.Source.Automation");
#endif
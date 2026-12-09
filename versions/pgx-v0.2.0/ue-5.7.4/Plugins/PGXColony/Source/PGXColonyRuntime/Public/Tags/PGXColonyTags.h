// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

// EN: Native gameplay tags for the PGX Colony system. Development Preview declares the canonical
//     branches that PGXColony owns. Definitions in Private/Tags/PGXColonyTags.cpp via
//     UE_DEFINE_GAMEPLAY_TAG. Branches:
//
//       PGX.Colony                       - root branch
//       PGX.Colony.Role                  - role categorization
//       PGX.Colony.Role.Worker
//       PGX.Colony.Role.Scout
//       PGX.Colony.Role.Leader
//       PGX.Colony.Task                  - task categorization
//       PGX.Colony.Task.Idle
//       PGX.Colony.Task.Gather
//       PGX.Colony.Task.Build
//       PGX.Colony.Need                  - need categorization
//       PGX.Colony.Need.Hunger
//       PGX.Colony.Need.Rest
//       PGX.Colony.Need.Social
//       PGX.Colony.Event                 - event categorization
//       PGX.Colony.Event.Recruitment
//       PGX.Colony.Event.Conflict
//
// ES: Tags nativos de gameplay para el sistema PGXColony. Development Preview declara las ramas
//     canonicas que PGXColony posee.

extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony;

extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Role;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Role_Worker;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Role_Scout;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Role_Leader;

extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Task;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Task_Idle;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Task_Gather;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Task_Build;

extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Need;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Need_Hunger;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Need_Rest;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Need_Social;

extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Event;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Event_Recruitment;
extern PGXCOLONYRUNTIME_API FNativeGameplayTag TAG_PGX_Colony_Event_Conflict;

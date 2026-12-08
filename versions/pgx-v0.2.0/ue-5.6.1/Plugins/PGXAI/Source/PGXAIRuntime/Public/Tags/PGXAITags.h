// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

// EN: Native gameplay tags for the PGX AI system. Development Preview declares the canonical
//     branches that PGXAI owns. Definitions in Private/Tags/PGXAITags.cpp via UE_DEFINE_GAMEPLAY_TAG.
//     Branches:
//       PGX.AI                        - root branch
//       PGX.AI.Perception             - stimulus categorization
//       PGX.AI.Perception.Sight
//       PGX.AI.Perception.Hearing
//       PGX.AI.Perception.Damage
//       PGX.AI.Alert                  - alert/detection state surfaces
//       PGX.AI.Alert.Calm
//       PGX.AI.Alert.Investigating
//       PGX.AI.Alert.Combat
//       PGX.AI.Squad                  - squad coordination surfaces
//       PGX.AI.Squad.Member
//       PGX.AI.Squad.Leader
//       PGX.AI.Task                   - task execution surfaces
//       PGX.AI.Task.Idle
//       PGX.AI.Task.Patrol
//       PGX.AI.Task.Engage
//
// ES: Tags nativos de gameplay para el sistema PGXAI. Development Preview declara las ramas
//     canonicas que PGXAI posee.

extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI;

extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Perception;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Perception_Sight;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Perception_Hearing;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Perception_Damage;

extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Alert;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Alert_Calm;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Alert_Investigating;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Alert_Combat;

extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Squad;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Squad_Member;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Squad_Leader;

extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Task;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Task_Idle;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Task_Patrol;
extern PGXAIRUNTIME_API FNativeGameplayTag TAG_PGX_AI_Task_Engage;

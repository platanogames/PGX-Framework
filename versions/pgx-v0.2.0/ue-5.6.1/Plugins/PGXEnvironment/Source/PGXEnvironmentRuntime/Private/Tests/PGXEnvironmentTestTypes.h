// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXEnvironmentSubsystem.h"
#include "PGXEnvironmentTypes.h"
#include "PGXEnvironmentTestTypes.generated.h"

/**
 * EN: Override subsystem used under RAII test guard to verify Class Override yielding.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXEnvironmentTestOverrideSubsystem : public UPGXEnvironmentSubsystem
{
	GENERATED_BODY()

public:
	inline static bool bAllowTestOverrideCreation = false;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override
	{
		return bAllowTestOverrideCreation && Super::ShouldCreateSubsystem(Outer);
	}
};

/**
 * EN: UObject receiver verifying BlueprintAssignable OnZoneSeverityChanged dispatch.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXEnvironmentTestEventReceiver : public UObject
{
	GENERATED_BODY()

public:
	struct FEventRecord
	{
		FGameplayTag ZoneTag;
		FGameplayTag VariableTag;
		EPGXEnvironmentSeverity Prev = EPGXEnvironmentSeverity::None;
		EPGXEnvironmentSeverity Next = EPGXEnvironmentSeverity::None;
	};

	TArray<FEventRecord> Events;

	UFUNCTION()
	void HandleSeverityChanged(
		FGameplayTag ZoneTag,
		FGameplayTag VariableTag,
		EPGXEnvironmentSeverity PrevSeverity,
		EPGXEnvironmentSeverity NewSeverity)
	{
		Events.Add({ ZoneTag, VariableTag, PrevSeverity, NewSeverity });
	}
};

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXEnvironmentTypes.h"
#include "PGXEnvironmentBlueprintLibrary.generated.h"

/**
 * EN: Canonical Blueprint entry point for PGX Environment operations.
 *     Resolves UPGXEnvironmentSubsystem via FPGXSubsystemResolver so subclass
 *     overrides work seamlessly.
 *
 * ES: Punto de entrada Blueprint canonico para operaciones de PGX Environment.
 */
UCLASS()
class PGXENVIRONMENTRUNTIME_API UPGXEnvironmentBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "PGX|Environment", meta = (WorldContext = "WorldContextObject"))
	static FPGXEnvironmentResult RegisterZone(const UObject* WorldContextObject, FGameplayTag ZoneTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Environment", meta = (WorldContext = "WorldContextObject"))
	static FPGXEnvironmentResult UnregisterZone(const UObject* WorldContextObject, FGameplayTag ZoneTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Environment|Query", meta = (WorldContext = "WorldContextObject"))
	static bool IsZoneRegistered(const UObject* WorldContextObject, FGameplayTag ZoneTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Environment|Query", meta = (WorldContext = "WorldContextObject"))
	static TArray<FGameplayTag> GetRegisteredZoneTags(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|Environment", meta = (WorldContext = "WorldContextObject"))
	static FPGXEnvironmentResult ApplyVariableModifier(
		const UObject* WorldContextObject,
		FGameplayTag ZoneTag,
		FGameplayTag VariableTag,
		float Delta,
		const UObject* Source = nullptr);

	UFUNCTION(BlueprintPure, Category = "PGX|Environment|Query", meta = (WorldContext = "WorldContextObject"))
	static bool TryGetVariableValue(
		const UObject* WorldContextObject,
		FGameplayTag ZoneTag,
		FGameplayTag VariableTag,
		float& OutValue);

	UFUNCTION(BlueprintPure, Category = "PGX|Environment|Query", meta = (WorldContext = "WorldContextObject"))
	static bool TryGetVariableSeverity(
		const UObject* WorldContextObject,
		FGameplayTag ZoneTag,
		FGameplayTag VariableTag,
		EPGXEnvironmentSeverity& OutSeverity);

	UFUNCTION(BlueprintPure, Category = "PGX|Environment|Query", meta = (WorldContext = "WorldContextObject"))
	static bool HasActiveConfig(const UObject* WorldContextObject);
};

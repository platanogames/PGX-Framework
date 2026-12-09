// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXAbilityTypes.h"
#include "PGXAbilityBlueprintLibrary.generated.h"

class AActor;
class UGameplayAbility;
class UGameplayEffect;
class UPGXAbilityComponent;

/**
 * EN: Canonical Blueprint entry point for PGX Ability operations.
 *     Resolves UPGXAbilityComponent on target actors and forwards cleanly to the three GAS facades.
 *
 * ES: Punto de entrada Blueprint canonico para operaciones PGX Ability.
 */
UCLASS()
class PGXABILITYRUNTIME_API UPGXAbilityBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "PGX|Ability|Query")
	static UPGXAbilityComponent* FindAbilityComponent(const AActor* TargetActor);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	static FPGXAbilityResult GrantAbility(AActor* TargetActor, TSubclassOf<UGameplayAbility> AbilityClass, int32 Level, FPGXAbilityHandle& OutHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	static FPGXAbilityResult ActivateAbilityByTag(AActor* TargetActor, FGameplayTag AbilityTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	static FPGXAbilityResult RevokeAbility(AActor* TargetActor, const FPGXAbilityHandle& Handle);

	UFUNCTION(BlueprintPure, Category = "PGX|Ability|Query")
	static float GetAttributeValue(const AActor* TargetActor, FGameplayTag AttributeTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	static FPGXAbilityResult SetAttributeBaseValue(AActor* TargetActor, FGameplayTag AttributeTag, float NewValue);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	static FPGXAbilityResult ApplyEffectToActor(AActor* SourceActor, AActor* TargetActor, TSubclassOf<UGameplayEffect> EffectClass, float Level, FPGXEffectHandle& OutHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	static FPGXAbilityResult RemoveEffect(AActor* TargetActor, const FPGXEffectHandle& Handle);

	UFUNCTION(BlueprintPure, Category = "PGX|Ability|Query", meta = (WorldContext = "WorldContextObject"))
	static int32 GetTotalActiveAbilityCount(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|Ability|Query", meta = (WorldContext = "WorldContextObject"))
	static int32 GetRegisteredComponentCount(const UObject* WorldContextObject);
};

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once

#include "CoreMinimal.h"
#include "PGXAbilityTypes.h"
#include "UObject/Object.h"
#include "PGXAttributeFacade.generated.h"

class UAbilitySystemComponent;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FPGXOnSignificantAttributeChangedNative, FGameplayTag /*AttributeTag*/, float /*OldValue*/, float /*NewValue*/);

/**
 * EN: Clean API for reading, clamping, and modifying GAS attributes.
 *     Validates finiteness and authority on mutations and respects config clamp/significance policies.
 *
 * ES: API limpia para leer, clamplar y modificar atributos GAS.
 */
UCLASS(BlueprintType)
class PGXABILITYRUNTIME_API UPGXAttributeFacade : public UObject
{
	GENERATED_BODY()

public:
	UPGXAttributeFacade();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Attribute")
	float GetAttributeValue(FGameplayTag AttributeTag) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Attribute")
	float GetAttributeBaseValue(FGameplayTag AttributeTag) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Attribute")
	bool TryGetAttributeValue(FGameplayTag AttributeTag, float& OutValue) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Attribute")
	bool TryGetAttributeBaseValue(FGameplayTag AttributeTag, float& OutValue) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Attribute")
	FPGXAbilityResult SetAttributeBaseValue(FGameplayTag AttributeTag, float NewValue);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Attribute")
	FPGXAbilityResult ClampAttributeValue(FGameplayTag AttributeTag, float Min, float Max);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Attribute")
	bool HasAttribute(FGameplayTag AttributeTag) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Attribute")
	TArray<FPGXAttributeSnapshot> GetAttributeSnapshot() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Attribute")
	bool IsSignificantDelta(float OldValue, float NewValue) const;

	FPGXOnSignificantAttributeChangedNative OnSignificantAttributeChangedNative;

private:
	UAbilitySystemComponent* ResolveASC() const;
	float GetSignificanceThreshold() const;
};

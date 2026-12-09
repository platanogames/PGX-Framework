// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once

#include "CoreMinimal.h"
#include "PGXAbilityTypes.h"
#include "UObject/Object.h"
#include "PGXAbilityFacade.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;

/**
 * EN: Clean API for granting, activating, canceling, and querying gameplay abilities.
 *     Encapsulates UGameplayAbility lifecycle behind a PGX interface without exposing
 *     raw GAS handles or spec types to callers.
 *
 * ES: API limpia para conceder, activar, cancelar y consultar gameplay abilities.
 */
UCLASS(BlueprintType)
class PGXABILITYRUNTIME_API UPGXAbilityFacade : public UObject
{
	GENERATED_BODY()

public:
	UPGXAbilityFacade();

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	FPGXAbilityResult GrantAbility(TSubclassOf<UGameplayAbility> AbilityClass, int32 Level, FPGXAbilityHandle& OutHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	FPGXAbilityResult GrantAbilityWithTag(TSubclassOf<UGameplayAbility> AbilityClass, int32 Level, FGameplayTag IdentityTag, FPGXAbilityHandle& OutHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	FPGXAbilityResult RevokeAbility(const FPGXAbilityHandle& Handle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	FPGXAbilityResult ActivateAbilityByTag(FGameplayTag AbilityTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	FPGXAbilityResult ActivateAbilityByHandle(const FPGXAbilityHandle& Handle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	FPGXAbilityResult CancelAbility(const FPGXAbilityHandle& Handle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability")
	FPGXAbilityResult CancelAbilitiesByTag(FGameplayTag AbilityTag);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	bool IsAbilityGranted(FGameplayTag AbilityTag) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	bool IsAbilityActive(const FPGXAbilityHandle& Handle) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	TArray<FPGXAbilitySnapshot> GetGrantedAbilities() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	float GetCooldownRemaining(FGameplayTag AbilityTag) const;

private:
	UAbilitySystemComponent* ResolveASC() const;
	float ComputeSpecCooldownRemaining(const UAbilitySystemComponent* ASC, const struct FGameplayAbilitySpec& Spec) const;
};

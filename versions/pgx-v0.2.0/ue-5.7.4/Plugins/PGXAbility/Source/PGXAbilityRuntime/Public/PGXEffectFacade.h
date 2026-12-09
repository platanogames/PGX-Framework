// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once

#include "CoreMinimal.h"
#include "PGXAbilityTypes.h"
#include "UObject/Object.h"
#include "PGXEffectFacade.generated.h"

class UAbilitySystemComponent;
class UGameplayEffect;
class UPGXAbilityComponent;

/**
 * EN: Clean API for applying, removing, and querying gameplay effects.
 *     Enforces authority, finiteness, stack cap policy, instant-effect rejection detection,
 *     and bounded history recording.
 *
 * ES: API limpia para aplicar, remover y consultar gameplay effects.
 */
UCLASS(BlueprintType)
class PGXABILITYRUNTIME_API UPGXEffectFacade : public UObject
{
	GENERATED_BODY()

public:
	UPGXEffectFacade();

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Effect")
	FPGXAbilityResult ApplyEffect(TSubclassOf<UGameplayEffect> EffectClass, float Level, FPGXEffectHandle& OutHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Effect")
	FPGXAbilityResult ApplyEffectToTarget(TSubclassOf<UGameplayEffect> EffectClass, float Level, UPGXAbilityComponent* TargetComponent, FPGXEffectHandle& OutHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Effect")
	FPGXAbilityResult RemoveEffect(const FPGXEffectHandle& Handle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Ability|Effect")
	int32 RemoveEffectsByTag(FGameplayTag EffectTag);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Effect")
	bool HasEffect(FGameplayTag EffectTag) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Effect")
	TArray<FPGXEffectSnapshot> GetActiveEffects() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability|Effect")
	float GetEffectRemainingDuration(const FPGXEffectHandle& Handle) const;

private:
	UAbilitySystemComponent* ResolveASC() const;
	FPGXAbilityResult ApplyEffectInternal(TSubclassOf<UGameplayEffect> EffectClass, float Level, UAbilitySystemComponent* SourceASC, UAbilitySystemComponent* TargetASC, FPGXEffectHandle& OutHandle);
};

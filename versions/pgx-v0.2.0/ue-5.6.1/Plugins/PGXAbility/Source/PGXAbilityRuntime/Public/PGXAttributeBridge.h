// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"
#include "PGXAttributeBridge.generated.h"

class UAbilitySystemComponent;
class UAttributeSet;

/**
 * EN: Internal bridge connecting PGX attribute tags to GAS AttributeSets and FGameplayAttribute.
 *     Supports set-segment disambiguation when multiple spawned AttributeSets expose matching property names.
 *
 * ES: Bridge interno conectando tags de atributos PGX con AttributeSets de GAS.
 */
UCLASS()
class PGXABILITYRUNTIME_API UPGXAttributeBridge : public UObject
{
	GENERATED_BODY()

public:
	UPGXAttributeBridge();

	static FGameplayAttribute ResolveAttributeByTag(
		const UAbilitySystemComponent* ASC,
		FGameplayTag AttributeTag,
		bool bLogWarningOnMiss = false);

	static TArray<TPair<FGameplayTag, FGameplayAttribute>> GetAllAttributesOnASC(const UAbilitySystemComponent* ASC);

	static const UAttributeSet* FindOwningAttributeSet(const UAbilitySystemComponent* ASC, const FGameplayAttribute& Attribute);

private:
	static FString GetLeafSegment(FGameplayTag Tag);
	static FString GetParentSegment(FGameplayTag Tag);
};

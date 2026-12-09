// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AttributeSet.h"
#include "GameFramework/Actor.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagRequirementsGameplayEffectComponent.h"
#include "PGXAbilitySubsystem.h"
#include "PGXAbilityTestTypes.generated.h"

/**
 * EN: Dedicated test GameplayAbility with native asset tag and clean EndAbility / active toggle.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UPGXAbilityTestGameplayAbility()
	{
		InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
		FGameplayTagContainer Tags;
		const FGameplayTag TestTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Ability.Test.Identity")), false);
		if (TestTag.IsValid())
		{
			Tags.AddTag(TestTag);
		}
		SetAssetTags(Tags);
	}

	void EnsureIdentityTag(FGameplayTag IdentityTag)
	{
		if (IdentityTag.IsValid() && !GetAssetTags().HasTagExact(IdentityTag))
		{
			FGameplayTagContainer Tags = GetAssetTags();
			Tags.AddTag(IdentityTag);
			SetAssetTags(Tags);
		}
	}

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override
	{
		Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	}
};

/**
 * EN: Test GameplayAbility without asset tags to verify untagged duplicate prevention.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestUntaggedAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UPGXAbilityTestUntaggedAbility()
	{
		InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	}
};

/**
 * EN: Non-instanced GameplayAbility that destroys its owning actor on activation to verify
 *     re-entrancy and teardown safety.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestSelfDestroyAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UPGXAbilityTestSelfDestroyAbility()
	{
		InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	}

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override
	{
		if (ActorInfo && ActorInfo->AvatarActor.IsValid())
		{
			ActorInfo->AvatarActor->Destroy();
		}
		EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
	}
};

/**
 * EN: Primary AttributeSet for attribute bridge and facade stabilization checks.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestVitalAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FGameplayAttributeData Health = 100.0f;

	UPROPERTY()
	FGameplayAttributeData MaxHealth = 100.0f;

	UPROPERTY()
	FGameplayAttributeData Mana = 50.0f;
};

/**
 * EN: Secondary AttributeSet also declaring Health to verify disambiguation & ambiguity logging.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestSecondaryAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FGameplayAttributeData Health = 250.0f;

	UPROPERTY()
	FGameplayAttributeData Ward = 75.0f;
};

/**
 * EN: Test Instant GameplayEffect for verifying real vs blocked application detection.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestInstantEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UAssetTagsGameplayEffectComponent> AssetTagsComp = nullptr;

	UPGXAbilityTestInstantEffect()
	{
		DurationPolicy = EGameplayEffectDurationType::Instant;
		AssetTagsComp = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("InstantAssetTags"));
		GEComponents.Add(AssetTagsComp);
		const FGameplayTag TestTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Ability.Test.Identity")), false);
		EnsureIdentityTag(TestTag);
	}

	void EnsureIdentityTag(FGameplayTag IdentityTag)
	{
		if (AssetTagsComp && IdentityTag.IsValid() && !GetAssetTags().HasTagExact(IdentityTag))
		{
			FInheritedTagContainer Mods;
			Mods.AddTag(IdentityTag);
			AssetTagsComp->SetAndApplyAssetTagChanges(Mods);
		}
	}
};

/**
 * EN: Test Instant GameplayEffect blocked unless target owns PGX.Ability.Test.Identity tag.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestBlockedInstantEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UTargetTagRequirementsGameplayEffectComponent> TargetReqsComp = nullptr;

	UPGXAbilityTestBlockedInstantEffect()
	{
		DurationPolicy = EGameplayEffectDurationType::Instant;
		TargetReqsComp =
			CreateDefaultSubobject<UTargetTagRequirementsGameplayEffectComponent>(TEXT("BlockedReqs"));
		GEComponents.Add(TargetReqsComp);
		EnsureRequiredTag(FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Ability.Test.Identity")), false));
	}

	void EnsureRequiredTag(FGameplayTag RequiredTag)
	{
		if (TargetReqsComp && RequiredTag.IsValid() &&
			!TargetReqsComp->ApplicationTagRequirements.RequireTags.HasTagExact(RequiredTag))
		{
			TargetReqsComp->ApplicationTagRequirements.RequireTags.AddTag(RequiredTag);
		}
	}
};

/**
 * EN: Test timed GameplayEffect (5s duration) for stack cap and duration queries.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestDurationEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UAssetTagsGameplayEffectComponent> AssetTagsComp = nullptr;

	UPGXAbilityTestDurationEffect()
	{
		DurationPolicy = EGameplayEffectDurationType::HasDuration;
		DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(5.0f));
		AssetTagsComp = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("DurationAssetTags"));
		GEComponents.Add(AssetTagsComp);
		EnsureIdentityTag(FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Ability.Test.Identity")), false));
	}

	void EnsureIdentityTag(FGameplayTag IdentityTag)
	{
		if (AssetTagsComp && IdentityTag.IsValid() && !GetAssetTags().HasTagExact(IdentityTag))
		{
			FInheritedTagContainer Mods;
			Mods.AddTag(IdentityTag);
			AssetTagsComp->SetAndApplyAssetTagChanges(Mods);
		}
	}
};

/**
 * EN: Test infinite GameplayEffect to verify infinite snapshot normalization.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestInfiniteEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UAssetTagsGameplayEffectComponent> AssetTagsComp = nullptr;

	UPGXAbilityTestInfiniteEffect()
	{
		DurationPolicy = EGameplayEffectDurationType::Infinite;
		AssetTagsComp = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("InfiniteAssetTags"));
		GEComponents.Add(AssetTagsComp);
		EnsureIdentityTag(FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Ability.Test.Identity")), false));
	}

	void EnsureIdentityTag(FGameplayTag IdentityTag)
	{
		if (AssetTagsComp && IdentityTag.IsValid() && !GetAssetTags().HasTagExact(IdentityTag))
		{
			FInheritedTagContainer Mods;
			Mods.AddTag(IdentityTag);
			AssetTagsComp->SetAndApplyAssetTagChanges(Mods);
		}
	}
};

/**
 * EN: Actor implementing IAbilitySystemInterface to test interface-based ASC discovery.
 */
UCLASS(Hidden, NotBlueprintable)
class APGXAbilityTestHostActor : public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> HostedASC = nullptr;

	APGXAbilityTestHostActor()
	{
		HostedASC = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("HostedASC"));
	}

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override
	{
		return HostedASC;
	}
};

/**
 * EN: Override subclass used under RAII test guard to verify ShouldCreateSubsystem yielding.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXAbilityTestOverrideSubsystem : public UPGXAbilitySubsystem
{
	GENERATED_BODY()

public:
	inline static bool bAllowTestOverrideCreation = false;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override
	{
		return bAllowTestOverrideCreation && Super::ShouldCreateSubsystem(Outer);
	}
};

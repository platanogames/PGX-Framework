// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilityComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "PGXAbilityFacade.h"
#include "PGXAbilityRuntime.h"
#include "PGXAbilitySubsystem.h"
#include "PGXAttributeFacade.h"
#include "PGXEffectFacade.h"
#include "Utils/FPGXSubsystemResolver.h"

UPGXAbilityComponent::UPGXAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPGXAbilityComponent::BeginPlay()
{
	if (!HasBegunPlay())
	{
		Super::BeginPlay();
	}

	bHasEndedPlay = false;
	ResolveAbilitySystemComponent();

	if (!IsValid(AbilityFacade))
	{
		AbilityFacade = NewObject<UPGXAbilityFacade>(this);
	}
	if (!IsValid(AttributeFacade))
	{
		AttributeFacade = NewObject<UPGXAttributeFacade>(this);
	}
	if (!IsValid(EffectFacade))
	{
		EffectFacade = NewObject<UPGXEffectFacade>(this);
	}

	if (UPGXAbilitySubsystem* Subsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(GetWorld()))
	{
		Subsystem->RegisterComponent(this);
	}
}

void UPGXAbilityComponent::TeardownComponent()
{
	if (bHasEndedPlay && !AbilitySystemComponent && !AbilityFacade && !AttributeFacade && !EffectFacade)
	{
		return;
	}

	bHasEndedPlay = true;

	UnbindASCCallbacks();

	if (UPGXAbilitySubsystem* Subsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(GetWorld()))
	{
		Subsystem->UnregisterComponent(this);
	}

	AbilityFacade = nullptr;
	AttributeFacade = nullptr;
	EffectFacade = nullptr;

	if (bOwnsCreatedASC && IsValid(AbilitySystemComponent) && !AbilitySystemComponent->IsBeingDestroyed())
	{
		AbilitySystemComponent->DestroyComponent();
	}
	bOwnsCreatedASC = false;
	AbilitySystemComponent = nullptr;
}

void UPGXAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TeardownComponent();
	Super::EndPlay(EndPlayReason);
}

void UPGXAbilityComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	TeardownComponent();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UPGXAbilityComponent::ResolveAbilitySystemComponent()
{
	if (bHasEndedPlay || IsValid(AbilitySystemComponent))
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!IsValid(Owner))
	{
		UE_LOG(LogPGXAbility, Warning, TEXT("UPGXAbilityComponent::ResolveAbilitySystemComponent — no valid owner."));
		return;
	}

	UAbilitySystemComponent* ExistingASC = nullptr;
	AActor* ActorInfoOwner = Owner;
	AActor* ActorInfoAvatar = Owner;

	// 1) Owner implements IAbilitySystemInterface
	if (const IAbilitySystemInterface* OwnerASI = Cast<IAbilitySystemInterface>(Owner))
	{
		ExistingASC = OwnerASI->GetAbilitySystemComponent();
	}

	// 2) Owner has a direct UAbilitySystemComponent attached
	if (!IsValid(ExistingASC))
	{
		ExistingASC = Owner->FindComponentByClass<UAbilitySystemComponent>();
	}

	// 3) Pawn's PlayerState implements IAbilitySystemInterface or hosts the ASC (standard multiplayer GAS)
	if (!IsValid(ExistingASC))
	{
		if (APawn* OwnerPawn = Cast<APawn>(Owner))
		{
			if (APlayerState* PS = OwnerPawn->GetPlayerState())
			{
				if (const IAbilitySystemInterface* PSASI = Cast<IAbilitySystemInterface>(PS))
				{
					ExistingASC = PSASI->GetAbilitySystemComponent();
				}
				if (!IsValid(ExistingASC))
				{
					ExistingASC = PS->FindComponentByClass<UAbilitySystemComponent>();
				}
				if (IsValid(ExistingASC))
				{
					ActorInfoOwner = PS;
					ActorInfoAvatar = OwnerPawn;
				}
			}
		}
	}

	if (IsValid(ExistingASC))
	{
		AbilitySystemComponent = ExistingASC;
		bOwnsCreatedASC = false;

		const bool bMissingActorInfo = !ExistingASC->AbilityActorInfo.IsValid() || !ExistingASC->AbilityActorInfo->OwnerActor.IsValid();
		const bool bNeedsPlayerStateAvatarRefresh = (ActorInfoOwner != Owner) && (ExistingASC->AbilityActorInfo->AvatarActor.Get() != ActorInfoAvatar);
		if (bMissingActorInfo || bNeedsPlayerStateAvatarRefresh)
		{
			ExistingASC->InitAbilityActorInfo(ActorInfoOwner, ActorInfoAvatar);
		}

		BindASCCallbacks();
		UE_LOG(LogPGXAbility, Verbose, TEXT("UPGXAbilityComponent::ResolveAbilitySystemComponent — reused existing ASC on %s"), *ActorInfoOwner->GetName());
		return;
	}

	UAbilitySystemComponent* NewASC = NewObject<UAbilitySystemComponent>(Owner, TEXT("PGXAbilitySystemComponent"));
	if (!IsValid(NewASC))
	{
		UE_LOG(LogPGXAbility, Error, TEXT("UPGXAbilityComponent::ResolveAbilitySystemComponent — failed to create ASC on %s"), *Owner->GetName());
		return;
	}

	NewASC->RegisterComponent();
	Owner->AddInstanceComponent(NewASC);
	NewASC->InitAbilityActorInfo(Owner, Owner);
	AbilitySystemComponent = NewASC;
	bOwnsCreatedASC = true;
	BindASCCallbacks();

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilityComponent::ResolveAbilitySystemComponent — created ASC on %s"), *Owner->GetName());
}

void UPGXAbilityComponent::BindASCCallbacks()
{
	if (!IsValid(AbilitySystemComponent) || AbilityActivatedDelegateHandle.IsValid())
	{
		return;
	}

	AbilityActivatedDelegateHandle = AbilitySystemComponent->AbilityActivatedCallbacks.AddUObject(
		this, &UPGXAbilityComponent::HandleASCAbilityActivated);
}

void UPGXAbilityComponent::UnbindASCCallbacks()
{
	if (AbilityActivatedDelegateHandle.IsValid())
	{
		if (IsValid(AbilitySystemComponent))
		{
			AbilitySystemComponent->AbilityActivatedCallbacks.Remove(AbilityActivatedDelegateHandle);
		}
		AbilityActivatedDelegateHandle.Reset();
	}
}

void UPGXAbilityComponent::HandleASCAbilityActivated(UGameplayAbility* ActivatedAbility)
{
	if (bHasEndedPlay || !IsValid(this) || !IsValid(ActivatedAbility))
	{
		return;
	}

	bObservedActivationCallback = true;

	FGameplayTag IdentityTag;
	const FGameplayTagContainer& AssetTags = ActivatedAbility->GetAssetTags();
	if (AssetTags.Num() > 0)
	{
		IdentityTag = AssetTags.First();
	}
	else if (ActivatedAbility->IsInstantiated())
	{
		if (const FGameplayAbilitySpec* Spec = ActivatedAbility->GetCurrentAbilitySpec())
		{
			const FGameplayTagContainer& DynTags = Spec->GetDynamicSpecSourceTags();
			if (DynTags.Num() > 0)
			{
				IdentityTag = DynTags.First();
			}
		}
	}

	if (UPGXAbilitySubsystem* Subsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(GetWorld()))
	{
		Subsystem->OnAbilityActivatedNative.Broadcast(this, IdentityTag);
	}
}

UPGXAbilityFacade* UPGXAbilityComponent::GetAbilityFacade()
{
	if (bHasEndedPlay || !IsValid(this) || IsBeingDestroyed())
	{
		return nullptr;
	}
	if (!IsValid(AbilityFacade))
	{
		AbilityFacade = NewObject<UPGXAbilityFacade>(this);
	}
	return AbilityFacade;
}

UPGXAttributeFacade* UPGXAbilityComponent::GetAttributeFacade()
{
	if (bHasEndedPlay || !IsValid(this) || IsBeingDestroyed())
	{
		return nullptr;
	}
	if (!IsValid(AttributeFacade))
	{
		AttributeFacade = NewObject<UPGXAttributeFacade>(this);
	}
	return AttributeFacade;
}

UPGXEffectFacade* UPGXAbilityComponent::GetEffectFacade()
{
	if (bHasEndedPlay || !IsValid(this) || IsBeingDestroyed())
	{
		return nullptr;
	}
	if (!IsValid(EffectFacade))
	{
		EffectFacade = NewObject<UPGXEffectFacade>(this);
	}
	return EffectFacade;
}

bool UPGXAbilityComponent::IsAbilitySystemReady() const
{
	return !bHasEndedPlay && IsValid(AbilitySystemComponent);
}

int32 UPGXAbilityComponent::GetActiveAbilityCount() const
{
	if (bHasEndedPlay || !IsValid(AbilitySystemComponent))
	{
		return 0;
	}

	int32 Count = 0;
	for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
	{
		if (Spec.IsActive())
		{
			++Count;
		}
	}
	return Count;
}


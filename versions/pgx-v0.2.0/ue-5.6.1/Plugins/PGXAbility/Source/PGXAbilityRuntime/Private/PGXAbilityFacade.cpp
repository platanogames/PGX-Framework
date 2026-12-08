// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilityFacade.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilityConfig.h"
#include "PGXAbilityRuntime.h"
#include "PGXAbilitySubsystem.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace
{
	const FGameplayTagContainer& GetAbilityAssetTags(const UGameplayAbility* Ability)
	{
		static const FGameplayTagContainer EmptyTags;
		return Ability ? Ability->GetAssetTags() : EmptyTags;
	}

	FGameplayTag GetSpecIdentityTag(const FGameplayAbilitySpec& Spec)
	{
		const FGameplayTagContainer& AssetTags = GetAbilityAssetTags(Spec.Ability);
		if (AssetTags.Num() > 0)
		{
			return AssetTags.First();
		}
		const FGameplayTagContainer& DynTags = Spec.GetDynamicSpecSourceTags();
		return DynTags.Num() > 0 ? DynTags.First() : FGameplayTag();
	}

	bool SpecMatchesTag(const FGameplayAbilitySpec& Spec, FGameplayTag AbilityTag)
	{
		return GetAbilityAssetTags(Spec.Ability).HasTagExact(AbilityTag)
			|| Spec.GetDynamicSpecSourceTags().HasTagExact(AbilityTag);
	}
}

UPGXAbilityFacade::UPGXAbilityFacade()
{
}

UAbilitySystemComponent* UPGXAbilityFacade::ResolveASC() const
{
	const UPGXAbilityComponent* OwningComponent = GetTypedOuter<UPGXAbilityComponent>();
	if (!IsValid(OwningComponent) || OwningComponent->HasEndedPlay())
	{
		return nullptr;
	}
	UAbilitySystemComponent* ASC = OwningComponent->GetAbilitySystemComponentInternal();
	return IsValid(ASC) ? ASC : nullptr;
}

FPGXAbilityResult UPGXAbilityFacade::GrantAbility(TSubclassOf<UGameplayAbility> AbilityClass, int32 Level, FPGXAbilityHandle& OutHandle)
{
	return GrantAbilityWithTag(AbilityClass, Level, FGameplayTag(), OutHandle);
}

FPGXAbilityResult UPGXAbilityFacade::GrantAbilityWithTag(TSubclassOf<UGameplayAbility> AbilityClass, int32 Level, FGameplayTag OverrideIdentityTag, FPGXAbilityHandle& OutHandle)
{
	OutHandle = FPGXAbilityHandle();

	if (!IsValid(AbilityClass))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("GrantAbility: AbilityClass is null or invalid."));
	}

	if (Level < 1)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("GrantAbility: Level must be >= 1."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("GrantAbility: AbilitySystemComponent unavailable."));
	}

	if (!ASC->IsOwnerActorAuthoritative())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed, TEXT("GrantAbility: requires network authority."));
	}

	const UGameplayAbility* AbilityCDO = AbilityClass->GetDefaultObject<UGameplayAbility>();
	const FGameplayTagContainer& CDOAssetTags = GetAbilityAssetTags(AbilityCDO);
	const FGameplayTag CDOIdentityTag = CDOAssetTags.Num() > 0 ? CDOAssetTags.First() : FGameplayTag();
	const FGameplayTag IdentityTag = OverrideIdentityTag.IsValid() ? OverrideIdentityTag : CDOIdentityTag;

	for (const FGameplayAbilitySpec& ExistingSpec : ASC->GetActivatableAbilities())
	{
		const bool bTagDuplicate = IdentityTag.IsValid() && SpecMatchesTag(ExistingSpec, IdentityTag);
		const bool bClassDuplicate = !IdentityTag.IsValid() && ExistingSpec.Ability && ExistingSpec.Ability->GetClass() == AbilityClass;
		if (bTagDuplicate || bClassDuplicate)
		{
			OutHandle.AbilityTag = IdentityTag;
			OutHandle.SpecHandle = ExistingSpec.Handle;
			return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::AlreadyGranted,
				FString::Printf(TEXT("GrantAbility: '%s' already granted."),
					IdentityTag.IsValid() ? *IdentityTag.ToString() : *GetNameSafe(AbilityClass)));
		}
	}

	FGameplayAbilitySpec NewSpec(AbilityClass, Level, INDEX_NONE, ASC->GetOwnerActor());
	if (OverrideIdentityTag.IsValid() && !CDOAssetTags.HasTagExact(OverrideIdentityTag))
	{
		NewSpec.GetDynamicSpecSourceTags().AddTag(OverrideIdentityTag);
	}
	const FGameplayAbilitySpecHandle SpecHandle = ASC->GiveAbility(NewSpec);
	if (!SpecHandle.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::Failure, TEXT("GrantAbility: GiveAbility returned an invalid handle."));
	}

	OutHandle.AbilityTag = IdentityTag;
	OutHandle.SpecHandle = SpecHandle;

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilityFacade::GrantAbility — %s (Level=%d)"), *GetNameSafe(AbilityClass), Level);
	return FPGXAbilityResult::MakeSuccess();
}

FPGXAbilityResult UPGXAbilityFacade::RevokeAbility(const FPGXAbilityHandle& Handle)
{
	if (!Handle.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("RevokeAbility: Handle is invalid."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("RevokeAbility: AbilitySystemComponent unavailable."));
	}

	if (!ASC->IsOwnerActorAuthoritative())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed, TEXT("RevokeAbility: requires network authority."));
	}

	if (!ASC->FindAbilitySpecFromHandle(Handle.SpecHandle))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::NotFound, TEXT("RevokeAbility: ability handle not found."));
	}

	ASC->ClearAbility(Handle.SpecHandle);

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilityFacade::RevokeAbility — %s"), *Handle.AbilityTag.ToString());
	return FPGXAbilityResult::MakeSuccess();
}

FPGXAbilityResult UPGXAbilityFacade::ActivateAbilityByTag(FGameplayTag AbilityTag)
{
	if (!AbilityTag.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("ActivateAbilityByTag: AbilityTag is invalid."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ActivateAbilityByTag: AbilitySystemComponent unavailable."));
	}

	TWeakObjectPtr<UPGXAbilityComponent> WeakComp = GetTypedOuter<UPGXAbilityComponent>();
	if (WeakComp.IsValid())
	{
		WeakComp->BeginActivationCallbackProbe();
	}

	const bool bActivated = ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(AbilityTag));
	if (!bActivated)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed,
			FString::Printf(TEXT("ActivateAbilityByTag: '%s' failed to activate (not granted, on cooldown, blocked, or cost unmet)."),
				*AbilityTag.ToString()));
	}

	if (!WeakComp.IsValid() || WeakComp->HasEndedPlay())
	{
		return FPGXAbilityResult::MakeSuccess(TEXT("Ability activated (owner torn down during execution)."));
	}

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilityFacade::ActivateAbilityByTag — %s"), *AbilityTag.ToString());

	if (!WeakComp->ConsumeActivationCallbackObserved())
	{
		if (UPGXAbilitySubsystem* Subsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(WeakComp->GetWorld()))
		{
			Subsystem->OnAbilityActivatedNative.Broadcast(WeakComp.Get(), AbilityTag);
		}
	}

	return FPGXAbilityResult::MakeSuccess();
}

FPGXAbilityResult UPGXAbilityFacade::ActivateAbilityByHandle(const FPGXAbilityHandle& Handle)
{
	if (!Handle.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("ActivateAbilityByHandle: Handle is invalid."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ActivateAbilityByHandle: AbilitySystemComponent unavailable."));
	}

	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle.SpecHandle);
	if (!Spec)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::NotFound, TEXT("ActivateAbilityByHandle: ability handle not found."));
	}

	TWeakObjectPtr<UPGXAbilityComponent> WeakComp = GetTypedOuter<UPGXAbilityComponent>();
	if (WeakComp.IsValid())
	{
		WeakComp->BeginActivationCallbackProbe();
	}

	const FGameplayTag ResolvedTag = Handle.AbilityTag.IsValid() ? Handle.AbilityTag : GetSpecIdentityTag(*Spec);
	const bool bActivated = ASC->TryActivateAbility(Handle.SpecHandle);
	if (!bActivated)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed,
			TEXT("ActivateAbilityByHandle: ability failed to activate."));
	}

	if (WeakComp.IsValid() && !WeakComp->HasEndedPlay() && !WeakComp->ConsumeActivationCallbackObserved())
	{
		if (UPGXAbilitySubsystem* Subsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(WeakComp->GetWorld()))
		{
			Subsystem->OnAbilityActivatedNative.Broadcast(WeakComp.Get(), ResolvedTag);
		}
	}

	return FPGXAbilityResult::MakeSuccess();
}

FPGXAbilityResult UPGXAbilityFacade::CancelAbility(const FPGXAbilityHandle& Handle)
{
	if (!Handle.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("CancelAbility: Handle is invalid."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("CancelAbility: AbilitySystemComponent unavailable."));
	}

	if (!ASC->FindAbilitySpecFromHandle(Handle.SpecHandle))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::NotFound, TEXT("CancelAbility: ability handle not found."));
	}

	ASC->CancelAbilityHandle(Handle.SpecHandle);

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilityFacade::CancelAbility — %s"), *Handle.AbilityTag.ToString());
	return FPGXAbilityResult::MakeSuccess();
}

FPGXAbilityResult UPGXAbilityFacade::CancelAbilitiesByTag(FGameplayTag AbilityTag)
{
	if (!AbilityTag.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("CancelAbilitiesByTag: AbilityTag is invalid."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("CancelAbilitiesByTag: AbilitySystemComponent unavailable."));
	}

	const FGameplayTagContainer TagFilter(AbilityTag);
	ASC->CancelAbilities(&TagFilter);
	return FPGXAbilityResult::MakeSuccess();
}

bool UPGXAbilityFacade::IsAbilityGranted(FGameplayTag AbilityTag) const
{
	if (!AbilityTag.IsValid())
	{
		return false;
	}

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return false;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (SpecMatchesTag(Spec, AbilityTag))
		{
			return true;
		}
	}
	return false;
}

bool UPGXAbilityFacade::IsAbilityActive(const FPGXAbilityHandle& Handle) const
{
	if (!Handle.IsValid())
	{
		return false;
	}

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return false;
	}

	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle.SpecHandle);
	return Spec && Spec->IsActive();
}

TArray<FPGXAbilitySnapshot> UPGXAbilityFacade::GetGrantedAbilities() const
{
	TArray<FPGXAbilitySnapshot> Snapshots;

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return Snapshots;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		FPGXAbilitySnapshot Snapshot;
		Snapshot.Handle.SpecHandle = Spec.Handle;
		Snapshot.Handle.AbilityTag = GetSpecIdentityTag(Spec);
		Snapshot.bIsActive = Spec.IsActive();
		Snapshot.Level = Spec.Level;
		Snapshot.CooldownRemainingSeconds = ComputeSpecCooldownRemaining(ASC, Spec);
		Snapshots.Add(Snapshot);
	}

	return Snapshots;
}

float UPGXAbilityFacade::GetCooldownRemaining(FGameplayTag AbilityTag) const
{
	if (!AbilityTag.IsValid())
	{
		return 0.0f;
	}

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return 0.0f;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (SpecMatchesTag(Spec, AbilityTag))
		{
			return ComputeSpecCooldownRemaining(ASC, Spec);
		}
	}

	return 0.0f;
}

float UPGXAbilityFacade::ComputeSpecCooldownRemaining(const UAbilitySystemComponent* ASC, const FGameplayAbilitySpec& Spec) const
{
	if (!ASC || !IsValid(Spec.Ability))
	{
		return 0.0f;
	}

	float TimeRemaining = 0.0f;
	float CooldownDuration = 0.0f;
	Spec.Ability->GetCooldownTimeRemainingAndDuration(Spec.Handle, ASC->AbilityActorInfo.Get(), TimeRemaining, CooldownDuration);
	if (!FMath::IsFinite(TimeRemaining) || TimeRemaining <= 0.0f)
	{
		return 0.0f;
	}

	if (const UPGXAbilityComponent* OwningComp = GetTypedOuter<UPGXAbilityComponent>())
	{
		if (const UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(OwningComp->GetWorld()))
		{
			const UPGXAbilityConfig* Effective = Sub->GetEffectiveConfig();
			if (Effective && FMath::IsFinite(Effective->GlobalCooldownFloorSeconds) && Effective->GlobalCooldownFloorSeconds > 0.0f)
			{
				TimeRemaining = FMath::Max(TimeRemaining, Effective->GlobalCooldownFloorSeconds);
			}
		}
	}
	return TimeRemaining;
}


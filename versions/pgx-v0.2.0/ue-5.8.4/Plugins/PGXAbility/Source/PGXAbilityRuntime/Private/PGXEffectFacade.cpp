// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXEffectFacade.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilityConfig.h"
#include "PGXAbilityRuntime.h"
#include "PGXAbilitySubsystem.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace
{
	FGameplayTag ResolveEffectPrimaryTag(const FGameplayEffectSpec& Spec)
	{
		if (Spec.Def && Spec.Def->GetAssetTags().Num() > 0)
		{
			return Spec.Def->GetAssetTags().First();
		}
		const FGameplayTagContainer& DynTags = Spec.GetDynamicAssetTags();
		return DynTags.Num() > 0 ? DynTags.First() : FGameplayTag();
	}
}

UPGXEffectFacade::UPGXEffectFacade()
{
}

UAbilitySystemComponent* UPGXEffectFacade::ResolveASC() const
{
	const UPGXAbilityComponent* OwningComponent = GetTypedOuter<UPGXAbilityComponent>();
	if (!IsValid(OwningComponent) || OwningComponent->HasEndedPlay())
	{
		return nullptr;
	}
	UAbilitySystemComponent* ASC = OwningComponent->GetAbilitySystemComponentInternal();
	return IsValid(ASC) ? ASC : nullptr;
}

FPGXAbilityResult UPGXEffectFacade::ApplyEffect(TSubclassOf<UGameplayEffect> EffectClass, float Level, FPGXEffectHandle& OutHandle)
{
	UAbilitySystemComponent* SelfASC = ResolveASC();
	if (!SelfASC)
	{
		OutHandle = FPGXEffectHandle();
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ApplyEffect: AbilitySystemComponent unavailable."));
	}
	return ApplyEffectInternal(EffectClass, Level, SelfASC, SelfASC, OutHandle);
}

FPGXAbilityResult UPGXEffectFacade::ApplyEffectToTarget(
	TSubclassOf<UGameplayEffect> EffectClass,
	float Level,
	UPGXAbilityComponent* TargetComponent,
	FPGXEffectHandle& OutHandle)
{
	OutHandle = FPGXEffectHandle();

	UAbilitySystemComponent* SourceASC = ResolveASC();
	if (!SourceASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ApplyEffectToTarget: Source AbilitySystemComponent unavailable."));
	}

	if (!IsValid(TargetComponent) || TargetComponent->HasEndedPlay())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ApplyEffectToTarget: TargetComponent unavailable."));
	}

	UAbilitySystemComponent* TargetASC = TargetComponent->GetAbilitySystemComponentInternal();
	if (!IsValid(TargetASC))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ApplyEffectToTarget: Target AbilitySystemComponent unavailable."));
	}

	return ApplyEffectInternal(EffectClass, Level, SourceASC, TargetASC, OutHandle);
}

FPGXAbilityResult UPGXEffectFacade::ApplyEffectInternal(
	TSubclassOf<UGameplayEffect> EffectClass,
	float Level,
	UAbilitySystemComponent* SourceASC,
	UAbilitySystemComponent* TargetASC,
	FPGXEffectHandle& OutHandle)
{
	OutHandle = FPGXEffectHandle();

	if (!IsValid(EffectClass))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("ApplyEffect: EffectClass is null or invalid."));
	}

	if (!FMath::IsFinite(Level) || Level <= 0.0f)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("ApplyEffect: Level must be finite and > 0."));
	}

	if (!IsValid(SourceASC) || !IsValid(TargetASC))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ApplyEffect: AbilitySystemComponent unavailable."));
	}

	if (!SourceASC->IsOwnerActorAuthoritative())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed, TEXT("ApplyEffect: requires network authority."));
	}

	const UGameplayEffect* EffectCDO = EffectClass->GetDefaultObject<UGameplayEffect>();
	const FGameplayTag PrimaryTag = (EffectCDO && EffectCDO->GetAssetTags().Num() > 0)
		? EffectCDO->GetAssetTags().First()
		: FGameplayTag();

	UPGXAbilitySubsystem* Sub = nullptr;
	if (const UPGXAbilityComponent* Comp = GetTypedOuter<UPGXAbilityComponent>())
	{
		Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Comp->GetWorld());
	}
	const UPGXAbilityConfig* EffectiveConfig = Sub ? Sub->GetEffectiveConfig() : GetDefault<UPGXAbilityConfig>();
	const FString TargetActorName = GetNameSafe(TargetASC->GetOwnerActor());

	// Enforce configured stack cap across active effects matching this effect's primary tag
	if (EffectCDO && EffectCDO->DurationPolicy != EGameplayEffectDurationType::Instant &&
		EffectiveConfig && EffectiveConfig->DefaultMaxEffectStacks > 0 && PrimaryTag.IsValid())
	{
		const FGameplayEffectQuery StackQuery = FGameplayEffectQuery::MakeQuery_MatchAnyEffectTags(FGameplayTagContainer(PrimaryTag));
		int32 CurrentStacks = 0;
		for (const FActiveGameplayEffectHandle& ExistingHandle : TargetASC->GetActiveEffects(StackQuery))
		{
			if (const FActiveGameplayEffect* ActiveGE = TargetASC->GetActiveGameplayEffect(ExistingHandle))
			{
				CurrentStacks += ActiveGE->Spec.GetStackCount();
			}
		}
		if (CurrentStacks >= EffectiveConfig->DefaultMaxEffectStacks)
		{
			if (Sub)
			{
				Sub->RecordEffectHistory(PrimaryTag, TargetActorName, false);
			}
			return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::OutOfBounds,
				FString::Printf(TEXT("ApplyEffect: stack cap (%d) reached for '%s'."),
					EffectiveConfig->DefaultMaxEffectStacks, *PrimaryTag.ToString()));
		}
	}

	FGameplayEffectContextHandle ContextHandle = SourceASC->MakeEffectContext();
	ContextHandle.AddSourceObject(SourceASC->GetOwnerActor());

	const FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(EffectClass, Level, ContextHandle);
	if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::Failure, TEXT("ApplyEffect: MakeOutgoingSpec failed."));
	}

	const FGameplayEffectSpec& SpecRef = *SpecHandle.Data.Get();
	const bool bIsInstant = EffectCDO && EffectCDO->DurationPolicy == EGameplayEffectDurationType::Instant;
	bool bInstantApplied = false;

	FDelegateHandle AppliedProbeHandle;
	if (bIsInstant)
	{
		AppliedProbeHandle = TargetASC->OnGameplayEffectAppliedDelegateToSelf.AddLambda(
			[&bInstantApplied, &SpecRef](UAbilitySystemComponent*, const FGameplayEffectSpec& AppliedSpec, FActiveGameplayEffectHandle)
			{
				if (AppliedSpec.Def == SpecRef.Def)
				{
					bInstantApplied = true;
				}
			});
	}

	const FActiveGameplayEffectHandle ActiveHandle = (SourceASC == TargetASC)
		? TargetASC->ApplyGameplayEffectSpecToSelf(SpecRef)
		: SourceASC->ApplyGameplayEffectSpecToTarget(SpecRef, TargetASC);

	if (AppliedProbeHandle.IsValid())
	{
		TargetASC->OnGameplayEffectAppliedDelegateToSelf.Remove(AppliedProbeHandle);
	}

	if (!ActiveHandle.IsValid())
	{
		if (bIsInstant && bInstantApplied)
		{
			if (Sub)
			{
				Sub->RecordEffectHistory(PrimaryTag, TargetActorName, true);
			}
			return FPGXAbilityResult::MakeSuccess(TEXT("Instant effect applied."));
		}

		if (Sub)
		{
			Sub->RecordEffectHistory(PrimaryTag, TargetActorName, false);
		}
		return FPGXAbilityResult::MakeFailure(
			EPGXAbilityResultCode::ActivationFailed,
			bIsInstant
				? TEXT("ApplyEffect: instant effect was blocked or rejected by target.")
				: TEXT("ApplyEffect: ApplyGameplayEffectSpec failed to activate effect."));
	}

	OutHandle.EffectTag = ResolveEffectPrimaryTag(SpecRef);
	OutHandle.SpecHandle = ActiveHandle;

	if (Sub)
	{
		Sub->RecordEffectHistory(OutHandle.EffectTag, TargetActorName, true);
	}

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXEffectFacade::ApplyEffect — %s -> %s"), *GetNameSafe(EffectClass), *TargetActorName);
	return FPGXAbilityResult::MakeSuccess();
}

FPGXAbilityResult UPGXEffectFacade::RemoveEffect(const FPGXEffectHandle& Handle)
{
	if (!Handle.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("RemoveEffect: Handle is invalid."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("RemoveEffect: AbilitySystemComponent unavailable."));
	}

	if (!ASC->IsOwnerActorAuthoritative())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed, TEXT("RemoveEffect: requires network authority."));
	}

	const bool bRemoved = ASC->RemoveActiveGameplayEffect(Handle.SpecHandle);
	if (!bRemoved)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::NotFound, TEXT("RemoveEffect: effect handle not found/already removed."));
	}

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXEffectFacade::RemoveEffect — %s"), *Handle.EffectTag.ToString());
	return FPGXAbilityResult::MakeSuccess();
}

int32 UPGXEffectFacade::RemoveEffectsByTag(FGameplayTag EffectTag)
{
	if (!EffectTag.IsValid())
	{
		return 0;
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC || !ASC->IsOwnerActorAuthoritative())
	{
		return 0;
	}

	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyEffectTags(FGameplayTagContainer(EffectTag));
	return ASC->RemoveActiveEffects(Query);
}

bool UPGXEffectFacade::HasEffect(FGameplayTag EffectTag) const
{
	if (!EffectTag.IsValid())
	{
		return false;
	}

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return false;
	}

	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyEffectTags(FGameplayTagContainer(EffectTag));
	return ASC->GetActiveEffects(Query).Num() > 0;
}

TArray<FPGXEffectSnapshot> UPGXEffectFacade::GetActiveEffects() const
{
	TArray<FPGXEffectSnapshot> Snapshots;

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return Snapshots;
	}

	const FGameplayEffectQuery MatchAllQuery;
	for (const FActiveGameplayEffectHandle& Handle : ASC->GetActiveEffects(MatchAllQuery))
	{
		FPGXEffectSnapshot Snapshot;
		Snapshot.Handle.SpecHandle = Handle;

		if (const FActiveGameplayEffect* ActiveEffect = ASC->GetActiveGameplayEffect(Handle))
		{
			Snapshot.Handle.EffectTag = ResolveEffectPrimaryTag(ActiveEffect->Spec);
			Snapshot.StackCount = ActiveEffect->Spec.GetStackCount();

			const float RawDuration = ActiveEffect->GetDuration();
			if (RawDuration == FGameplayEffectConstants::INFINITE_DURATION)
			{
				Snapshot.bIsInfinite = true;
				Snapshot.RemainingDurationSeconds = 0.0f;
			}
			else if (const UWorld* World = ASC->GetWorld())
			{
				const float RawRemaining = ActiveEffect->GetTimeRemaining(World->GetTimeSeconds());
				Snapshot.RemainingDurationSeconds = FMath::IsFinite(RawRemaining) ? FMath::Max(0.0f, RawRemaining) : 0.0f;
			}
		}

		Snapshots.Add(Snapshot);
	}

	return Snapshots;
}

float UPGXEffectFacade::GetEffectRemainingDuration(const FPGXEffectHandle& Handle) const
{
	if (!Handle.IsValid())
	{
		return 0.0f;
	}

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return 0.0f;
	}

	const FActiveGameplayEffect* ActiveEffect = ASC->GetActiveGameplayEffect(Handle.SpecHandle);
	const UWorld* World = ASC->GetWorld();
	if (!ActiveEffect || !World)
	{
		return 0.0f;
	}

	if (ActiveEffect->GetDuration() == FGameplayEffectConstants::INFINITE_DURATION)
	{
		return 0.0f;
	}

	const float RawRemaining = ActiveEffect->GetTimeRemaining(World->GetTimeSeconds());
	return FMath::IsFinite(RawRemaining) ? FMath::Max(0.0f, RawRemaining) : 0.0f;
}


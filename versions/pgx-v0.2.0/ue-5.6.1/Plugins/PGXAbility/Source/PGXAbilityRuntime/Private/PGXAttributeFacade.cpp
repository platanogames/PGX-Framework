// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAttributeFacade.h"

#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilityConfig.h"
#include "PGXAbilityRuntime.h"
#include "PGXAbilitySubsystem.h"
#include "PGXAttributeBridge.h"
#include "Utils/FPGXSubsystemResolver.h"

UPGXAttributeFacade::UPGXAttributeFacade()
{
}

UAbilitySystemComponent* UPGXAttributeFacade::ResolveASC() const
{
	const UPGXAbilityComponent* OwningComponent = GetTypedOuter<UPGXAbilityComponent>();
	if (!IsValid(OwningComponent) || OwningComponent->HasEndedPlay())
	{
		return nullptr;
	}
	UAbilitySystemComponent* ASC = OwningComponent->GetAbilitySystemComponentInternal();
	return IsValid(ASC) ? ASC : nullptr;
}

float UPGXAttributeFacade::GetSignificanceThreshold() const
{
	if (const UPGXAbilityComponent* Comp = GetTypedOuter<UPGXAbilityComponent>())
	{
		if (const UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Comp->GetWorld()))
		{
			if (const UPGXAbilityConfig* Effective = Sub->GetEffectiveConfig())
			{
				return FMath::IsFinite(Effective->AttributeChangeSignificanceThreshold)
					? FMath::Max(0.0f, Effective->AttributeChangeSignificanceThreshold)
					: 0.01f;
			}
		}
	}
	return 0.01f;
}

bool UPGXAttributeFacade::TryGetAttributeValue(FGameplayTag AttributeTag, float& OutValue) const
{
	OutValue = 0.0f;
	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return false;
	}

	const FGameplayAttribute Attribute = UPGXAttributeBridge::ResolveAttributeByTag(ASC, AttributeTag, false);
	if (!Attribute.IsValid())
	{
		return false;
	}

	OutValue = ASC->GetNumericAttribute(Attribute);
	return true;
}

bool UPGXAttributeFacade::TryGetAttributeBaseValue(FGameplayTag AttributeTag, float& OutValue) const
{
	OutValue = 0.0f;
	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return false;
	}

	const FGameplayAttribute Attribute = UPGXAttributeBridge::ResolveAttributeByTag(ASC, AttributeTag, false);
	if (!Attribute.IsValid())
	{
		return false;
	}

	const UAttributeSet* OwningSet = UPGXAttributeBridge::FindOwningAttributeSet(ASC, Attribute);
	const FGameplayAttributeData* Data = Attribute.GetGameplayAttributeData(OwningSet);
	if (!Data)
	{
		return false;
	}
	OutValue = Data->GetBaseValue();
	return true;
}

float UPGXAttributeFacade::GetAttributeValue(FGameplayTag AttributeTag) const
{
	float Value = 0.0f;
	TryGetAttributeValue(AttributeTag, Value);
	return Value;
}

float UPGXAttributeFacade::GetAttributeBaseValue(FGameplayTag AttributeTag) const
{
	float Value = 0.0f;
	TryGetAttributeBaseValue(AttributeTag, Value);
	return Value;
}

FPGXAbilityResult UPGXAttributeFacade::SetAttributeBaseValue(FGameplayTag AttributeTag, float NewValue)
{
	if (!FMath::IsFinite(NewValue))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("SetAttributeBaseValue: NewValue must be finite."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("SetAttributeBaseValue: AbilitySystemComponent unavailable."));
	}

	if (!ASC->IsOwnerActorAuthoritative())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed, TEXT("SetAttributeBaseValue: requires network authority."));
	}

	const FGameplayAttribute Attribute = UPGXAttributeBridge::ResolveAttributeByTag(ASC, AttributeTag, true);
	if (!Attribute.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::AttributeNotFound,
			FString::Printf(TEXT("SetAttributeBaseValue: no attribute resolved for tag '%s'."), *AttributeTag.ToString()));
	}

	const UAttributeSet* OwningSet = UPGXAttributeBridge::FindOwningAttributeSet(ASC, Attribute);
	const FGameplayAttributeData* Data = Attribute.GetGameplayAttributeData(OwningSet);
	const float PreviousValue = Data ? Data->GetBaseValue() : ASC->GetNumericAttribute(Attribute);

	ASC->SetNumericAttributeBase(Attribute, NewValue);

	if (IsSignificantDelta(PreviousValue, NewValue))
	{
		OnSignificantAttributeChangedNative.Broadcast(AttributeTag, PreviousValue, NewValue);
	}

	UE_LOG(LogPGXAbility, Verbose, TEXT("UPGXAttributeFacade::SetAttributeBaseValue — %s = %f"), *AttributeTag.ToString(), NewValue);
	return FPGXAbilityResult::MakeSuccess();
}

FPGXAbilityResult UPGXAttributeFacade::ClampAttributeValue(FGameplayTag AttributeTag, float Min, float Max)
{
	if (!FMath::IsFinite(Min) || !FMath::IsFinite(Max) || Min > Max)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::InvalidInput, TEXT("ClampAttributeValue: Min and Max must be finite and Min <= Max."));
	}

	UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("ClampAttributeValue: AbilitySystemComponent unavailable."));
	}

	if (!ASC->IsOwnerActorAuthoritative())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ActivationFailed, TEXT("ClampAttributeValue: requires network authority."));
	}

	const FGameplayAttribute Attribute = UPGXAttributeBridge::ResolveAttributeByTag(ASC, AttributeTag, true);
	if (!Attribute.IsValid())
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::AttributeNotFound,
			FString::Printf(TEXT("ClampAttributeValue: no attribute resolved for tag '%s'."), *AttributeTag.ToString()));
	}

	const UAttributeSet* OwningSet = UPGXAttributeBridge::FindOwningAttributeSet(ASC, Attribute);
	const FGameplayAttributeData* Data = Attribute.GetGameplayAttributeData(OwningSet);
	const float CurrentBase = Data ? Data->GetBaseValue() : 0.0f;
	const float Clamped = FMath::Clamp(CurrentBase, Min, Max);

	ASC->SetNumericAttributeBase(Attribute, Clamped);

	if (IsSignificantDelta(CurrentBase, Clamped))
	{
		OnSignificantAttributeChangedNative.Broadcast(AttributeTag, CurrentBase, Clamped);
	}

	return FPGXAbilityResult::MakeSuccess(FString::Printf(TEXT("Clamped to [%f, %f] -> %f"), Min, Max, Clamped));
}

bool UPGXAttributeFacade::HasAttribute(FGameplayTag AttributeTag) const
{
	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return false;
	}

	return UPGXAttributeBridge::ResolveAttributeByTag(ASC, AttributeTag, false).IsValid();
}

TArray<FPGXAttributeSnapshot> UPGXAttributeFacade::GetAttributeSnapshot() const
{
	TArray<FPGXAttributeSnapshot> Snapshots;

	const UAbilitySystemComponent* ASC = ResolveASC();
	if (!ASC)
	{
		return Snapshots;
	}

	float DefaultClampMin = 0.0f;
	float DefaultClampMax = 100.0f;
	if (const UPGXAbilityComponent* Comp = GetTypedOuter<UPGXAbilityComponent>())
	{
		if (const UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Comp->GetWorld()))
		{
			if (const UPGXAbilityConfig* Effective = Sub->GetEffectiveConfig())
			{
				DefaultClampMin = Effective->DefaultAttributeClampMin;
				DefaultClampMax = Effective->DefaultAttributeClampMax;
			}
		}
	}

	for (const TPair<FGameplayTag, FGameplayAttribute>& Pair : UPGXAttributeBridge::GetAllAttributesOnASC(ASC))
	{
		const FGameplayAttribute& Attribute = Pair.Value;
		const UAttributeSet* OwningSet = UPGXAttributeBridge::FindOwningAttributeSet(ASC, Attribute);
		const FGameplayAttributeData* Data = Attribute.GetGameplayAttributeData(OwningSet);

		FPGXAttributeSnapshot Snapshot;
		Snapshot.AttributeTag = Pair.Key;
		Snapshot.PropertyName = FName(*Attribute.GetName());
		Snapshot.CurrentValue = Data ? Data->GetCurrentValue() : 0.0f;
		Snapshot.BaseValue = Data ? Data->GetBaseValue() : 0.0f;
		Snapshot.ClampMin = DefaultClampMin;
		Snapshot.ClampMax = DefaultClampMax;
		Snapshots.Add(Snapshot);
	}

	return Snapshots;
}

bool UPGXAttributeFacade::IsSignificantDelta(float OldValue, float NewValue) const
{
	if (!FMath::IsFinite(OldValue) || !FMath::IsFinite(NewValue))
	{
		return false;
	}
	return FMath::Abs(NewValue - OldValue) >= GetSignificanceThreshold();
}


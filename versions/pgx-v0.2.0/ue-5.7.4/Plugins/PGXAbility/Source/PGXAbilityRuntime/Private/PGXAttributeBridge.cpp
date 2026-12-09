// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAttributeBridge.h"

#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "PGXAbilityRuntime.h"
#include "UObject/UnrealType.h"

UPGXAttributeBridge::UPGXAttributeBridge()
{
}

FString UPGXAttributeBridge::GetLeafSegment(FGameplayTag Tag)
{
	if (!Tag.IsValid())
	{
		return FString();
	}

	const FString TagString = Tag.ToString();
	int32 LastDotIndex = INDEX_NONE;
	if (TagString.FindLastChar(TEXT('.'), LastDotIndex))
	{
		return TagString.Mid(LastDotIndex + 1);
	}
	return TagString;
}

FString UPGXAttributeBridge::GetParentSegment(FGameplayTag Tag)
{
	if (!Tag.IsValid())
	{
		return FString();
	}

	const FString TagString = Tag.ToString();
	int32 LastDotIndex = INDEX_NONE;
	if (!TagString.FindLastChar(TEXT('.'), LastDotIndex))
	{
		return FString();
	}

	const FString Prefix = TagString.Left(LastDotIndex);
	int32 PrevDotIndex = INDEX_NONE;
	if (Prefix.FindLastChar(TEXT('.'), PrevDotIndex))
	{
		return Prefix.Mid(PrevDotIndex + 1);
	}
	return Prefix;
}

FGameplayAttribute UPGXAttributeBridge::ResolveAttributeByTag(
	const UAbilitySystemComponent* ASC,
	FGameplayTag AttributeTag,
	bool bLogWarningOnMiss)
{
	if (!IsValid(ASC) || !AttributeTag.IsValid())
	{
		return FGameplayAttribute();
	}

	const FString LeafName = GetLeafSegment(AttributeTag);
	if (LeafName.IsEmpty())
	{
		return FGameplayAttribute();
	}

	const FString ParentSegment = GetParentSegment(AttributeTag);

	TArray<TPair<const UAttributeSet*, FProperty*>> Matches;
	for (const UAttributeSet* AttributeSet : ASC->GetSpawnedAttributes())
	{
		if (!IsValid(AttributeSet))
		{
			continue;
		}

		for (TFieldIterator<FProperty> PropertyIt(AttributeSet->GetClass()); PropertyIt; ++PropertyIt)
		{
			FProperty* Property = *PropertyIt;
			if (!Property || Property->GetName() != LeafName)
			{
				continue;
			}

			const FStructProperty* StructProperty = CastField<FStructProperty>(Property);
			if (StructProperty && StructProperty->Struct == FGameplayAttributeData::StaticStruct())
			{
				Matches.Emplace(AttributeSet, Property);
				break;
			}
		}
	}

	if (Matches.Num() == 0)
	{
		if (bLogWarningOnMiss)
		{
			UE_LOG(LogPGXAbility, Warning,
				TEXT("UPGXAttributeBridge::ResolveAttributeByTag — no FGameplayAttributeData property named '%s' found for tag '%s'."),
				*LeafName, *AttributeTag.ToString());
		}
		return FGameplayAttribute();
	}

	if (Matches.Num() == 1)
	{
		return FGameplayAttribute(Matches[0].Value);
	}

	// Disambiguate multiple AttributeSets sharing the same leaf attribute name using the parent tag segment if present.
	if (!ParentSegment.IsEmpty() && !ParentSegment.Equals(TEXT("Identity"), ESearchCase::IgnoreCase))
	{
		for (const TPair<const UAttributeSet*, FProperty*>& Candidate : Matches)
		{
			const FString SetName = Candidate.Key->GetClass()->GetName();
			if (SetName.Contains(ParentSegment, ESearchCase::IgnoreCase))
			{
				return FGameplayAttribute(Candidate.Value);
			}
		}
	}

	UE_LOG(LogPGXAbility, Warning,
		TEXT("UPGXAttributeBridge::ResolveAttributeByTag — ambiguous attribute '%s' (%d AttributeSets match tag '%s'); returning first match."),
		*LeafName, Matches.Num(), *AttributeTag.ToString());
	return FGameplayAttribute(Matches[0].Value);
}

TArray<TPair<FGameplayTag, FGameplayAttribute>> UPGXAttributeBridge::GetAllAttributesOnASC(const UAbilitySystemComponent* ASC)
{
	TArray<TPair<FGameplayTag, FGameplayAttribute>> Results;

	if (!IsValid(ASC))
	{
		return Results;
	}

	for (const UAttributeSet* AttributeSet : ASC->GetSpawnedAttributes())
	{
		if (!IsValid(AttributeSet))
		{
			continue;
		}

		for (TFieldIterator<FProperty> PropertyIt(AttributeSet->GetClass()); PropertyIt; ++PropertyIt)
		{
			FProperty* Property = *PropertyIt;
			const FStructProperty* StructProperty = Property ? CastField<FStructProperty>(Property) : nullptr;
			if (!StructProperty || StructProperty->Struct != FGameplayAttributeData::StaticStruct())
			{
				continue;
			}

			const FString ReconstructedTagName = FString::Printf(TEXT("PGX.Attribute.Identity.%s"), *Property->GetName());
			const FGameplayTag ReconstructedTag = FGameplayTag::RequestGameplayTag(FName(*ReconstructedTagName), /*ErrorIfNotFound=*/false);

			Results.Add(TPair<FGameplayTag, FGameplayAttribute>(ReconstructedTag, FGameplayAttribute(Property)));
		}
	}

	return Results;
}

const UAttributeSet* UPGXAttributeBridge::FindOwningAttributeSet(const UAbilitySystemComponent* ASC, const FGameplayAttribute& Attribute)
{
	if (!IsValid(ASC) || !Attribute.IsValid())
	{
		return nullptr;
	}

	const UClass* AttributeSetClass = Attribute.GetAttributeSetClass();
	for (const UAttributeSet* Set : ASC->GetSpawnedAttributes())
	{
		if (IsValid(Set) && Set->GetClass() == AttributeSetClass)
		{
			return Set;
		}
	}

	for (const UAttributeSet* Set : ASC->GetSpawnedAttributes())
	{
		if (IsValid(Set) && Set->IsA(AttributeSetClass))
		{
			return Set;
		}
	}

	return nullptr;
}


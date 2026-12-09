// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilityBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilityFacade.h"
#include "PGXAbilitySubsystem.h"
#include "PGXAttributeFacade.h"
#include "PGXEffectFacade.h"
#include "Utils/FPGXSubsystemResolver.h"

UPGXAbilityComponent* UPGXAbilityBlueprintLibrary::FindAbilityComponent(const AActor* TargetActor)
{
	return IsValid(TargetActor) ? TargetActor->FindComponentByClass<UPGXAbilityComponent>() : nullptr;
}

FPGXAbilityResult UPGXAbilityBlueprintLibrary::GrantAbility(AActor* TargetActor, TSubclassOf<UGameplayAbility> AbilityClass, int32 Level, FPGXAbilityHandle& OutHandle)
{
	OutHandle = FPGXAbilityHandle();
	UPGXAbilityComponent* Comp = FindAbilityComponent(TargetActor);
	UPGXAbilityFacade* Facade = IsValid(Comp) ? Comp->GetAbilityFacade() : nullptr;
	if (!IsValid(Facade))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("UPGXAbilityComponent unavailable on TargetActor."));
	}
	return Facade->GrantAbility(AbilityClass, Level, OutHandle);
}

FPGXAbilityResult UPGXAbilityBlueprintLibrary::ActivateAbilityByTag(AActor* TargetActor, FGameplayTag AbilityTag)
{
	UPGXAbilityComponent* Comp = FindAbilityComponent(TargetActor);
	UPGXAbilityFacade* Facade = IsValid(Comp) ? Comp->GetAbilityFacade() : nullptr;
	if (!IsValid(Facade))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("UPGXAbilityComponent unavailable on TargetActor."));
	}
	return Facade->ActivateAbilityByTag(AbilityTag);
}

FPGXAbilityResult UPGXAbilityBlueprintLibrary::RevokeAbility(AActor* TargetActor, const FPGXAbilityHandle& Handle)
{
	UPGXAbilityComponent* Comp = FindAbilityComponent(TargetActor);
	UPGXAbilityFacade* Facade = IsValid(Comp) ? Comp->GetAbilityFacade() : nullptr;
	if (!IsValid(Facade))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("UPGXAbilityComponent unavailable on TargetActor."));
	}
	return Facade->RevokeAbility(Handle);
}

float UPGXAbilityBlueprintLibrary::GetAttributeValue(const AActor* TargetActor, FGameplayTag AttributeTag)
{
	UPGXAbilityComponent* Comp = FindAbilityComponent(TargetActor);
	const UPGXAttributeFacade* Facade = IsValid(Comp) ? Comp->GetAttributeFacade() : nullptr;
	return IsValid(Facade) ? Facade->GetAttributeValue(AttributeTag) : 0.0f;
}

FPGXAbilityResult UPGXAbilityBlueprintLibrary::SetAttributeBaseValue(AActor* TargetActor, FGameplayTag AttributeTag, float NewValue)
{
	UPGXAbilityComponent* Comp = FindAbilityComponent(TargetActor);
	UPGXAttributeFacade* Facade = IsValid(Comp) ? Comp->GetAttributeFacade() : nullptr;
	if (!IsValid(Facade))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("UPGXAbilityComponent unavailable on TargetActor."));
	}
	return Facade->SetAttributeBaseValue(AttributeTag, NewValue);
}

FPGXAbilityResult UPGXAbilityBlueprintLibrary::ApplyEffectToActor(AActor* SourceActor, AActor* TargetActor, TSubclassOf<UGameplayEffect> EffectClass, float Level, FPGXEffectHandle& OutHandle)
{
	OutHandle = FPGXEffectHandle();
	UPGXAbilityComponent* SourceComp = FindAbilityComponent(SourceActor);
	UPGXAbilityComponent* TargetComp = FindAbilityComponent(TargetActor);
	UPGXEffectFacade* SourceFacade = IsValid(SourceComp) ? SourceComp->GetEffectFacade() : nullptr;
	if (!IsValid(SourceFacade))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("Source actor has no UPGXAbilityComponent."));
	}
	return SourceFacade->ApplyEffectToTarget(EffectClass, Level, TargetComp, OutHandle);
}

FPGXAbilityResult UPGXAbilityBlueprintLibrary::RemoveEffect(AActor* TargetActor, const FPGXEffectHandle& Handle)
{
	UPGXAbilityComponent* Comp = FindAbilityComponent(TargetActor);
	UPGXEffectFacade* Facade = IsValid(Comp) ? Comp->GetEffectFacade() : nullptr;
	if (!IsValid(Facade))
	{
		return FPGXAbilityResult::MakeFailure(EPGXAbilityResultCode::ComponentUnavailable, TEXT("UPGXAbilityComponent unavailable on TargetActor."));
	}
	return Facade->RemoveEffect(Handle);
}

int32 UPGXAbilityBlueprintLibrary::GetTotalActiveAbilityCount(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(World);
	return IsValid(Sub) ? Sub->GetActiveAbilityCount() : 0;
}

int32 UPGXAbilityBlueprintLibrary::GetRegisteredComponentCount(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(World);
	return IsValid(Sub) ? Sub->GetRegisteredComponentCount() : 0;
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXEnvironmentBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PGXEnvironmentSubsystem.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace
{
	UPGXEnvironmentSubsystem* ResolveEnvSubsystem(const UObject* WorldContextObject)
	{
		if (!IsValid(WorldContextObject) || !GEngine)
		{
			return nullptr;
		}
		const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
		if (!IsValid(World) || !World->IsGameWorld())
		{
			return nullptr;
		}
		return FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(World);
	}
}

FPGXEnvironmentResult UPGXEnvironmentBlueprintLibrary::RegisterZone(const UObject* WorldContextObject, FGameplayTag ZoneTag)
{
	if (UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject))
	{
		return Sub->RegisterZone(ZoneTag);
	}
	return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed, TEXT("PGXEnvironmentSubsystem unavailable."));
}

FPGXEnvironmentResult UPGXEnvironmentBlueprintLibrary::UnregisterZone(const UObject* WorldContextObject, FGameplayTag ZoneTag)
{
	if (UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject))
	{
		return Sub->UnregisterZone(ZoneTag);
	}
	return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed, TEXT("PGXEnvironmentSubsystem unavailable."));
}

bool UPGXEnvironmentBlueprintLibrary::IsZoneRegistered(const UObject* WorldContextObject, FGameplayTag ZoneTag)
{
	const UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject);
	return IsValid(Sub) && Sub->IsZoneRegistered(ZoneTag);
}

TArray<FGameplayTag> UPGXEnvironmentBlueprintLibrary::GetRegisteredZoneTags(const UObject* WorldContextObject)
{
	const UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetRegisteredZoneTags() : TArray<FGameplayTag>();
}

FPGXEnvironmentResult UPGXEnvironmentBlueprintLibrary::ApplyVariableModifier(
	const UObject* WorldContextObject,
	FGameplayTag ZoneTag,
	FGameplayTag VariableTag,
	float Delta,
	const UObject* Source)
{
	if (UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject))
	{
		return Sub->ApplyVariableModifier(ZoneTag, VariableTag, Delta, Source);
	}
	return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed, TEXT("PGXEnvironmentSubsystem unavailable."));
}

bool UPGXEnvironmentBlueprintLibrary::TryGetVariableValue(
	const UObject* WorldContextObject,
	FGameplayTag ZoneTag,
	FGameplayTag VariableTag,
	float& OutValue)
{
	OutValue = 0.0f;
	const UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject);
	return IsValid(Sub) && Sub->TryGetVariableValue(ZoneTag, VariableTag, OutValue);
}

bool UPGXEnvironmentBlueprintLibrary::TryGetVariableSeverity(
	const UObject* WorldContextObject,
	FGameplayTag ZoneTag,
	FGameplayTag VariableTag,
	EPGXEnvironmentSeverity& OutSeverity)
{
	OutSeverity = EPGXEnvironmentSeverity::None;
	const UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject);
	return IsValid(Sub) && Sub->TryGetVariableSeverity(ZoneTag, VariableTag, OutSeverity);
}

bool UPGXEnvironmentBlueprintLibrary::HasActiveConfig(const UObject* WorldContextObject)
{
	const UPGXEnvironmentSubsystem* Sub = ResolveEnvSubsystem(WorldContextObject);
	return IsValid(Sub) && Sub->HasActiveConfig();
}

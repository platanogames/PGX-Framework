// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXInputBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "PGXInputBuffer.h"
#include "PGXInputConfig.h"
#include "PGXInputContext.h"
#include "PGXInputDeviceManager.h"
#include "PGXInputSubsystem.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace PGXInputBPLib
{
	UGameInstance* ResolveGameInstance(const UObject* WorldContextObject)
	{
		if (!WorldContextObject)
		{
			return nullptr;
		}
		if (const UGameInstance* ConstGI = Cast<UGameInstance>(WorldContextObject))
		{
			return const_cast<UGameInstance*>(ConstGI);
		}
		if (const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr)
		{
			return World->GetGameInstance();
		}
		const UWorld* FallbackWorld = FPGXSubsystemResolver::GetWorldFromContext(WorldContextObject);
		return FallbackWorld ? FallbackWorld->GetGameInstance() : nullptr;
	}

	UPGXInputSubsystem* ResolveInputSubsystem(const UObject* WorldContextObject)
	{
		return FPGXSubsystemResolver::GetGISubsystem<UPGXInputSubsystem>(ResolveGameInstance(WorldContextObject));
	}

	UPGXInputDeviceManager* ResolveDeviceManager(const UObject* WorldContextObject)
	{
		return FPGXSubsystemResolver::GetGISubsystem<UPGXInputDeviceManager>(ResolveGameInstance(WorldContextObject));
	}
}

FPGXInputContextResult UPGXInputBlueprintLibrary::ActivateInputContext(const UObject* WorldContextObject, FGameplayTag ContextTag, int32 PriorityOverride)
{
	if (UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject))
	{
		return Sub->ActivateContext(ContextTag, PriorityOverride);
	}
	return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("PGXInputSubsystem unavailable."));
}

FPGXInputContextResult UPGXInputBlueprintLibrary::ActivateInputContextForLocalPlayer(const UObject* WorldContextObject, FGameplayTag ContextTag, ULocalPlayer* LocalPlayer, int32 PriorityOverride)
{
	if (UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject))
	{
		return Sub->ActivateContextForLocalPlayer(ContextTag, LocalPlayer, PriorityOverride);
	}
	return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("PGXInputSubsystem unavailable."));
}

FPGXInputContextResult UPGXInputBlueprintLibrary::DeactivateInputContext(const UObject* WorldContextObject, FGameplayTag ContextTag)
{
	if (UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject))
	{
		return Sub->DeactivateContext(ContextTag);
	}
	return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("PGXInputSubsystem unavailable."));
}

FPGXInputContextResult UPGXInputBlueprintLibrary::DeactivateInputContextForLocalPlayer(const UObject* WorldContextObject, FGameplayTag ContextTag, ULocalPlayer* LocalPlayer)
{
	if (UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject))
	{
		return Sub->DeactivateContextForLocalPlayer(ContextTag, LocalPlayer);
	}
	return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("PGXInputSubsystem unavailable."));
}

bool UPGXInputBlueprintLibrary::IsInputContextActive(const UObject* WorldContextObject, FGameplayTag ContextTag)
{
	const UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->IsContextActive(ContextTag) : false;
}

TArray<FPGXActiveInputContextEntry> UPGXInputBlueprintLibrary::GetActiveInputContexts(const UObject* WorldContextObject)
{
	const UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetActiveContexts() : TArray<FPGXActiveInputContextEntry>();
}

UPGXInputContext* UPGXInputBlueprintLibrary::FindInputContextAsset(const UObject* WorldContextObject, FGameplayTag ContextTag)
{
	const UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->FindContextAsset(ContextTag) : nullptr;
}

UPGXInputConfig* UPGXInputBlueprintLibrary::GetActiveInputConfig(const UObject* WorldContextObject)
{
	const UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetActiveInputConfig() : nullptr;
}

EPGXInputDeviceType UPGXInputBlueprintLibrary::GetActiveInputDeviceType(const UObject* WorldContextObject)
{
	const UPGXInputDeviceManager* DM = PGXInputBPLib::ResolveDeviceManager(WorldContextObject);
	return IsValid(DM) ? DM->GetActiveDeviceType() : EPGXInputDeviceType::Unknown;
}

bool UPGXInputBlueprintLibrary::ShouldShowInputPrompts(const UObject* WorldContextObject)
{
	const UPGXInputDeviceManager* DM = PGXInputBPLib::ResolveDeviceManager(WorldContextObject);
	return IsValid(DM) ? DM->ShouldShowInputPrompts() : true;
}

void UPGXInputBlueprintLibrary::ForceInputDeviceType(const UObject* WorldContextObject, EPGXInputDeviceType ForcedDeviceType)
{
	if (UPGXInputDeviceManager* DM = PGXInputBPLib::ResolveDeviceManager(WorldContextObject))
	{
		DM->ForceDeviceType(ForcedDeviceType);
	}
}

void UPGXInputBlueprintLibrary::ClearInputDeviceOverride(const UObject* WorldContextObject)
{
	if (UPGXInputDeviceManager* DM = PGXInputBPLib::ResolveDeviceManager(WorldContextObject))
	{
		DM->ClearDeviceOverride();
	}
}

UPGXInputBuffer* UPGXInputBlueprintLibrary::GetGlobalInputBuffer(const UObject* WorldContextObject)
{
	const UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetInputBuffer() : nullptr;
}

UPGXInputBuffer* UPGXInputBlueprintLibrary::GetLocalPlayerInputBuffer(const UObject* WorldContextObject, ULocalPlayer* LocalPlayer)
{
	UPGXInputSubsystem* Sub = PGXInputBPLib::ResolveInputSubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetInputBufferForLocalPlayer(LocalPlayer) : nullptr;
}

float UPGXInputBlueprintLibrary::ApplyDefaultDeadZone(const UObject* WorldContextObject, float RawAxisValue)
{
	if (!FMath::IsFinite(RawAxisValue))
	{
		return 0.0f;
	}
	const UPGXInputDeviceManager* DM = PGXInputBPLib::ResolveDeviceManager(WorldContextObject);
	const float DeadZone = IsValid(DM) ? DM->GetAnalogDeadZone() : 0.2f;
	if (FMath::Abs(RawAxisValue) < DeadZone)
	{
		return 0.0f;
	}
	const float Range = 1.0f - DeadZone;
	if (Range <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	const float Scaled = (FMath::Abs(RawAxisValue) - DeadZone) / Range;
	return FMath::Clamp(Scaled, 0.0f, 1.0f) * FMath::Sign(RawAxisValue);
}

FVector2D UPGXInputBlueprintLibrary::ApplyRadialDeadZone(const UObject* WorldContextObject, FVector2D RawStickValue)
{
	if (!FMath::IsFinite(RawStickValue.X) || !FMath::IsFinite(RawStickValue.Y))
	{
		return FVector2D::ZeroVector;
	}
	const UPGXInputDeviceManager* DM = PGXInputBPLib::ResolveDeviceManager(WorldContextObject);
	const float DeadZone = IsValid(DM) ? DM->GetAnalogDeadZone() : 0.2f;
	const float Magnitude = RawStickValue.Size();
	if (Magnitude < DeadZone || Magnitude <= KINDA_SMALL_NUMBER)
	{
		return FVector2D::ZeroVector;
	}
	const float Range = 1.0f - DeadZone;
	if (Range <= KINDA_SMALL_NUMBER)
	{
		return FVector2D::ZeroVector;
	}
	const float ScaledMagnitude = FMath::Clamp((Magnitude - DeadZone) / Range, 0.0f, 1.0f);
	return (RawStickValue / Magnitude) * ScaledMagnitude;
}

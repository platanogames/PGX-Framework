// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXInputSubsystem.h"
#include "PGXInputTypes.h"
#include "PGXInputTestTypes.generated.h"

/**
 * EN: Internal automation test override subclass verifying ShouldCreateSubsystem yielding.
 *     Guarded by bAllowTestOverrideCreation so it never suppresses UPGXInputSubsystem outside tests.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXInputTestOverrideSubsystem : public UPGXInputSubsystem
{
	GENERATED_BODY()

public:
	inline static bool bAllowTestOverrideCreation = false;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override
	{
		return bAllowTestOverrideCreation && Super::ShouldCreateSubsystem(Outer);
	}
};

/**
 * EN: Internal automation helper receiving UPGXInputDeviceManager::OnDeviceChanged broadcasts.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXInputTestDeviceDelegateReceiver : public UObject
{
	GENERATED_BODY()

public:
	int32 CallCount = 0;
	EPGXInputDeviceType LastPrevious = EPGXInputDeviceType::Unknown;
	EPGXInputDeviceType LastNew = EPGXInputDeviceType::Unknown;

	UFUNCTION()
	void HandleDeviceChanged(EPGXInputDeviceType PreviousDevice, EPGXInputDeviceType NewDevice)
	{
		++CallCount;
		LastPrevious = PreviousDevice;
		LastNew = NewDevice;
	}
};

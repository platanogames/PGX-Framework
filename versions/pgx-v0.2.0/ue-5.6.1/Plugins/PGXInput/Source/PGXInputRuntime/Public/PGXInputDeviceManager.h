// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "PGXInputTypes.h"
#include "PGXInputDeviceManager.generated.h"

class FPGXInputDeviceProcessor;
class UPGXInputConfig;
struct FKey;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FPGXInputDeviceChangedSignature, EPGXInputDeviceType, PreviousDevice, EPGXInputDeviceType, NewDevice);

/**
 * EN: Input device detection and management subsystem.
 *     Holds the observed device snapshot, hooks into Slate pre-input detection when available,
 *     and allows deterministic device overrides.
 *
 * ES: Subsistema de deteccion y gestion de dispositivos de input.
 *     Mantiene el snapshot del dispositivo observado y permite overrides deterministas.
 */
UCLASS(BlueprintType)
class PGXINPUTRUNTIME_API UPGXInputDeviceManager : public UPGXGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem Interface
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	EPGXInputDeviceType GetActiveDeviceType() const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	void SetActiveDeviceType(EPGXInputDeviceType NewDeviceType);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	void ForceDeviceType(EPGXInputDeviceType ForcedDeviceType);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	void ClearDeviceOverride();

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool HasDeviceOverride() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool IsUsingGamepad() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool IsUsingKeyboardMouse() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool IsUsingTouch() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool ShouldShowInputPrompts() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool IsGamepadSupportEnabled() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool IsAutoSwitchEnabled() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	float GetAnalogDeadZone() const;

	/** EN: Process a raw key signal (used by Slate pre-processor or deterministic tests) / ES: Procesar una senal de tecla cruda */
	void NotifyRawKeyInput(const FKey& Key);

	/** EN: Synchronize config policy flags from UPGXInputConfig / ES: Sincronizar flags de politica desde UPGXInputConfig */
	void ApplyConfigSettings(const UPGXInputConfig* Config);

	UPROPERTY(BlueprintAssignable, Category = "PGX|Input")
	FPGXInputDeviceChangedSignature OnDeviceChanged;

private:
	void SetObservedDeviceType(EPGXInputDeviceType NewDeviceType);

	TSharedPtr<FPGXInputDeviceProcessor> InputProcessor;

	UPROPERTY(Transient)
	EPGXInputDeviceType ActiveDeviceType = EPGXInputDeviceType::KeyboardMouse;

	UPROPERTY(Transient)
	EPGXInputDeviceType DeviceOverrideType = EPGXInputDeviceType::Unknown;

	UPROPERTY(Transient)
	bool bHasDeviceOverride = false;

	UPROPERTY(Transient)
	bool bEnableGamepadSupport = true;

	UPROPERTY(Transient)
	bool bAutoSwitchInputDevice = true;

	UPROPERTY(Transient)
	bool bShowInputPrompts = true;

	UPROPERTY(Transient)
	float AnalogDeadZone = 0.2f;

	UPROPERTY(Transient)
	bool bDeinitialized = false;
};

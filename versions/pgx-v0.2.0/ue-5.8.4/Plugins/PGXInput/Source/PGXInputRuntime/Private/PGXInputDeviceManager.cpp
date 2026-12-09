// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXInputDeviceManager.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "PGXInputConfig.h"
#include "PGXInputRuntime.h"
#include "PGXInputSubsystem.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Subsystems/PGXLogSubsystem.h"

class FPGXInputDeviceProcessor final : public IInputProcessor
{
public:
	explicit FPGXInputDeviceProcessor(UPGXInputDeviceManager* InOwner)
		: Owner(InOwner)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
	{
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (UPGXInputDeviceManager* Manager = Owner.Get())
		{
			Manager->NotifyRawKeyInput(InKeyEvent.GetKey());
		}
		return false;
	}

	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override
	{
		if (UPGXInputDeviceManager* Manager = Owner.Get())
		{
			const float DeadZone = Manager->GetAnalogDeadZone();
			if (FMath::Abs(InAnalogInputEvent.GetAnalogValue()) >= DeadZone)
			{
				Manager->NotifyRawKeyInput(InAnalogInputEvent.GetKey());
			}
		}
		return false;
	}

	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (UPGXInputDeviceManager* Manager = Owner.Get())
		{
			if (MouseEvent.IsTouchEvent())
			{
				Manager->NotifyRawKeyInput(EKeys::TouchKeys[0]);
			}
			else if (MouseEvent.GetCursorDelta().SizeSquared() > 1.0f)
			{
				Manager->NotifyRawKeyInput(EKeys::MouseX);
			}
		}
		return false;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (UPGXInputDeviceManager* Manager = Owner.Get())
		{
			if (MouseEvent.IsTouchEvent())
			{
				Manager->NotifyRawKeyInput(EKeys::TouchKeys[0]);
			}
			else
			{
				const FKey EffectingButton = MouseEvent.GetEffectingButton();
				Manager->NotifyRawKeyInput(EffectingButton.IsValid() ? EffectingButton : EKeys::LeftMouseButton);
			}
		}
		return false;
	}

	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent) override
	{
		if (UPGXInputDeviceManager* Manager = Owner.Get())
		{
			Manager->NotifyRawKeyInput(InWheelEvent.IsTouchEvent() ? EKeys::TouchKeys[0] : EKeys::MouseWheelAxis);
		}
		return false;
	}

	virtual const TCHAR* GetDebugName() const override
	{
		return TEXT("PGXInputDeviceProcessor");
	}

private:
	TWeakObjectPtr<UPGXInputDeviceManager> Owner;
};

bool UPGXInputDeviceManager::ShouldCreateSubsystem(UObject* Outer) const
{
	if (IsRunningDedicatedServer())
	{
		return false;
	}
	return Super::ShouldCreateSubsystem(Outer);
}

void UPGXInputDeviceManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UPGXLogSubsystem>();
	Collection.InitializeDependency<UPGXProfileSubsystem>();

	bDeinitialized = false;
	ActiveDeviceType = EPGXInputDeviceType::KeyboardMouse;
	DeviceOverrideType = EPGXInputDeviceType::Unknown;
	bHasDeviceOverride = false;
	bEnableGamepadSupport = true;
	bAutoSwitchInputDevice = true;
	bShowInputPrompts = true;
	AnalogDeadZone = 0.2f;

	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UPGXInputSubsystem* InputSubsystem = GI->GetSubsystem<UPGXInputSubsystem>())
		{
			ApplyConfigSettings(InputSubsystem->GetActiveInputConfig());
		}
	}

	const UGameInstance* GI = GetGameInstance();
	const bool bCanRegisterProcessor =
		GI && !IsRunningCommandlet() && !IsRunningDedicatedServer() &&
		FSlateApplication::IsInitialized() && FSlateApplication::Get().GetPlatformApplication().IsValid();

	if (bCanRegisterProcessor)
	{
		InputProcessor = MakeShared<FPGXInputDeviceProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}

	UE_LOG(LogPGXInput, Log, TEXT("[PGXInputDeviceManager] Initialized (SlateProcessor=%s)"),
		InputProcessor.IsValid() ? TEXT("Active") : TEXT("Skipped"));
}

void UPGXInputDeviceManager::Deinitialize()
{
	bDeinitialized = true;

	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();

	OnDeviceChanged.Clear();
	bHasDeviceOverride = false;
	DeviceOverrideType = EPGXInputDeviceType::Unknown;
	ActiveDeviceType = EPGXInputDeviceType::KeyboardMouse;

	Super::Deinitialize();
}

EPGXInputDeviceType UPGXInputDeviceManager::GetActiveDeviceType() const
{
	return bHasDeviceOverride ? DeviceOverrideType : ActiveDeviceType;
}

void UPGXInputDeviceManager::SetActiveDeviceType(EPGXInputDeviceType NewDeviceType)
{
	if (bDeinitialized || NewDeviceType == EPGXInputDeviceType::Unknown)
	{
		return;
	}
	SetObservedDeviceType(NewDeviceType);
}

void UPGXInputDeviceManager::ForceDeviceType(EPGXInputDeviceType ForcedDeviceType)
{
	if (bDeinitialized)
	{
		return;
	}

	if (ForcedDeviceType == EPGXInputDeviceType::Unknown)
	{
		ClearDeviceOverride();
		return;
	}

	const EPGXInputDeviceType PrevEffective = GetActiveDeviceType();
	bHasDeviceOverride = true;
	DeviceOverrideType = ForcedDeviceType;

	if (PrevEffective != ForcedDeviceType)
	{
		OnDeviceChanged.Broadcast(PrevEffective, ForcedDeviceType);
	}
}

void UPGXInputDeviceManager::ClearDeviceOverride()
{
	if (!bHasDeviceOverride)
	{
		return;
	}

	const EPGXInputDeviceType PrevEffective = GetActiveDeviceType();
	bHasDeviceOverride = false;
	DeviceOverrideType = EPGXInputDeviceType::Unknown;
	const EPGXInputDeviceType NewEffective = GetActiveDeviceType();

	if (!bDeinitialized && PrevEffective != NewEffective)
	{
		OnDeviceChanged.Broadcast(PrevEffective, NewEffective);
	}
}

bool UPGXInputDeviceManager::HasDeviceOverride() const
{
	return bHasDeviceOverride;
}

bool UPGXInputDeviceManager::IsUsingGamepad() const
{
	return GetActiveDeviceType() == EPGXInputDeviceType::Gamepad;
}

bool UPGXInputDeviceManager::IsUsingKeyboardMouse() const
{
	return GetActiveDeviceType() == EPGXInputDeviceType::KeyboardMouse;
}

bool UPGXInputDeviceManager::IsUsingTouch() const
{
	return GetActiveDeviceType() == EPGXInputDeviceType::Touch;
}

bool UPGXInputDeviceManager::ShouldShowInputPrompts() const
{
	return bShowInputPrompts;
}

bool UPGXInputDeviceManager::IsGamepadSupportEnabled() const
{
	return bEnableGamepadSupport;
}

bool UPGXInputDeviceManager::IsAutoSwitchEnabled() const
{
	return bAutoSwitchInputDevice;
}

float UPGXInputDeviceManager::GetAnalogDeadZone() const
{
	return AnalogDeadZone;
}

void UPGXInputDeviceManager::NotifyRawKeyInput(const FKey& Key)
{
	if (bDeinitialized || !bAutoSwitchInputDevice || !Key.IsValid())
	{
		return;
	}

	EPGXInputDeviceType Detected = EPGXInputDeviceType::Unknown;
	if (Key.IsTouch())
	{
		Detected = EPGXInputDeviceType::Touch;
	}
	else if (Key.IsGamepadKey())
	{
		if (!bEnableGamepadSupport)
		{
			return;
		}
		Detected = EPGXInputDeviceType::Gamepad;
	}
	else
	{
		Detected = EPGXInputDeviceType::KeyboardMouse;
	}

	SetObservedDeviceType(Detected);
}

void UPGXInputDeviceManager::ApplyConfigSettings(const UPGXInputConfig* Config)
{
	if (!IsValid(Config))
	{
		bEnableGamepadSupport = true;
		bAutoSwitchInputDevice = true;
		bShowInputPrompts = true;
		AnalogDeadZone = 0.2f;
		return;
	}

	bEnableGamepadSupport = Config->bEnableGamepadSupport;
	bAutoSwitchInputDevice = Config->bAutoSwitchInputDevice;
	bShowInputPrompts = Config->bShowInputPrompts;
	AnalogDeadZone = FMath::IsFinite(Config->DefaultDeadZone)
		? FMath::Clamp(Config->DefaultDeadZone, 0.0f, 1.0f)
		: 0.2f;

	if (!bEnableGamepadSupport && ActiveDeviceType == EPGXInputDeviceType::Gamepad)
	{
		SetObservedDeviceType(EPGXInputDeviceType::KeyboardMouse);
	}
}

void UPGXInputDeviceManager::SetObservedDeviceType(EPGXInputDeviceType NewDeviceType)
{
	if (NewDeviceType == EPGXInputDeviceType::Unknown || ActiveDeviceType == NewDeviceType)
	{
		return;
	}

	const EPGXInputDeviceType PrevEffective = GetActiveDeviceType();
	ActiveDeviceType = NewDeviceType;

	if (!bHasDeviceOverride && PrevEffective != ActiveDeviceType)
	{
		OnDeviceChanged.Broadcast(PrevEffective, ActiveDeviceType);
	}
}


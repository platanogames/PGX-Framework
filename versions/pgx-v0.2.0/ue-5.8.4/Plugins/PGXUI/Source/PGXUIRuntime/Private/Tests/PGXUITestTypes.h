// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXLoadingScreen.h"
#include "PGXScreen.h"
#include "PGXUISubsystem.h"
#include "PGXUITypes.h"
#include "PGXUITestTypes.generated.h"

/**
 * EN: Concrete UPGXScreen test widget for headless lifecycle and external-destruction verification.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXUITestConcreteWidget : public UPGXScreen
{
	GENERATED_BODY()
};

/**
 * EN: Concrete UPGXLoadingScreen test widget for progress clamping verification.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXUITestLoadingWidget : public UPGXLoadingScreen
{
	GENERATED_BODY()
};

/**
 * EN: Internal automation override subclass verifying ShouldCreateSubsystem yielding.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXUITestOverrideSubsystem : public UPGXUISubsystem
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
 * EN: Internal automation event receiver capturing UI manager delegates.
 */
UCLASS(Hidden, NotBlueprintable)
class UPGXUITestEventReceiver : public UObject
{
	GENERATED_BODY()

public:
	int32 ScreensOpened = 0;
	int32 ScreensClosed = 0;
	int32 NotificationsQueued = 0;
	int32 NotificationsDismissed = 0;
	int32 WidgetsAcquired = 0;
	int32 WidgetsReleased = 0;
	FPGXUIScreenEntry LastClosedScreen;

	UFUNCTION()
	void HandleScreenOpened(const FPGXUIScreenEntry& Entry) { ++ScreensOpened; }

	UFUNCTION()
	void HandleScreenClosed(const FPGXUIScreenEntry& Entry)
	{
		++ScreensClosed;
		LastClosedScreen = Entry;
	}

	UFUNCTION()
	void HandleNotificationQueued(const FPGXUINotificationEntry& Entry) { ++NotificationsQueued; }

	UFUNCTION()
	void HandleNotificationDismissed(const FPGXUINotificationEntry& Entry) { ++NotificationsDismissed; }

	UFUNCTION()
	void HandleWidgetAcquired(const FPGXWidgetPoolEntry& Entry) { ++WidgetsAcquired; }

	UFUNCTION()
	void HandleWidgetReleased(const FPGXWidgetPoolEntry& Entry) { ++WidgetsReleased; }
};

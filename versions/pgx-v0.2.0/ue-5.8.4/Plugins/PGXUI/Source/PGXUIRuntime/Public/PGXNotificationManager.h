// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXUITypes.h"
#include "UObject/Object.h"
#include "PGXNotificationManager.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXUINotificationEventSignature, const FPGXUINotificationEntry&, NotificationEntry);
DECLARE_MULTICAST_DELEGATE_OneParam(FPGXUINotificationEventNative, const FPGXUINotificationEntry&);

/**
 * EN: Notification queue manager.
 *     Handles queued notification messages with deterministic priority/FIFO ordering,
 *     bounded queue capacity, finite display duration validation, and expiration support.
 *
 * ES: Manager de cola de notificaciones.
 *     Maneja mensajes en cola con orden determinista por prioridad/FIFO, capacidad acotada,
 *     validacion finita de duracion y expiracion temporal.
 */
UCLASS(BlueprintType)
class PGXUIRUNTIME_API UPGXNotificationManager : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(float InDefaultDisplayTimeSeconds, int32 InMaxQueueDepth = 32);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult EnqueueNotification(const FPGXUINotificationRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult DismissNotification(FPGXUIHandle NotificationHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	int32 ExpireNotifications(double CurrentTimeSeconds = -1.0);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	bool HasNotification(FPGXUIHandle NotificationHandle) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	int32 GetQueuedNotificationCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	int32 GetMaxQueueDepth() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	TArray<FPGXUINotificationEntry> GetNotificationQueueSnapshot() const;

	void Clear(bool bClearDelegates = false);

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUINotificationEventSignature OnNotificationQueued;

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUINotificationEventSignature OnNotificationDismissed;

	FPGXUINotificationEventNative OnNotificationQueuedNative;
	FPGXUINotificationEventNative OnNotificationDismissedNative;

private:
	struct FInternalQueueRecord
	{
		FPGXUINotificationEntry Entry;
		uint64 SequenceNumber = 0;
	};

	const FInternalQueueRecord* FindQueuedRecord(FPGXUIHandle NotificationHandle) const;
	FInternalQueueRecord* FindQueuedRecord(FPGXUIHandle NotificationHandle);
	void NotifyQueued(const FPGXUINotificationEntry& Entry);
	void NotifyDismissed(const FPGXUINotificationEntry& Entry);

	TArray<FInternalQueueRecord> NotificationRecords;

	UPROPERTY(Transient)
	float DefaultDisplayTimeSeconds = 3.0f;

	UPROPERTY(Transient)
	int32 MaxQueueDepth = 32;

	uint64 NextSequenceNumber = 1;
};
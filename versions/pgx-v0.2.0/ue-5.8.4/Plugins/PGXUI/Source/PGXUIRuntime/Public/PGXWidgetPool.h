// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXUITypes.h"
#include "UObject/Object.h"
#include "PGXWidgetPool.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXUIWidgetPoolEventSignature, const FPGXWidgetPoolEntry&, PoolEntry);
DECLARE_MULTICAST_DELEGATE_OneParam(FPGXUIWidgetPoolEventNative, const FPGXWidgetPoolEntry&);

/**
 * EN: State-only widget pool for lists, grids, and repetitive UI elements.
 *     Tracks unique handle acquire/release lifecycle, double-release guards, and capacity limits.
 *
 * ES: Pool de widgets solo de estado para listas, grids y elementos repetitivos.
 *     Registra ciclo de vida con handles unicos, guardia contra doble release y limites de capacidad.
 */
UCLASS(BlueprintType)
class PGXUIRUNTIME_API UPGXWidgetPool : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(int32 InCapacity);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult AcquireWidget(TSubclassOf<UUserWidget> WidgetClass, FString DebugName);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult ReleaseWidget(FPGXUIHandle WidgetHandle);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	bool HasAcquiredWidget(FPGXUIHandle WidgetHandle) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	int32 GetCapacity() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	int32 GetAcquiredCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	int32 GetAvailableCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	TArray<FPGXWidgetPoolEntry> GetPoolSnapshot() const;

	void Clear(bool bClearDelegates = false);

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUIWidgetPoolEventSignature OnWidgetAcquired;

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUIWidgetPoolEventSignature OnWidgetReleased;

	FPGXUIWidgetPoolEventNative OnWidgetAcquiredNative;
	FPGXUIWidgetPoolEventNative OnWidgetReleasedNative;

private:
	FPGXWidgetPoolEntry* FindPoolEntry(FPGXUIHandle WidgetHandle);
	const FPGXWidgetPoolEntry* FindPoolEntry(FPGXUIHandle WidgetHandle) const;
	void NotifyAcquired(const FPGXWidgetPoolEntry& Entry);
	void NotifyReleased(const FPGXWidgetPoolEntry& Entry);

	UPROPERTY(Transient)
	TArray<FPGXWidgetPoolEntry> PoolEntries;

	TSet<FGuid> ReleasedHandleIds;

	UPROPERTY(Transient)
	int32 Capacity = 16;
};
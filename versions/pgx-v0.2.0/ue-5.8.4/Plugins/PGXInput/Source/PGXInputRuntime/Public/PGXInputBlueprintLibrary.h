// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXInputTypes.h"
#include "PGXInputBlueprintLibrary.generated.h"

class ULocalPlayer;
class UPGXInputBuffer;
class UPGXInputConfig;
class UPGXInputContext;

/**
 * EN: Canonical Blueprint entry point for PGX Input operations.
 *     Provides context activation, device state queries, input buffering, and dead-zone helpers.
 *
 * ES: Punto de entrada Blueprint canonico para operaciones de PGX Input.
 *     Provee activacion de contextos, consultas de dispositivo, buffer de input y helpers de zona muerta.
 */
UCLASS()
class PGXINPUTRUNTIME_API UPGXInputBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ── Core Context Operations ─────────────────────────────────────────────

	UFUNCTION(BlueprintCallable, Category = "PGX|Input", meta = (WorldContext = "WorldContextObject"))
	static FPGXInputContextResult ActivateInputContext(const UObject* WorldContextObject, FGameplayTag ContextTag, int32 PriorityOverride = -1);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input", meta = (WorldContext = "WorldContextObject"))
	static FPGXInputContextResult ActivateInputContextForLocalPlayer(const UObject* WorldContextObject, FGameplayTag ContextTag, ULocalPlayer* LocalPlayer, int32 PriorityOverride = -1);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input", meta = (WorldContext = "WorldContextObject"))
	static FPGXInputContextResult DeactivateInputContext(const UObject* WorldContextObject, FGameplayTag ContextTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input", meta = (WorldContext = "WorldContextObject"))
	static FPGXInputContextResult DeactivateInputContextForLocalPlayer(const UObject* WorldContextObject, FGameplayTag ContextTag, ULocalPlayer* LocalPlayer);

	// ── Context Queries ─────────────────────────────────────────────────────

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static bool IsInputContextActive(const UObject* WorldContextObject, FGameplayTag ContextTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static TArray<FPGXActiveInputContextEntry> GetActiveInputContexts(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXInputContext* FindInputContextAsset(const UObject* WorldContextObject, FGameplayTag ContextTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXInputConfig* GetActiveInputConfig(const UObject* WorldContextObject);

	// ── Device Management ───────────────────────────────────────────────────

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static EPGXInputDeviceType GetActiveInputDeviceType(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static bool ShouldShowInputPrompts(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input|Advanced", meta = (WorldContext = "WorldContextObject"))
	static void ForceInputDeviceType(const UObject* WorldContextObject, EPGXInputDeviceType ForcedDeviceType);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input|Advanced", meta = (WorldContext = "WorldContextObject"))
	static void ClearInputDeviceOverride(const UObject* WorldContextObject);

	// ── Input Buffer & Analog Dead-Zone Helpers ─────────────────────────────

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXInputBuffer* GetGlobalInputBuffer(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input|Advanced", meta = (WorldContext = "WorldContextObject"))
	static UPGXInputBuffer* GetLocalPlayerInputBuffer(const UObject* WorldContextObject, ULocalPlayer* LocalPlayer);

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static float ApplyDefaultDeadZone(const UObject* WorldContextObject, float RawAxisValue);

	UFUNCTION(BlueprintPure, Category = "PGX|Input|Query", meta = (WorldContext = "WorldContextObject"))
	static FVector2D ApplyRadialDeadZone(const UObject* WorldContextObject, FVector2D RawStickValue);
};

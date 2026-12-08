// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXUITypes.h"
#include "PGXUIBlueprintLibrary.generated.h"

class APlayerController;
class UPGXNotificationManager;
class UPGXScreenDefinition;
class UPGXScreenManager;
class UPGXUIConfig;
class UPGXWidgetPool;
class UUserWidget;

/**
 * EN: Canonical Blueprint entry point for PGX UI operations.
 *     Provides screen push/pop, notification queueing/dismissal, widget pooling, and view snapshot helpers.
 *
 * ES: Punto de entrada Blueprint canonico para operaciones PGX UI.
 *     Provee push/pop de pantallas, cola de notificaciones, pooling de widgets y snapshots de vista.
 */
UCLASS()
class PGXUIRUNTIME_API UPGXUIBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ── Screen Stack ────────────────────────────────────────────────────────

	UFUNCTION(BlueprintCallable, Category = "PGX|UI", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult PushScreen(const UObject* WorldContextObject, FGameplayTag ScreenTag, const FString& DebugName, int32 Layer = 0, bool bIsModal = false, UUserWidget* Widget = nullptr, APlayerController* OwningPlayer = nullptr);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult OpenScreenFromDefinition(const UObject* WorldContextObject, const UPGXScreenDefinition* Definition, APlayerController* OwningPlayer = nullptr);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult PopScreen(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult CloseScreen(const UObject* WorldContextObject, FPGXUIHandle ScreenHandle);

	// ── Notifications ───────────────────────────────────────────────────────

	UFUNCTION(BlueprintCallable, Category = "PGX|UI", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult EnqueueNotification(const UObject* WorldContextObject, const FPGXUINotificationRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult DismissNotification(const UObject* WorldContextObject, FPGXUIHandle NotificationHandle);

	// ── Widget Pool ─────────────────────────────────────────────────────────

	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Advanced", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult AcquirePooledWidget(const UObject* WorldContextObject, TSubclassOf<UUserWidget> WidgetClass, const FString& DebugName);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Advanced", meta = (WorldContext = "WorldContextObject"))
	static FPGXUIResult ReleasePooledWidget(const UObject* WorldContextObject, FPGXUIHandle WidgetHandle);

	// ── Queries & View Snapshots ────────────────────────────────────────────

	UFUNCTION(BlueprintPure, Category = "PGX|UI|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXScreenManager* GetScreenManager(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|UI|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXNotificationManager* GetNotificationManager(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|UI|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXWidgetPool* GetWidgetPool(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|UI|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXUIConfig* GetActiveUIConfig(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|UI|Query", meta = (WorldContext = "WorldContextObject"))
	static EPGXUIInputFocusMode GetEffectiveInputFocusMode(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Advanced", meta = (WorldContext = "WorldContextObject"))
	static bool PublishViewSnapshot(const UObject* WorldContextObject, const FPGXUIViewSnapshot& Snapshot);
};

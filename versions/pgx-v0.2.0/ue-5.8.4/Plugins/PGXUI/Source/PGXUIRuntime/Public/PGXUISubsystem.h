// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "PGXUITypes.h"
#include "Utils/FPGXConsoleCommandRegistry.h"
#include "Utils/FPGXDelegateGuard.h"
#include "PGXUISubsystem.generated.h"

class ULocalPlayer;
class UPGXNotificationManager;
class UPGXScreenManager;
class UPGXUIConfig;
class UPGXWidgetPool;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXUIViewSnapshotSignature, const FPGXUIViewSnapshot&, Snapshot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXUISuspensionSignature, bool, bIsSuspended);

/**
 * EN: Central UI manager.
 *     Resolves UPGXUIConfig via Settings, guards Dedicated Server and LocalPlayer teardown,
 *     and owns screen stack, notification queue, widget pool, and view snapshot state.
 *
 * ES: Manager central de UI.
 *     Resuelve UPGXUIConfig via Settings, protege Dedicated Server y teardown de LocalPlayer,
 *     y posee el stack de pantallas, cola de notificaciones, pool de widgets y snapshots de vista.
 */
UCLASS(BlueprintType)
class PGXUIRUNTIME_API UPGXUISubsystem : public UPGXGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem Interface
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	UPGXScreenManager* GetScreenManager() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	UPGXNotificationManager* GetNotificationManager() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	UPGXWidgetPool* GetWidgetPool() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	UPGXUIConfig* GetUIConfig() const;

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	void SetUIConfig(UPGXUIConfig* NewConfig);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	bool PublishViewSnapshot(const FPGXUIViewSnapshot& Snapshot);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	bool GetViewSnapshot(FGameplayTag SourceTag, FPGXUIViewSnapshot& OutSnapshot) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	TArray<FPGXUIViewSnapshot> GetAllViewSnapshots() const;

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	void SetUISuspended(bool bInSuspended);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	bool IsUISuspended() const;

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUIViewSnapshotSignature OnViewSnapshotPublished;

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUISuspensionSignature OnSuspensionChanged;

#if WITH_DEV_AUTOMATION_TESTS
	void InjectTestUIConfig(UPGXUIConfig* InConfig);
	void ResetUIManagersForTesting();
#endif

private:
	void EnsureRuntimeObjects();
	void ApplyConfigToManagers();
	void HandleLocalPlayerRemoved(ULocalPlayer* RemovedLocalPlayer);

#if !UE_BUILD_SHIPPING
	void ConsoleCmdStatus();
	void ConsoleCmdScreens();
	void ConsoleCmdNotifications();
	void ConsoleCmdPool();
#endif

	UPROPERTY(Transient)
	TObjectPtr<UPGXUIConfig> UIConfig;

	UPROPERTY(Transient)
	TObjectPtr<UPGXScreenManager> ScreenManager;

	UPROPERTY(Transient)
	TObjectPtr<UPGXNotificationManager> NotificationManager;

	UPROPERTY(Transient)
	TObjectPtr<UPGXWidgetPool> WidgetPool;

	UPROPERTY(Transient)
	TMap<FGameplayTag, FPGXUIViewSnapshot> ViewSnapshots;

	TArray<TUniquePtr<FPGXDelegateGuard>> DelegateGuards;

#if !UE_BUILD_SHIPPING
	TUniquePtr<FPGXConsoleCommandRegistry> ConsoleCommands;
#endif

	bool bIsSuspended = false;
	bool bDeinitialized = false;
};
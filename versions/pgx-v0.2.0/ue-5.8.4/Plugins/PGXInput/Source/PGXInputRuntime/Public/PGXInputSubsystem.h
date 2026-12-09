// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Interfaces/PGXTaggedRegistry.h"
#include "PGXInputTypes.h"
#include "UObject/ObjectKey.h"
#include "Utils/FPGXConsoleCommandRegistry.h"
#include "Utils/FPGXDelegateGuard.h"
#include "PGXInputSubsystem.generated.h"

class UPGXInputBuffer;
class UPGXInputConfig;
class UPGXInputContext;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;

/**
 * EN: Input context manager subsystem.
 *     Activates/deactivates GameplayTag addressed input contexts deterministically
 *     and synchronizes Enhanced Input mappings across active LocalPlayers.
 *
 * ES: Subsistema manager de contextos de input.
 *     Activa/desactiva contextos de input direccionados por GameplayTag de forma determinista
 *     y sincroniza mappings de Enhanced Input entre LocalPlayers activos.
 */
UCLASS(BlueprintType)
class PGXINPUTRUNTIME_API UPGXInputSubsystem : public UPGXGameInstanceSubsystem, public IPGXTaggedRegistry
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem Interface
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	FPGXInputContextResult ActivateContext(FGameplayTag ContextTag, int32 PriorityOverride = -1);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	FPGXInputContextResult ActivateContextForLocalPlayer(FGameplayTag ContextTag, ULocalPlayer* LocalPlayer, int32 PriorityOverride = -1);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	FPGXInputContextResult DeactivateContext(FGameplayTag ContextTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	FPGXInputContextResult DeactivateContextForLocalPlayer(FGameplayTag ContextTag, ULocalPlayer* LocalPlayer);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	void DeactivateAllContexts();

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	void DeactivateAllContextsForLocalPlayer(ULocalPlayer* LocalPlayer);

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	void SetInputConfig(UPGXInputConfig* NewConfig);

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	bool IsContextActive(FGameplayTag ContextTag) const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	TArray<FPGXActiveInputContextEntry> GetActiveContexts() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	int32 GetActiveContextCount() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	UPGXInputContext* FindContextAsset(FGameplayTag ContextTag) const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	UPGXInputConfig* GetActiveInputConfig() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Input")
	UPGXInputBuffer* GetInputBuffer() const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Input")
	UPGXInputBuffer* GetInputBufferForLocalPlayer(ULocalPlayer* LocalPlayer);

	// EN: IPGXTaggedRegistry integration — input context cache facade.
	// ES: Adopcion IPGXTaggedRegistry — fachada del cache de contextos de input.
	virtual bool HasEntryByTag(FGameplayTag Tag) const override;
	virtual int32 GetCount() const override;
	virtual void GetSnapshot(TArray<FGameplayTag>& OutTags) const override;

#if WITH_DEV_AUTOMATION_TESTS
	void InjectTestInputConfig(UPGXInputConfig* InConfig);
	void InjectTestContext(UPGXInputContext* InContext);
	void ClearTestContexts();
	void ClearTestInputConfig();
#endif

private:
	void EnsureRuntimeObjects();
	void RebuildContextCache();
	void ActivateStartupContexts();
	void SyncDeviceManagerConfig();
	void ConfigureAllBuffers();
	void SortActiveContexts();
	void PruneStaleLocalPlayers();
	void HandleLocalPlayerAdded(ULocalPlayer* NewLocalPlayer);
	void HandleLocalPlayerRemoved(ULocalPlayer* RemovedLocalPlayer);
	int32 ResolvePriority(FGameplayTag ContextTag, const UPGXInputContext* Context, int32 PriorityOverride) const;
	UInputMappingContext* ResolveMappingContext(FGameplayTag ContextTag, const UPGXInputContext* Context, bool bAllowSyncLoad) const;
	bool IsMappingContextStillUsedOnLocalPlayer(
		ULocalPlayer* LocalPlayer,
		const UInputMappingContext* MappingContext,
		FGameplayTag ExcludedContextTag,
		int32& OutHighestRemainingPriority) const;
	FPGXInputContextResult ResolveEnhancedInputApplyTargets(
		FGameplayTag ContextTag,
		ULocalPlayer* LocalPlayer,
		UPGXInputContext*& OutContext,
		UInputMappingContext*& OutMappingContext,
		UEnhancedInputLocalPlayerSubsystem*& OutEnhancedInputSubsystem) const;
	void RemoveAppliedContextFromLocalPlayer(ULocalPlayer* LocalPlayer, FGameplayTag ContextTag);
	void RemoveAppliedContextsPrunedByExclusive(int32 ResolvedPriority, FGameplayTag ExcludedContextTag);

#if !UE_BUILD_SHIPPING
	void ConsoleCmdStatus();
	void ConsoleCmdContexts();
#endif

	UPROPERTY(Transient)
	TObjectPtr<UPGXInputConfig> InputConfig;

	UPROPERTY(Transient)
	TObjectPtr<UPGXInputBuffer> InputBuffer;

	UPROPERTY(Transient)
	TArray<FPGXLocalPlayerInputBufferEntry> LocalPlayerBuffers;

	UPROPERTY(Transient)
	TArray<FPGXActiveInputContextEntry> ActiveContexts;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UPGXInputContext>> ContextCache;

	TMap<FGameplayTag, int32> ConfigPriorityOverrides;
	TMap<TObjectKey<ULocalPlayer>, TSet<FGameplayTag>> AppliedContextsByLocalPlayer;
	TArray<TUniquePtr<FPGXDelegateGuard>> DelegateGuards;

#if !UE_BUILD_SHIPPING
	TUniquePtr<FPGXConsoleCommandRegistry> ConsoleCommands;
#endif

	bool bDeinitialized = false;
};

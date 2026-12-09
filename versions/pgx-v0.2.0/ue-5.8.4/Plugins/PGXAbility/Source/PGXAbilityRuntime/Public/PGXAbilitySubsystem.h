// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "GameplayTagContainer.h"
#include "PGXAbilityTypes.h"
#include "Utils/FPGXConsoleCommandRegistry.h"
#include "PGXAbilitySubsystem.generated.h"

class UPGXAbilityComponent;
class UPGXAbilityConfig;
class UWorld;

DECLARE_MULTICAST_DELEGATE_TwoParams(FPGXOnAbilityActivatedNative, UPGXAbilityComponent* /*Component*/, FGameplayTag /*AbilityTag*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FPGXOnComponentRegisteredNative, UPGXAbilityComponent* /*Component*/, bool /*bRegistered*/);

/**
 * EN: Central ability system coordinator.
 *     Resolves Config DA explicitly from Settings, maintains a GameInstance-scoped registry of
 *     active UPGXAbilityComponent instances, tracks bounded effect history, and exposes
 *     read-only snapshot surfaces for the Inspector.
 *
 * ES: Coordinador central del sistema de abilities.
 *     Resuelve Config DA explicitamente desde Settings, mantiene un registro GameInstance
 *     de UPGXAbilityComponent activos y expone snapshots para el Inspector.
 */
UCLASS()
class PGXABILITYRUNTIME_API UPGXAbilitySubsystem : public UPGXGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem interface

	void RegisterComponent(UPGXAbilityComponent* Component);
	void UnregisterComponent(UPGXAbilityComponent* Component);

	TArray<TWeakObjectPtr<UPGXAbilityComponent>> GetComponentRegistry() const;
	int32 GetActiveAbilityCount() const;
	int32 GetRegisteredComponentCount() const;

	void RecordEffectHistory(FGameplayTag EffectTag, const FString& TargetActorName, bool bApplied);
	const TArray<FPGXAbilityEffectHistoryEntry>& GetRecentEffectHistory() const { return RecentEffectHistory; }

	FPGXOnAbilityActivatedNative OnAbilityActivatedNative;
	FPGXOnComponentRegisteredNative OnComponentRegisteredNative;

	/** EN: Resolved Config DA, or nullptr if unset in Settings. / ES: Config DA resuelto, o nullptr si no esta asignado. */
	const UPGXAbilityConfig* GetActiveConfig() const { return ActiveConfig; }

	/** EN: Active Config DA or UPGXAbilityConfig CDO defaults when unassigned. / ES: Config DA activo o defaults del CDO. */
	const UPGXAbilityConfig* GetEffectiveConfig() const;

	/** EN: Override active config at runtime (or pass nullptr to reset to Settings/defaults). / ES: Reemplazar config activa en runtime. */
	void SetActiveConfig(const UPGXAbilityConfig* NewConfig);

private:
	void DiscoverConfig();
	void PruneStaleComponents();

#if !UE_BUILD_SHIPPING
	void ConsoleCmdComponents();
	void ConsoleCmdStatus();
	TUniquePtr<FPGXConsoleCommandRegistry> ConsoleCommands;
#endif

	UPROPERTY(Transient)
	TObjectPtr<const UPGXAbilityConfig> ActiveConfig;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UPGXAbilityComponent>> ComponentRegistry;

	UPROPERTY(Transient)
	TArray<FPGXAbilityEffectHistoryEntry> RecentEffectHistory;

	bool bDeinitialized = false;
};

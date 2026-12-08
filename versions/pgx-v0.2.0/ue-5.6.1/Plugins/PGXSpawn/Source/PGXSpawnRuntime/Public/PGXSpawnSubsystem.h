// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXWorldSubsystem.h"
#include "Engine/TimerHandle.h"
#include "GameplayTagContainer.h"
#include "PGXSpawnTypes.h"
#include "PGXSpawnSubsystem.generated.h"

class AActor;
class APGXSpawnVolume;
class FPGXSpawnRuntimeModule;
class UPGXSpawnConfig;
class UPGXWaveDefinition;
class UWorld;

USTRUCT()
struct FPGXSpawnPooledActorEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	UPROPERTY()
	bool bOriginalHiddenInGame = false;

	UPROPERTY()
	bool bOriginalCollisionEnabled = true;

	UPROPERTY()
	bool bOriginalTickEnabled = true;

	UPROPERTY()
	TArray<bool> OriginalComponentTickStates;
};

USTRUCT()
struct FPGXSpawnPoolClassBucket
{
	GENERATED_BODY()

	UPROPERTY()
	TSubclassOf<AActor> SpawnClass;

	UPROPERTY()
	TArray<FPGXSpawnPooledActorEntry> Entries;
};

USTRUCT()
struct FPGXSpawnTrackedActor
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	UPROPERTY()
	FGameplayTag SourceTag;
};

USTRUCT()
struct FPGXSpawnWaveRuntimeState
{
	GENERATED_BODY()

	FPGXSpawnRequestHandle WaveHandle;

	UPROPERTY()
	TObjectPtr<UPGXWaveDefinition> WaveDef = nullptr;

	FGameplayTag WaveTag;
	int32 SpawnedSoFar = 0;
	double StartedTime = 0.0;
	double LastSpawnTime = 0.0;
	EPGXSpawnRequestStatus Status = EPGXSpawnRequestStatus::None;
	TArray<FPGXSpawnRequestHandle> SpawnedRecordHandles;
	FTimerHandle TimerHandle;
};

/**
 * EN: World spawn manager. Manages spawn validation, live actor budget tracking,
 *     IPGXPoolable-compliant actor pooling, and world-timer wave scheduling.
 *
 * ES: Manager de spawn por mundo. Gestiona validacion, presupuesto de actores vivos,
 *     pooling compatible con IPGXPoolable y scheduler de oleadas con timers de mundo.
 */
UCLASS(BlueprintType)
class PGXSPAWNRUNTIME_API UPGXSpawnSubsystem : public UPGXWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn")
	FPGXSpawnResult ValidateSpawnRequest(const FPGXSpawnRequest& Request) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn")
	FPGXSpawnResult ExecuteSpawnRequest(const FPGXSpawnRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn")
	FPGXSpawnResult RegisterSpawnRecord(const FPGXSpawnRequest& Request, AActor* SpawnedActor = nullptr);

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn")
	FPGXSpawnResult CompleteSpawnRecord(FPGXSpawnRequestHandle Handle, EPGXSpawnResultCode ResultCode = EPGXSpawnResultCode::Success, AActor* SpawnedActor = nullptr, FString Message = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn")
	FPGXSpawnResult CancelSpawnRecord(FPGXSpawnRequestHandle Handle, FString Message = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn")
	int32 CleanupInactiveSpawnRecords();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn")
	bool HasSpawnRecord(FPGXSpawnRequestHandle Handle) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn")
	int32 GetActiveSpawnCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn")
	int32 GetTotalSpawnRecordCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn")
	TArray<FPGXSpawnRecord> GetSpawnRecordsSnapshot() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn")
	TArray<FPGXSpawnRecord> GetLastCleanedSpawnRecordsSnapshot() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn")
	UPGXSpawnConfig* GetActiveSpawnConfig() const;

	// ========================================================================
	// Wave scheduling and bookkeeping
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Wave")
	FPGXSpawnResult StartWave(UPGXWaveDefinition* WaveDef);

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Wave")
	FPGXSpawnResult CancelWave(FGameplayTag WaveTag);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn|Wave")
	TArray<FPGXSpawnRecord> GetActiveWavesSnapshot() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Spawn|Wave")
	TArray<FPGXSpawnWaveSnapshot> GetActiveWaveStatesSnapshot() const;

	// ========================================================================
	// Delegates
	// ========================================================================

	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnPGXBudgetWarning, int32, CurrentCount, int32, MaxCount);
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPGXActorSpawned, const FPGXSpawnResult&, SpawnResult);
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPGXWaveStateChanged, const FPGXSpawnWaveSnapshot&, WaveSnapshot);

	UPROPERTY(BlueprintAssignable, Category = "PGX|Spawn|Delegates")
	FOnPGXBudgetWarning OnBudgetWarning;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Spawn|Delegates")
	FOnPGXActorSpawned OnActorSpawned;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Spawn|Delegates")
	FOnPGXWaveStateChanged OnWaveCompleted;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Spawn|Delegates")
	FOnPGXWaveStateChanged OnWaveFailed;

	// ========================================================================
	// Volume registration
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Volume")
	int32 RegisterVolume(APGXSpawnVolume* Volume);

	// ========================================================================
	// Runtime diagnostics snapshot
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Debug")
	FPGXSpawnDebugSnapshot GetDebugSnapshot() const;

	// ========================================================================
	// Spawn condition evaluator
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Condition")
	bool EvaluateConditions(const FPGXSpawnRequest& Request, const TArray<FPGXSpawnConditionDefinition>& Conditions) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Condition")
	bool EvaluateCondition(const FPGXSpawnConditionDefinition& Condition, const FPGXSpawnRequest& Request) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Condition")
	void SetCurrentTimeOfDayHours(float InHour);

	UFUNCTION(BlueprintPure, Category = "PGX|Spawn|Condition")
	float GetCurrentTimeOfDayHours() const { return CurrentTimeOfDayHours; }

	// ========================================================================
	// Actor pool API
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Pool")
	void ReturnActorToPool(AActor* Actor);

	UFUNCTION(BlueprintCallable, Category = "PGX|Spawn|Pool")
	int32 PrewarmPoolForClass(TSubclassOf<AActor> SpawnClass, int32 Count = -1);

	static bool IsValidSpawnTransform(const FTransform& Transform);

#if WITH_DEV_AUTOMATION_TESTS
	void InjectTestSpawnConfig(UPGXSpawnConfig* InConfig);
	void ClearSpawnRecordsForTesting();
	FPGXSpawnResult ExecuteSpawnRequestForTesting(UWorld* World, const FPGXSpawnRequest& Request);
	void SetForceNextSpawnActorFailureForTesting(bool bInForceFailure);
	bool StepWaveForTesting(FPGXSpawnRequestHandle WaveHandle);
#endif

private:
	friend class FPGXSpawnRuntimeModule;

	UFUNCTION()
	void HandleManagedActorDestroyed(AActor* DestroyedActor);

	const UPGXSpawnConfig* GetEffectiveConfig() const;
	bool IsRecordActive(const FPGXSpawnRecord& Record) const;
	int32 GetMaxConcurrentSpawnBudget() const;
	int32 CountActiveForSourceTag(FGameplayTag SourceTag) const;
	FPGXSpawnResult ExecuteSpawnRequestInWorld(UWorld* World, const FPGXSpawnRequest& Request);
	void AppendLifecycleEvent(FPGXSpawnRecord& Record, EPGXSpawnLifecycleEventType EventType, EPGXSpawnResultCode ResultCode, const FString& Message) const;
	double GetCurrentTimestampSeconds() const;
	void TrackManagedActor(AActor* Actor, FGameplayTag SourceTag);
	void UntrackManagedActor(const AActor* Actor);
	bool IsActorTracked(const AActor* Actor) const;
	bool IsActorInPool(const AActor* Actor) const;
	void EnforceResolvedHistoryLimit();
	void BroadcastSpawnEvent(const FPGXSpawnRecord& Record) const;

	void ExecuteWaveSpawnTick(FPGXSpawnRequestHandle WaveHandle);
	int32 FindWaveIndex(FPGXSpawnRequestHandle WaveHandle) const;
	FPGXSpawnWaveSnapshot BuildWaveSnapshot(const FPGXSpawnWaveRuntimeState& Wave) const;

	AActor* AcquireFromPool(TSubclassOf<AActor> SpawnClass, const FTransform& TargetTransform);
	void ReleaseToPool(AActor* Actor);
	void UpdateBudgetTracking();

	UPROPERTY(Transient)
	TObjectPtr<UPGXSpawnConfig> SpawnConfig = nullptr;

	UPROPERTY(Transient)
	TMap<FGuid, FPGXSpawnRecord> SpawnRecords;

	UPROPERTY(Transient)
	TArray<FPGXSpawnRecord> LastCleanedSpawnRecords;

	UPROPERTY(Transient)
	TArray<FPGXSpawnWaveRuntimeState> ActiveWaves;

	UPROPERTY(Transient)
	TArray<FPGXSpawnPoolClassBucket> ObjectPoolBuckets;

	UPROPERTY(Transient)
	TArray<FPGXSpawnTrackedActor> LiveManagedActors;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<APGXSpawnVolume>> RegisteredVolumes;

	int32 PeakConcurrentActors = 0;
	int32 MaxResolvedRecordHistory = 512;
	float CurrentTimeOfDayHours = 12.0f;
	bool bBudgetWarningActive = false;
	bool bUpdatingBudget = false;
	bool bIsDeinitializing = false;

#if !UE_BUILD_SHIPPING
	void HandleConsoleList(const TArray<FString>& Args);
	void HandleConsoleCleanup(const TArray<FString>& Args);
	void HandleConsoleBudget(const TArray<FString>& Args);
	void HandleConsoleWaves(const TArray<FString>& Args);
	void HandleConsoleTriggerPoint(const TArray<FString>& Args);
	void HandleConsolePoolClear(const TArray<FString>& Args);
#endif

#if WITH_DEV_AUTOMATION_TESTS
	bool bForceNextSpawnActorFailureForTesting = false;
#endif
};

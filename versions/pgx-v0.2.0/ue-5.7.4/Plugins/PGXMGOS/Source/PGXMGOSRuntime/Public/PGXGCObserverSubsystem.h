// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Base/PGXEngineSubsystem.h"
#include "PGXMGOSTypes.h"
#include "PGXMGOSDelegates.h"
#include "PGXGCObserverSubsystem.generated.h"

class UPGXGCObserverConfig;
class UPGXProfileSubsystem;
class UGameInstance;
class UWorld;
struct IConsoleCommand;
struct FPGXResolvedProfile;
struct FPGXMGOSTestAccess;

/**
 * EN: GC Observability Subsystem — captures pre/post GC snapshots, computes diffs,
 *     classifies behavioral patterns, and emits typed events without modifying the engine.
 *     Lives as UEngineSubsystem (entire application lifetime).
 *
 * ES: Subsistema de Observabilidad GC — captura snapshots pre/post GC, computa diffs,
 *     clasifica patrones comportamentales y emite eventos tipados sin modificar el engine.
 *     Vive como UEngineSubsystem (toda la vida de la aplicacion).
 */
UCLASS(BlueprintType)
class PGXMGOSRUNTIME_API UPGXGCObserverSubsystem : public UPGXEngineSubsystem
{
	GENERATED_BODY()

public:
	// ====================================================================
	// Lifecycle
	// ====================================================================

	//~ Begin USubsystem Interface
	void Initialize(FSubsystemCollectionBase& Collection) override;
	void Deinitialize() override;
	//~ End USubsystem Interface

	// ====================================================================
	// Dynamic Delegates (BP-compatible)
	// ====================================================================

	/** EN: Fired at the start of a GC cycle / ES: Se dispara al inicio de un ciclo GC */
	UPROPERTY(BlueprintAssignable, Category = "PGX|MGOS|Events")
	FOnPGXGCStarted OnGCStarted;

	/** EN: Fired when a GC cycle completes / ES: Se dispara cuando un ciclo GC completa */
	UPROPERTY(BlueprintAssignable, Category = "PGX|MGOS|Events")
	FOnPGXGCCompleted OnGCCompleted;

	/** EN: Fired when the profile state changes / ES: Se dispara cuando cambia el estado del perfil */
	UPROPERTY(BlueprintAssignable, Category = "PGX|MGOS|Events")
	FOnPGXGCProfileStateChanged OnProfileStateChanged;

	/** EN: Fired when an incident is raised / ES: Se dispara cuando se genera un incidente */
	UPROPERTY(BlueprintAssignable, Category = "PGX|MGOS|Events")
	FOnPGXGCIncidentRaised OnIncidentRaised;

	// ====================================================================
	// Native Delegates (C++ only)
	// ====================================================================

	FOnPGXGCStartedNative OnGCStartedNative;
	FOnPGXGCCompletedNative OnGCCompletedNative;
	FOnPGXGCProfileStateChangedNative OnProfileStateChangedNative;
	FOnPGXGCIncidentRaisedNative OnIncidentRaisedNative;

	// ====================================================================
	// Public API — Query
	// ====================================================================

	/** EN: Get current behavioral profile / ES: Obtener perfil comportamental actual */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	FPGXGCProfile GetCurrentProfile() const { return CurrentProfile; }

	/** EN: Get all active incidents / ES: Obtener todos los incidentes activos */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	TArray<FPGXGCIncident> GetCurrentIncidents() const { return ActiveIncidents; }

	/** EN: Get health reports for all tracked classes / ES: Obtener reportes de salud para todas las clases rastreadas */
	UFUNCTION(BlueprintCallable, Category = "PGX|MGOS|Query")
	TArray<FPGXGCClassHealthReport> GetTrackedClassReport() const;

	/** EN: Get recent diffs as history summary / ES: Obtener diffs recientes como resumen de historial */
	UFUNCTION(BlueprintCallable, Category = "PGX|MGOS|Query")
	TArray<FPGXGCSnapshotDiff> GetHistorySummary(int32 Count = 10) const;

	/** EN: Get current baseline data / ES: Obtener datos actuales del baseline */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	FPGXGCBaseline GetCurrentBaseline() const { return CurrentBaseline; }

	/** EN: Get the most recent post-GC snapshot (returns false if none recorded) / ES: Obtener el snapshot post-GC mas reciente */
	UFUNCTION(BlueprintCallable, Category = "PGX|MGOS|Query")
	bool GetLatestSnapshot(FPGXGCSnapshot& OutSnapshot) const;

	// ====================================================================
	// Public API — Control
	// ====================================================================

	/** EN: Set the observer operating mode / ES: Establecer el modo de operacion del observador */
	UFUNCTION(BlueprintCallable, Category = "PGX|MGOS")
	void SetMode(EPGXGCObserverMode NewMode);

	/** EN: Request immediate baseline capture / ES: Solicitar captura inmediata del baseline */
	UFUNCTION(BlueprintCallable, Category = "PGX|MGOS")
	void RequestBaselineCapture();

	/** EN: Reset baseline to uninitialized / ES: Resetear baseline a no inicializado */
	UFUNCTION(BlueprintCallable, Category = "PGX|MGOS")
	void ResetBaseline();

	/** EN: Set suppression mode — capture only, no analysis / ES: Establecer modo de supresion — solo captura, sin analisis */
	UFUNCTION(BlueprintCallable, Category = "PGX|MGOS")
	void SetSuppressed(bool bSuppress);

	// ====================================================================
	// Public API — State
	// ====================================================================

	/** EN: Check if subsystem is initialized / ES: Verificar si el subsistema esta inicializado */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	bool IsInitialized() const { return bIsInitialized; }

	/** EN: Get current mode / ES: Obtener modo actual */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	EPGXGCObserverMode GetMode() const { return CurrentMode; }

	/** EN: Get current baseline state / ES: Obtener estado actual del baseline */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	EPGXGCBaselineState GetBaselineState() const { return CurrentBaseline.BaselineState; }

	/** EN: Get current cycle count / ES: Obtener conteo actual de ciclos */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	int64 GetCycleCount() const { return NextCycleID > 0 ? static_cast<int64>(NextCycleID - 1) : 0; }

	/** EN: Check if in suppressed phase / ES: Verificar si esta en fase de supresion */
	UFUNCTION(BlueprintPure, Category = "PGX|MGOS|Query")
	bool IsInSuppressedPhase() const { return bIsSuppressed; }

	/** EN: Replace active observer config at runtime and reapply filters, window sizes, and ticker settings / ES: Reemplazar configuracion activa en runtime */
	void SetObserverConfig(UPGXGCObserverConfig* InConfig);

	/** EN: Effective history window capacity after config and profile budget clamping / ES: Capacidad efectiva del historial */
	int32 GetEffectiveHistoryWindowSize() const { return EffectiveHistoryWindowSize; }

	// ====================================================================
	// Static Access
	// ====================================================================

	/** EN: Get cached singleton instance / ES: Obtener instancia singleton cacheada */
	static UPGXGCObserverSubsystem* GetCachedInstance();

private:
	// ====================================================================
	// GC Hooks
	// ====================================================================

	void OnPreGarbageCollect();
	void OnPostGarbageCollect();

	// ====================================================================
	// Engine Hooks
	// ====================================================================

	void OnPreLoadMap(const FString& MapName);
	void OnPostLoadMapWithWorld(UWorld* LoadedWorld);
	void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);

	// ====================================================================
	// Inter-Cycle Monitoring
	// ====================================================================

	bool OnInterCycleCheck(float DeltaTime);

	// ====================================================================
	// Snapshot Builder
	// ====================================================================

	FPGXGCSnapshot CaptureSnapshot(EPGXGCPhase Phase);
	void CaptureTrackedClassCounts(FPGXGCSnapshot& OutSnapshot);
	float CaptureProcessMemory() const;

	// ====================================================================
	// Diff Builder
	// ====================================================================

	FPGXGCSnapshotDiff BuildDiff(const FPGXGCSnapshot& Pre, const FPGXGCSnapshot& Post, double Duration);

	// ====================================================================
	// Profile Engine
	// ====================================================================

	void EvaluateProfile(const FPGXGCSnapshot& PostSnapshot, const FPGXGCSnapshotDiff& Diff,
		int32 PriorHistoryCount, double PriorMovingAvgDelta, double PriorDeltaStdDev);
	void EvaluateClassHealth();
	EPGXGCProfileState ClassifyState(const FPGXGCSnapshot& Snapshot, const FPGXGCSnapshotDiff& Diff,
		int32 PriorHistoryCount, double PriorMovingAvgDelta, double PriorDeltaStdDev);
	bool DetectBurstClean(const FPGXGCSnapshotDiff& Diff,
		int32 PriorHistoryCount, double PriorMovingAvgDelta, double PriorDeltaStdDev) const;
	bool DetectPKSaturation(const FPGXGCSnapshot& Snapshot) const;
	bool DetectRootExpansion(const FPGXGCSnapshotDiff& Diff) const;
	void CheckNonUObjectLeak(const FPGXGCSnapshot& Snapshot);

	// ====================================================================
	// Baseline Management
	// ====================================================================

	void TryCaptureBaseline(const FPGXGCSnapshot& Snapshot);
	bool ValidateBaseline();
	void InvalidateBaseline();

	// ====================================================================
	// Incident Management
	// ====================================================================

	void RaiseIncident(EPGXGCSeverity Severity, FName Category, const FString& Description);

	// ====================================================================
	// Utility
	// ====================================================================

	struct FEffectiveConfig
	{
		bool bEnableIncidents = true;
		bool bAllowDeepTrackInShipping = false;
		bool bEnableInterCycleMonitoring = true;
		bool bEnableProcessMemoryTracking = true;
		int32 HistoryWindowSize = 64;
		int32 WarmupCycles = 16;
		int32 ConfirmCycles = 8;
		int32 TopKClasses = 10;
		int32 SnapshotFrequency = 1;
		int32 MaxIncidentHistory = 256;
		float ThresholdAccumulation = 0.005f;
		float ThresholdLeak = 0.01f;
		float ThresholdPKRatio = 0.1f;
		float ThresholdZScoreDestruction = 2.5f;
		float EpsilonAbsolute = 5.0f;
		float InterCycleCheckInterval = 5.0f;
		float CriticalGrowthThreshold = 10000.0f;
		float ProcessMemoryDriftThresholdMB = 100.0f;
	};

	FEffectiveConfig GetEffectiveConfig() const;
	EPGXExecutionMode DetermineExecutionMode() const;
	bool IsClassExcluded(FName ClassName) const;
	void DiscoverConfig();
	void RebuildClassFilters();
	void RestartInterCycleTicker();
	void OnStartGameInstance(UGameInstance* GameInstance);
	void BindToProfileSubsystem(UPGXProfileSubsystem* ProfileSS);
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();

	// ====================================================================
	// Internal State
	// ====================================================================

	friend struct FPGXMGOSTestAccess;

	UPROPERTY()
	FPGXGCHistoryStore HistoryStore;

	UPROPERTY()
	FPGXGCBaseline CurrentBaseline;

	UPROPERTY()
	FPGXGCProfile CurrentProfile;

	UPROPERTY()
	TArray<FPGXGCIncident> ActiveIncidents;

	UPROPERTY()
	TArray<FPGXGCClassHealthReport> TrackedClassReports;

	UPROPERTY()
	FPGXGCSnapshot PreSnapshot;

	UPROPERTY()
	FPGXGCSnapshot LastFullSnapshot;

	uint64 NextCycleID = 1;
	double CycleStartTime = 0.0;

	EPGXGCObserverMode CurrentMode = EPGXGCObserverMode::Passive;

	UPROPERTY()
	TObjectPtr<UPGXGCObserverConfig> ActiveConfig;

	bool bIsInitialized = false;
	bool bIsSuppressed = false;
	bool bHasPendingPreSnapshot = false;
	bool bHasLastFullSnapshot = false;

	int32 WarmupCycleCounter = 0;
	int32 NonUObjectDriftConfirmCounter = 0;
	int32 EffectiveHistoryWindowSize = 64;
	int32 BudgetHistoryWindowSize = 0;
	int32 BudgetMaxTrackedClasses = 0;
	int32 BudgetMaxIncidentHistory = 0;

	/** EN: Last UObject count for inter-cycle monitoring / ES: Ultimo conteo de UObjects para monitoreo inter-ciclo */
	uint32 LastInterCycleUObjectCount = 0;

	/** EN: Ticker handle for inter-cycle checks / ES: Handle del ticker para chequeos inter-ciclo */
	FTSTicker::FDelegateHandle InterCycleTickerHandle;

	/** EN: Resolved excluded class names for fast lookup / ES: Nombres de clases excluidas resueltas para busqueda rapida */
	TSet<FName> ResolvedExcludedClasses;

	/** EN: Resolved tracked classes (weak to avoid pinning unloaded dynamic/BP classes) / ES: Clases rastreadas resueltas (weak) */
	TArray<TWeakObjectPtr<UClass>> ResolvedTrackedClasses;

	/** EN: Per-class peak deviation from baseline / ES: Desviacion pico respecto al baseline por clase */
	TMap<FName, float> ClassPeakDeviation;

	/** EN: Per-class tracking of whether instances have remained continuously above baseline / ES: Estado continuo sobre baseline por clase */
	TMap<FName, bool> ClassEverReturnedToBaseline;

	/** EN: Profile subsystem currently bound for constraint updates / ES: Subsistema de perfil actualmente enlazado */
	TWeakObjectPtr<UPGXProfileSubsystem> BoundProfileSubsystem;

#if !UE_BUILD_SHIPPING
	/** EN: Console commands / ES: Comandos de consola */
	TArray<IConsoleCommand*> RegisteredCommands;
#endif

	/** EN: Cycle counter for snapshot frequency / ES: Contador de ciclos para frecuencia de snapshot */
	uint32 CycleModCounter = 0;

	// ====================================================================
	// Static
	// ====================================================================

	static TWeakObjectPtr<UPGXGCObserverSubsystem> CachedInstance;

	// Profile Integration
	void ApplyProfileConstraints(const FPGXResolvedProfile& Profile);
	void HandleProfileChanged(const FPGXResolvedProfile& OldProfile, const FPGXResolvedProfile& NewProfile);
	void HandleProfileResolved(const FPGXResolvedProfile& Profile);
};

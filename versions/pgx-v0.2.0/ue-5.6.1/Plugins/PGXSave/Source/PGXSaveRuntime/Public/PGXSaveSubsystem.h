// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

class UWorld;

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "GameplayTagContainer.h"
#include "Async/Future.h"
#include "Containers/Ticker.h"
#include "HAL/ThreadSafeBool.h"
#include "Interfaces/PGXTaggedRegistry.h"
#include "UObject/StrongObjectPtr.h"
#include "PGXSaveTypes.h"
#include "PGXSaveDelegates.h"
#include "PGXSaveSlotInfo.h"
#include "PGXSaveSubsystem.generated.h"

class UPGXSaveConfig;
class UPGXSaveGame;
class UPGXSaveProvider;
class IPGXSaveable;
class IConsoleObject;

/**
 * EN: Central save/load manager subsystem.
 *     Discovers UPGXSaveConfig DAs at initialization and builds an internal cache
 *     mapping GameplayTags to domain bindings for O(1) lookup. Orchestrates the
 *     full save/load pipeline: callbacks -> serialize -> compress -> checksum -> write.
 *
 *     All public API functions receive GameplayTags as identifiers. The subsystem
 *     resolves internally which dashboard, domain, and SaveGame class to use.
 *
 *     Lifecycle: GameInstance scope (persists across level transitions).
 *
 * ES: Subsistema central de gestion de guardado/carga.
 *     Descubre UPGXSaveConfig DAs en inicializacion y construye un cache interno
 *     mapeando GameplayTags a domain bindings para lookup O(1). Orquesta el pipeline
 *     completo de save/load: callbacks -> serializar -> comprimir -> checksum -> escribir.
 *
 *     Todas las funciones de la API publica reciben GameplayTags como identificadores.
 *     El subsistema resuelve internamente que dashboard, dominio y clase SaveGame usar.
 *
 *     Ciclo de vida: scope de GameInstance (persiste entre transiciones de nivel).
 */
UCLASS(BlueprintType)
class PGXSAVERUNTIME_API UPGXSaveSubsystem : public UPGXGameInstanceSubsystem, public IPGXTaggedRegistry
{
	GENERATED_BODY()

public:
	// ========================================================================
	// EN: USubsystem Interface
	// ES: Interfaz USubsystem
	// ========================================================================

	void Initialize(FSubsystemCollectionBase& Collection) override;
	void Deinitialize() override;

	// ========================================================================
	// EN: Context operations (operate on an entire dashboard)
	// ES: Operaciones de contexto (operan sobre un dashboard completo)
	// ========================================================================

	EPGXSaveResult SaveContext(FGameplayTag ContextTag, const FString& SlotName);
	EPGXSaveResult SaveContextWithProvenance(FGameplayTag ContextTag, const FString& SlotName,
		const FString& CallerProvenance, EPGXSaveOperation OpOverride = EPGXSaveOperation::Save,
		bool bUpdateActiveSlot = true);

	EPGXSaveResult LoadContext(FGameplayTag ContextTag, const FString& SlotName);
	EPGXSaveResult LoadContextWithProvenance(FGameplayTag ContextTag, const FString& SlotName,
		const FString& CallerProvenance, EPGXSaveOperation OpOverride = EPGXSaveOperation::Load);

	EPGXSaveResult DeleteSlot(FGameplayTag ContextTag, const FString& SlotName);
	EPGXSaveResult CopySlot(FGameplayTag ContextTag, const FString& SourceSlotName, const FString& DestSlotName);

	// ========================================================================
	// EN: Async context operations
	// ES: Operaciones asincronas de contexto
	// ========================================================================

	void SaveContextAsync(FGameplayTag ContextTag, const FString& SlotName);
	FGuid SaveContextAsyncWithHandle(FGameplayTag ContextTag, const FString& SlotName,
		const FString& CallerProvenance = TEXT(""), EPGXSaveOperation OpOverride = EPGXSaveOperation::Save,
		bool bUpdateActiveSlot = true, EPGXSaveResult* OutImmediateError = nullptr);

	void LoadContextAsync(FGameplayTag ContextTag, const FString& SlotName);
	FGuid LoadContextAsyncWithHandle(FGameplayTag ContextTag, const FString& SlotName,
		const FString& CallerProvenance = TEXT(""), EPGXSaveOperation OpOverride = EPGXSaveOperation::Load,
		EPGXSaveResult* OutImmediateError = nullptr);

	// ========================================================================
	// EN: Quick Save / Load
	// ES: Guardado / Carga rapida
	// ========================================================================

	EPGXSaveResult QuickSave(FGameplayTag ContextTag);
	EPGXSaveResult QuickLoad(FGameplayTag ContextTag);
	void QuickSaveAsync(FGameplayTag ContextTag);
	void QuickLoadAsync(FGameplayTag ContextTag);

	// ========================================================================
	// EN: Slot queries
	// ES: Consultas de slots
	// ========================================================================

	TArray<FPGXSaveSlotInfo> GetAllSlots(FGameplayTag ContextTag) const;
	FPGXSaveSlotInfo GetSlotInfo(FGameplayTag ContextTag, const FString& SlotName) const;
	bool DoesSlotExist(FGameplayTag ContextTag, const FString& SlotName) const;
	FString GetNextAvailableSlotName(FGameplayTag ContextTag) const;
	FString GetResolvedDomainFilePath(FGameplayTag ContextTag, const FString& SlotName, FGameplayTag DomainTag) const;

	// ========================================================================
	// EN: Direct SaveGame access
	// ES: Acceso directo a SaveGame
	// ========================================================================

	UPGXSaveGame* GetSaveGame(FGameplayTag DomainTag);

	/** EN: Pure read-only accessor that returns nullptr if no instance is loaded (never allocates) / ES: Acceso read-only puro sin instanciar */
	const UPGXSaveGame* GetLoadedSaveGame(FGameplayTag DomainTag) const;

	template<typename T>
	T* GetSaveGameAs(FGameplayTag DomainTag);

	template<typename T>
	const T* GetLoadedSaveGameAs(FGameplayTag DomainTag) const;

	// ========================================================================
	// EN: Data access (convenience wrappers)
	// ES: Acceso a datos (wrappers de conveniencia)
	// ========================================================================

	bool HasData(FGameplayTag DomainTag, FName Key) const;
	void ClearDomain(FGameplayTag DomainTag);

	// ========================================================================
	// EN: IPGXSaveable registration (C++ objects participating in save/load)
	// ES: Registro de IPGXSaveable (objetos C++ que participan en save/load)
	// ========================================================================

	void RegisterSaveable(UObject* Saveable, FGameplayTag DomainTag);
	void UnregisterSaveable(UObject* Saveable);

	// ========================================================================
	// EN: Active state
	// ES: Estado activo
	// ========================================================================

	FString GetActiveSlotName(FGameplayTag ContextTag) const;
	void SetActiveSlot(FGameplayTag ContextTag, const FString& SlotName);
	bool IsSaveInProgress() const { return bSaveInProgress; }
	bool IsLoadInProgress() const { return bLoadInProgress; }
	bool IsOperationInProgress() const { return bSaveInProgress || bLoadInProgress || bAsyncOpInFlight || !PendingAsyncOps.IsEmpty(); }

	// ========================================================================
	// EN: Auto-save control
	// ES: Control de auto-guardado
	// ========================================================================

	void SetAutoSaveEnabled(FGameplayTag ContextTag, bool bEnabled);
	void TriggerAutoSave(FGameplayTag ContextTag);
	bool IsAutoSaveActive(FGameplayTag ContextTag) const;

	// ========================================================================
	// EN: Context queries
	// ES: Consultas de contexto
	// ========================================================================

	TArray<FGameplayTag> GetAllContextTags() const;
	const UPGXSaveConfig* GetContextConfig(FGameplayTag ContextTag) const;
	int32 GetContextCount() const { return DiscoveredConfigs.Num(); }

	// ========================================================================
	// EN: Debug snapshot and operation history
	// ES: Snapshot debug e historial de operaciones
	// ========================================================================

	FPGXSaveDebugSnapshot GetDebugSnapshot() const;
	int32 GetMaxOperationHistory() const { return MaxOperationHistory; }

	/** EN: Read-only snapshot of active Profile save budget/capability limits / ES: Lectura de limites del profile activo */
	bool IsSaveDataAllowedByProfile() const { return bProfileAllowSaveData; }
	int32 GetProfileMaxSaveFileSizeKB() const { return ProfileMaxSaveFileSize_KB; }
	int32 GetProfileMaxTotalStorageMB() const { return ProfileMaxTotalStorage_MB; }

	// ========================================================================
	// EN: Delegates (Blueprint-assignable)
	// ES: Delegates (asignables desde Blueprint)
	// ========================================================================

	/** EN: Fired when a save operation completes / ES: Disparado cuando una operacion de guardado se completa */
	UPROPERTY(BlueprintAssignable, Category = "PGX|Save")
	FOnPGXSaveCompleted OnSaveCompleted;

	/** EN: Fired when a load operation completes / ES: Disparado cuando una operacion de carga se completa */
	UPROPERTY(BlueprintAssignable, Category = "PGX|Save")
	FOnPGXLoadCompleted OnLoadCompleted;

	/** EN: Fired when a slot is deleted / ES: Disparado cuando un slot es eliminado */
	UPROPERTY(BlueprintAssignable, Category = "PGX|Save")
	FOnPGXSlotDeleted OnSlotDeleted;

	/** EN: Fired when auto-save triggers / ES: Disparado cuando se activa el auto-guardado */
	UPROPERTY(BlueprintAssignable, Category = "PGX|Save")
	FOnPGXAutoSaveTriggered OnAutoSaveTriggered;

	/** EN: Fired to report save/load progress / ES: Disparado para reportar progreso de save/load */
	UPROPERTY(BlueprintAssignable, Category = "PGX|Save")
	FOnPGXSaveProgress OnSaveProgress;

	/** EN: Fired when a slot delete completes with explicit boolean & typed result / ES: Disparado al completar borrado con bool y resultado */
	UPROPERTY(BlueprintAssignable, Category = "PGX|Save")
	FOnPGXSlotDeleteCompleted OnSlotDeleteCompleted;

	// EN: Native C++ delegates (no reflection overhead, for Slate/subsystem listeners)
	// ES: Delegates nativos C++ (sin overhead de reflexion, para listeners Slate/subsistema)
	FOnPGXSaveCompletedNative OnSaveCompletedNative;
	FOnPGXLoadCompletedNative OnLoadCompletedNative;
	FOnPGXSlotDeletedNative OnSlotDeletedNative;
	FOnPGXSlotDeleteCompletedNative OnSlotDeleteCompletedNative;
	FOnPGXAutoSaveTriggeredNative OnAutoSaveTriggeredNative;
	FOnPGXAsyncOperationCompletedNative OnAsyncOperationCompletedNative;
	FOnPGXSaveProgressNative OnSaveProgressNative;

	// ========================================================================
	// EN: IPGXTaggedRegistry adoption — DomainBindings facade
	// ES: Adopcion IPGXTaggedRegistry — fachada de DomainBindings
	// ========================================================================

	/** EN: True if DomainBindings contains the tag / ES: True si DomainBindings contiene el tag. */
	bool HasEntryByTag(FGameplayTag Tag) const override;

	/** EN: Number of registered save domains in the bindings cache / ES: Numero de dominios de save registrados en el cache de bindings. */
	int32 GetCount() const override;

	/** EN: Snapshot of registered save-domain tags from the bindings cache / ES: Snapshot de tags de save-domain registrados del cache de bindings. */
	void GetSnapshot(TArray<FGameplayTag>& OutTags) const override;

#if WITH_EDITOR || WITH_DEV_AUTOMATION_TESTS
	// ========================================================================
	// EN: Test injection API (editor / automation builds)
	// ES: API de inyeccion de test (builds editor / automation)
	// ========================================================================

	/** EN: Inject a test config into discovered configs + caches (test harness) / ES: Inyectar un config de test en configs descubiertos + caches (harness de test) */
	void InjectTestConfig(UPGXSaveConfig* Config);

	/** EN: Remove all transient (test-injected) configs and restore clean cache / ES: Remover todos los configs transient y restaurar cache limpio */
	void ClearTestConfigs();
#endif

private:
	// ========================================================================
	// EN: Profile integration
	// ES: Integracion con Profile
	// ========================================================================

	void HandleProfileResolved(const struct FPGXResolvedProfile& Profile);
	void ApplyProfileConstraints(const struct FPGXResolvedProfile& Profile);
	void HandleProfileChanged(const struct FPGXResolvedProfile& OldProfile, const struct FPGXResolvedProfile& NewProfile);

	// ========================================================================
	// EN: Discovery & initialization
	// ES: Descubrimiento e inicializacion
	// ========================================================================

	/** EN: Scan AssetRegistry for all UPGXSaveConfig DAs / ES: Escanear AssetRegistry por todos los DAs UPGXSaveConfig */
	void DiscoverSaveConfigs();

	/** EN: Build the domain binding cache from discovered configs / ES: Construir el cache de domain bindings desde configs descubiertas */
	void BuildDomainCache();

	/** EN: Create the platform save provider instance / ES: Crear la instancia del provider de guardado de plataforma */
	void CreateProvider();

	// ========================================================================
	// EN: Console commands
	// ES: Comandos de consola
	// ========================================================================

	/** EN: Register all pgx.save.* console commands / ES: Registrar todos los comandos de consola pgx.save.* */
	/** EN: Unregister console commands / ES: Des-registrar comandos de consola */
	// ========================================================================
	// EN: Auto-save timer management
	// ES: Gestion de timers de auto-guardado
	// ========================================================================

	/** EN: Start auto-save ticker for a context (FTSTicker, world-independent) / ES: Iniciar ticker de auto-guardado para un contexto (FTSTicker, independiente de World) */
	void StartAutoSaveTimer(FGameplayTag ContextTag);

	/** EN: Stop auto-save ticker for a context / ES: Detener ticker de auto-guardado para un contexto */
	void StopAutoSaveTimer(FGameplayTag ContextTag);

	/** EN: Start auto-save timers for all contexts that have it enabled / ES: Iniciar timers de auto-guardado para todos los contextos que lo tengan habilitado */
	void StartAllAutoSaveTimers();

	/** EN: Stop all auto-save timers / ES: Detener todos los timers de auto-guardado */
	void StopAllAutoSaveTimers();

	// ========================================================================
	// EN: Internal helpers
	// ES: Helpers internos
	// ========================================================================

	/** EN: Find config DA by context tag / ES: Encontrar DA de config por context tag */
	UPGXSaveConfig* FindConfigByContextTag(FGameplayTag ContextTag) const;

	/** EN: Find domain binding by domain tag (mutable) / ES: Encontrar domain binding por domain tag (mutable) */
	FPGXDomainBinding* FindBindingByDomainTag(FGameplayTag DomainTag);

	/** EN: Find domain binding by domain tag (const) / ES: Encontrar domain binding por domain tag (const) */
	const FPGXDomainBinding* FindBindingByDomainTag(FGameplayTag DomainTag) const;

	/** EN: Ensure a SaveGame instance exists for a binding, create if needed / ES: Asegurar que exista instancia SaveGame para un binding, crear si es necesario */
	UPGXSaveGame* EnsureSaveGameInstance(FPGXDomainBinding& Binding);

	/** EN: Notify all registered IPGXSaveables for a domain before save / ES: Notificar a todos los IPGXSaveable registrados para un dominio antes de guardar */
	void NotifySaveablesPreSave(FGameplayTag DomainTag, UPGXSaveGame* SaveGame);

	/** EN: Notify all registered IPGXSaveables for a domain after load / ES: Notificar a todos los IPGXSaveable registrados para un dominio despues de cargar */
	void NotifySaveablesPostLoad(FGameplayTag DomainTag, UPGXSaveGame* SaveGame);

	/** EN: Build SlotInfo metadata for a slot being saved / ES: Construir metadata SlotInfo para un slot que se esta guardando */
	FPGXSaveSlotInfo BuildSlotInfoForSave(const UPGXSaveConfig* Config, const FString& SlotName, int32 DomainCount, int64 TotalBytes) const;

	bool ResolveEffectiveAutoSaveEnabled(const UPGXSaveConfig* Config) const;
	FString ResolveEffectiveSlotName(const UPGXSaveConfig* Config, const FString& SlotName) const;
	EPGXSaveResult ValidateSavePreconditions(const UPGXSaveConfig* Config, const FString& EffectiveSlot, const TArray<int64>& PreparedPayloadBytes, int64& OutTotalBytes) const;
	int64 ComputeContextStorageBytesExcludingSlot(const UPGXSaveConfig* Config, const FString& ExcludedSlot) const;
	void RecordOperation(const FGuid& OpHandle, FGameplayTag ContextTag, const FString& SlotName,
		EPGXSaveOperation Operation, EPGXSaveResult Result, double StartTime,
		const FString& CallerProvenance, int64 TotalBytes, const TArray<FGameplayTag>& DomainsTouched);
	void EmitProgress(float Progress);
	int32 GetTotalSaveableCount() const;
	void PurgeExpiredSaveables();

	struct FPGXPendingAsyncOp
	{
		FGuid OperationHandle;
		EPGXSaveOperation Operation = EPGXSaveOperation::Save;
		FGameplayTag ContextTag;
		FString SlotName;
		bool bUpdateActiveSlot = true;
		FString CallerProvenance;
	};

	void PumpNextAsyncOp();
	void StartQueuedSaveOp(const FPGXPendingAsyncOp& Op);
	void StartQueuedLoadOp(const FPGXPendingAsyncOp& Op);
	static void DrainBackgroundWorker(TFuture<void>& InOutFuture);
	static int32 AcquireInstanceSlotIndex(UPGXSaveSubsystem* Instance);
	static void ReleaseInstanceSlotIndex(UPGXSaveSubsystem* Instance, int32 SlotIndex);

	// ========================================================================
	// EN: State
	// ES: Estado
	// ========================================================================

	/** EN: All discovered SaveConfig DAs (strong GC references) / ES: Todos los DAs SaveConfig descubiertos (referencias fuertes de GC) */
	UPROPERTY()
	TArray<TObjectPtr<UPGXSaveConfig>> DiscoveredConfigs;

	/** EN: Active platform save provider / ES: Provider de plataforma activo */
	UPROPERTY()
	TObjectPtr<UPGXSaveProvider> ActiveProvider;

	/** EN: Domain bindings cache (domain tag -> binding with active SaveGame instance) / ES: Cache de domain bindings (domain tag -> binding con instancia activa de SaveGame) */
	UPROPERTY()
	TMap<FGameplayTag, FPGXDomainBinding> DomainBindings;

	/** EN: Context tag -> Config DA lookup (no ownership, refs held by DiscoveredConfigs) / ES: Context tag -> lookup de Config DA (sin ownership, refs mantenidas por DiscoveredConfigs) */
	TMap<FGameplayTag, UPGXSaveConfig*> ContextConfigMap;

	/** EN: Active slot name per context / ES: Nombre del slot activo por contexto */
	TMap<FGameplayTag, FString> ActiveSlots;

	/** EN: Registered IPGXSaveable objects per domain tag in deterministic insertion order / ES: IPGXSaveable ordenados por dominio */
	TMap<FGameplayTag, TArray<TWeakObjectPtr<UObject>>> RegisteredSaveables;

	/** EN: Runtime per-context autosave enable override without mutating Config DA / ES: Override runtime de autosave sin mutar DA */
	TMap<FGameplayTag, bool> RuntimeAutoSaveOverrides;

	/** EN: Auto-save rotation index per context / ES: Indice de rotacion de auto-guardado por contexto */
	TMap<FGameplayTag, int32> AutoSaveRotationIndex;

	/** EN: True while a save operation is executing / ES: True mientras una operacion de guardado esta ejecutando */
	bool bSaveInProgress = false;

	/** EN: True while a load operation is executing / ES: True mientras una operacion de carga esta ejecutando */
	bool bLoadInProgress = false;

	/** EN: True while any async background op owns disk I/O / ES: True mientras una op async ejecuta I/O en fondo */
	bool bAsyncOpInFlight = false;

	/** EN: Re-entrancy guard inside OnPreSave / OnPostLoad callbacks / ES: Guardia contra re-entrancia en callbacks */
	bool bInSaveableCallback = false;

	/** EN: True during Deinitialize() to drain workers and ignore new async dispatches / ES: True durante Deinitialize */
	bool bShuttingDown = false;

	/** EN: Auto-save ticker handles per context (FTSTicker, world-independent) / ES: Handles de ticker de auto-guardado por contexto (FTSTicker, independiente de World) */
	TMap<FGameplayTag, FTSTicker::FDelegateHandle> AutoSaveTickerHandles;

	/** EN: Serialized FIFO queue of pending async Save/Load requests / ES: Cola FIFO serializada de Save/Load async */
	TArray<FPGXPendingAsyncOp> PendingAsyncOps;
	static constexpr int32 MaxPendingAsyncOps = 64;

	/** EN: Lifetime anchor keeping ActiveProvider alive across background worker execution / ES: Ancla strong para provider en worker */
	TStrongObjectPtr<UPGXSaveProvider> InFlightProviderGuard;
	TSharedPtr<FThreadSafeBool> WorkerCancelFlag;
	TFuture<void> ActiveWorkerFuture;

	/** EN: Multi-PIE isolation subdir (empty for primary/single instance) / ES: Subdirectorio de aislamiento Multi-PIE */
	FString InstanceIsolationSubdir;
	int32 AssignedInstanceSlotIndex = INDEX_NONE;

	/** EN: Enforced Profile capabilities & platform budgets / ES: Capacidades y presupuestos Profile aplicados */
	bool bProfileAllowSaveData = true;
	bool bProfileAllowINIPersistence = true;
	bool bProfileAllowConsoleCommands = true;
	bool bProfileAllowDangerousCommands = true;
	bool bProfileRequireCompression = false;
	bool bProfileRequireEncryption = false;
	int32 ProfileMaxSaveFileSize_KB = 0;
	int32 ProfileMaxTotalStorage_MB = 0;
	int32 ProfileMaxConcurrentIO = 0;

	/** EN: Cached singleton instance for fast access / ES: Instancia singleton cacheada para acceso rapido */
	static TWeakObjectPtr<UPGXSaveSubsystem> CachedInstance;

	// ========================================================================
	// EN: Operation history ring buffer populated by completed operations
	// ========================================================================

	/** EN: Resolved cap from UPGXSaveSettings (set at Initialize) / ES: Cap resuelto desde UPGXSaveSettings (set al Initialize) */
	int32 MaxOperationHistory = 0;

	/** EN: Ring buffer of recent operation records (chronological, oldest first) / ES: Ring buffer de records de operacion recientes (cronologico, mas antiguo primero) */
	TArray<FPGXSaveOperationRecord> OperationHistory;

private:
	friend class FPGXSaveRuntimeModule;
	void ExecuteConsoleCommand(const FString& CommandName, const TArray<FString>& Args, UWorld* World);
};

// ============================================================================
// EN: Template implementations
// ES: Implementaciones de templates
// ============================================================================

template<typename T>
T* UPGXSaveSubsystem::GetSaveGameAs(FGameplayTag DomainTag)
{
	return Cast<T>(GetSaveGame(DomainTag));
}

template<typename T>
const T* UPGXSaveSubsystem::GetLoadedSaveGameAs(FGameplayTag DomainTag) const
{
	return Cast<T>(GetLoadedSaveGame(DomainTag));
}

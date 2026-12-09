// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXPSOSubsystem.h"
#include "PGXPSOWarmUpConfig.h"
#include "PGXPSOSettings.h"
#include "Tags/PGXPSOTags.h"
#include "Logging/PGXLogCategories.h"
#include "Logging/PGXLogMacros.h"
#include "Base/PGXBaseMessaging.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessage.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/Tags/PGXBridgeTags.h"
#include "Utils/FPGXSubsystemResolver.h"

// EN: UE Engine headers for PSO pipeline & IWYU
// ES: Headers del motor UE para pipeline PSO e IWYU
#include "Algo/Sort.h"
#include "Materials/MaterialInterface.h"
#include "VertexFactory.h"
#include "PSOPrecache.h"
#include "ShaderPipelineCache.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/AssetManager.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

#include "Trace/PGXTraceHelper.h"
#include "Trace/PGXTraceTags.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXPlatformConfig.h"

// EN: JSON support for recording export
// ES: JSON para exportacion de grabacion
#include "Dom/JsonObject.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"

int32 UPGXPSOSubsystem::GlobalPausedShaderBatchingCount = 0;

namespace PGXPSOLoadingBridge
{
	static FGameplayTag GetStateTag()
	{
		return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Loading.PSO.State")), false);
	}

	static FGameplayTag GetProgressTag()
	{
		return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Loading.PSO.Progress")), false);
	}

	static FGameplayTag GetCompleteTag()
	{
		return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Loading.PSO.Complete")), false);
	}

	static bool IsWarmUpActive(EPGXPSOWarmUpState State)
	{
		return State == EPGXPSOWarmUpState::Loading || State == EPGXPSOWarmUpState::Compiling;
	}
}

// ============================================================================
// EN: Lifecycle
// ES: Ciclo de vida
// ============================================================================

bool UPGXPSOSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	if (IsRunningDedicatedServer())
	{
		return false;
	}

	return true;
}

void UPGXPSOSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// EN: Declare subsystem dependencies so Message and Profile initialize first
	// ES: Declarar dependencias de subsistemas para inicializar Message y Profile antes
	Collection.InitializeDependency<UPGXMessageSubsystem>();
	Collection.InitializeDependency<UPGXProfileSubsystem>();

	// EN: Add Global context by default
	// ES: Agregar contexto Global por defecto
	ActiveContexts.Add(TAG_PGX_PSO_Context_Global);

	// EN: Register trace config from project settings
	// ES: Registrar config de traza desde project settings
	const UPGXPSOSettings* Settings = GetDefault<UPGXPSOSettings>();
	{
		FPGXTraceConfig PSOTraceConfig;
		if (Settings)
		{
			PSOTraceConfig = Settings->TraceConfig;
		}
		FPGXTraceHelper::RegisterSystemTraceConfig(TAG_PGX_System_PSO, PSOTraceConfig);
	}

	// EN: Apply project profile constraints and compute Effective budgets BEFORE activation
	// ES: Aplicar restricciones del profile y calcular presupuestos efectivos ANTES de activar
	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (ProfileSS->IsProfileResolved())
		{
			ApplyProfileConstraints(ProfileSS->GetResolvedProfile());
		}
		ProfileSS->OnProfileChangedNative.AddUObject(this, &ThisClass::HandleProfileChanged);
	}
	RecomputeEffectiveBudgets();

	// EN: Bind Loading and LevelFlow bridge listeners through PGX messages
	// ES: Enlazar listeners puente Loading y LevelFlow via mensajes PGX
	BindLoadingBridgeMessages();
	BindLevelFlowBridgeMessages();

	// EN: Discover configs deterministically
	// ES: Descubrir configs de forma deterministica
	DiscoverConfigs();

	// EN: Bind to GameFlow if any config uses OnGameFlowTag
	// ES: Enlazar a GameFlow si algun config usa OnGameFlowTag
	bool bNeedGameFlowBinding = false;
	for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
	{
		if (Config && Config->ActivationMode == EPGXPSOActivationMode::OnGameFlowTag)
		{
			bNeedGameFlowBinding = true;
			break;
		}
	}

	if (bNeedGameFlowBinding)
	{
		BindToGameFlowBridgeMessages();
	}

	// EN: Process each config's activation mode (after budgets and bridge bindings are ready)
	// ES: Procesar el modo de activacion de cada config (despues de presupuestos y puentes)
	for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
	{
		if (Config)
		{
			ProcessActivationMode(Config);
		}
	}

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Initialized. Discovered %d configs. Active contexts: %d. Effective budgets: MaxEntries=%d TimeBudgetMs=%.1f MaxShaders=%d"),
		DiscoveredConfigs.Num(), ActiveContexts.Num(),
		EffectiveMaxEntries, EffectiveTimeBudgetMs, EffectiveMaxShaders);
}

void UPGXPSOSubsystem::Deinitialize()
{
	// EN: Cleanup Profile delegate subscription / ES: Limpiar suscripcion a delegate de Profile
	if (UPGXProfileSubsystem* Profile = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		Profile->OnProfileChangedNative.RemoveAll(this);
	}

	// EN: Stop any active warm-up silently (no bridge broadcasts during teardown)
	// ES: Detener cualquier warm-up activo silenciosamente (sin broadcasts durante teardown)
	CancelWarmUpInternal(/*bBroadcastState=*/false);

	// EN: Unbind all bridge message listeners
	// ES: Desenlazar todos los listeners de mensajes bridge
	UnbindGameFlowBridgeMessages();
	UnbindLevelFlowBridgeMessages();
	UnbindLoadingBridgeMessages();

	// EN: Auto-save cache on shutdown if configured
	// ES: Auto-guardar cache al cerrar si esta configurado
	const UPGXPSOSettings* Settings = GetDefault<UPGXPSOSettings>();
	if (Settings && Settings->bAutoSaveCacheOnShutdown && bCacheDirty)
	{
		SaveCacheToDisk();
	}

	FPGXTraceHelper::UnregisterSystemTraceConfig(TAG_PGX_System_PSO);

	// EN: Clear discovery/context state
	// ES: Limpiar estado de descubrimiento/contextos
	DiscoveredConfigs.Empty();
	ActiveContexts.Empty();

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Deinitialized"));

	Super::Deinitialize();
}

void UPGXPSOSubsystem::BindLoadingBridgeMessages()
{
	UnbindLoadingBridgeMessages();

	TWeakObjectPtr<ThisClass> WeakThis(this);
	FPGXMessageListenerHandle Handle = PGXBaseMessaging::Listen<FPGXMessage>(
		this,
		TAG_PGX_PSO_Loading_QueryState.GetTag(),
		[WeakThis](FGameplayTag Channel, const FPGXMessage& Payload)
		{
			if (ThisClass* StrongThis = WeakThis.Get())
			{
				StrongThis->OnLoadingPSOQuery(Channel, Payload);
			}
		});

	if (Handle.IsValid())
	{
		LoadingBridgeMessageHandles.Add(MoveTemp(Handle));
	}
	else
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Loading bridge listener registration failed — QueryState will not respond"));
	}
}

void UPGXPSOSubsystem::UnbindLoadingBridgeMessages()
{
	PGXBaseMessaging::UnregisterAll(LoadingBridgeMessageHandles);
}

void UPGXPSOSubsystem::OnLoadingPSOQuery(FGameplayTag /*Channel*/, const FPGXMessage& /*Payload*/)
{
	BroadcastLoadingBridgeState();
}

void UPGXPSOSubsystem::BroadcastLoadingBridgeState()
{
	const FGameplayTag StateTag = PGXPSOLoadingBridge::GetStateTag();
	if (!StateTag.IsValid())
	{
		return;
	}

	FPGXBridgeLoadingState State;
	State.bIsLoading = PGXPSOLoadingBridge::IsWarmUpActive(CurrentState);
	State.Progress = CurrentState == EPGXPSOWarmUpState::Complete
		? 1.0f
		: FMath::Clamp(CachedProgress.PercentComplete, 0.0f, 1.0f);
	State.Timestamp = FPlatformTime::Seconds();

	PGXBaseMessaging::Broadcast<FPGXBridgeLoadingState>(this, StateTag, State);
}

void UPGXPSOSubsystem::BroadcastLoadingBridgeProgress()
{
	const FGameplayTag ProgressTag = PGXPSOLoadingBridge::GetProgressTag();
	if (!ProgressTag.IsValid())
	{
		return;
	}

	FPGXBridgeLoadingState Progress;
	Progress.bIsLoading = true;
	Progress.Progress = FMath::Clamp(CachedProgress.PercentComplete, 0.0f, 1.0f);
	Progress.Timestamp = FPlatformTime::Seconds();

	PGXBaseMessaging::Broadcast<FPGXBridgeLoadingState>(this, ProgressTag, Progress);
}

void UPGXPSOSubsystem::BroadcastLoadingBridgeComplete()
{
	const FGameplayTag CompleteTag = PGXPSOLoadingBridge::GetCompleteTag();
	if (!CompleteTag.IsValid())
	{
		return;
	}

	FPGXBridgeLoadingState Complete;
	Complete.bIsLoading = false;
	Complete.Progress = 1.0f;
	Complete.Timestamp = FPlatformTime::Seconds();

	PGXBaseMessaging::Broadcast<FPGXBridgeLoadingState>(this, CompleteTag, Complete);
}

// ============================================================================
// EN: Public API — Warm-Up Control
// ES: API Publica — Control de Warm-Up
// ============================================================================

bool UPGXPSOSubsystem::RequestWarmUp(FGameplayTag ContextTag)
{
	if (!ContextTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::RequestWarmUp — Invalid ContextTag"));
		return false;
	}

	// EN: Merge entries filtered by context tag
	// ES: Fusionar entradas filtradas por context tag
	TArray<FPGXPSOEntry> FilteredEntries;
	MergeEntries(ContextTag, FilteredEntries);

	if (FilteredEntries.IsEmpty())
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::RequestWarmUp — No entries found for context '%s'"),
			*ContextTag.ToString());
		return false;
	}

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem::RequestWarmUp — Context: %s, %d entries"),
		*ContextTag.ToString(), FilteredEntries.Num());

	// EN: Find a config that has this context to use its settings (deterministic fallback to first discovered config)
	// ES: Buscar un config que tenga este contexto para usar sus settings
	const UPGXPSOWarmUpConfig* SourceConfig = nullptr;
	for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
	{
		if (!IsValid(Config)) continue;
		for (const FPGXPSOEntry& Entry : Config->Entries)
		{
			if (Entry.ContextTag == ContextTag)
			{
				SourceConfig = Config;
				break;
			}
		}
		if (SourceConfig) break;
	}
	if (!SourceConfig && !DiscoveredConfigs.IsEmpty())
	{
		SourceConfig = DiscoveredConfigs[0];
	}

	return StartOrMergePipeline(FilteredEntries, SourceConfig);
}

bool UPGXPSOSubsystem::RequestWarmUpAll()
{
	// EN: Merge all entries (no context filter)
	// ES: Fusionar todas las entradas (sin filtro de contexto)
	TArray<FPGXPSOEntry> AllEntries;
	MergeEntries(FGameplayTag(), AllEntries);

	if (AllEntries.IsEmpty())
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::RequestWarmUpAll — No entries found"));
		return false;
	}

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem::RequestWarmUpAll — %d entries"), AllEntries.Num());

	// EN: Use first discovered config (sorted deterministically) for settings
	// ES: Usar primer config descubierto (ordenado deterministicamente) para settings
	const UPGXPSOWarmUpConfig* SourceConfig = DiscoveredConfigs.IsEmpty() ? nullptr : DiscoveredConfigs[0].Get();
	return StartOrMergePipeline(AllEntries, SourceConfig);
}

void UPGXPSOSubsystem::PauseWarmUp()
{
	if (CurrentState != EPGXPSOWarmUpState::Loading && CurrentState != EPGXPSOWarmUpState::Compiling)
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::PauseWarmUp — Cannot pause in state %d"),
			static_cast<int32>(CurrentState));
		return;
	}

	// EN: Pause timers
	// ES: Pausar timers
	if (BatchTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(BatchTickerHandle);
		BatchTickerHandle.Reset();
	}
	if (ProgressTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ProgressTickerHandle);
		ProgressTickerHandle.Reset();
	}

	// EN: Pause UE shader pipeline batching only once per instance (Multi-PIE safe)
	// ES: Pausar batching del pipeline de shaders una vez por instancia (seguro Multi-PIE)
	if (!bHasPausedShaderBatching)
	{
		bHasPausedShaderBatching = true;
		GlobalPausedShaderBatchingCount++;
		if (GlobalPausedShaderBatchingCount == 1)
		{
			FShaderPipelineCache::PauseBatching();
		}
	}

	SetState(EPGXPSOWarmUpState::Paused);
	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Warm-up paused"));
}

void UPGXPSOSubsystem::ReleaseLocalShaderBatchingPause()
{
	if (!bHasPausedShaderBatching)
	{
		return;
	}

	bHasPausedShaderBatching = false;
	if (GlobalPausedShaderBatchingCount > 0)
	{
		GlobalPausedShaderBatchingCount--;
	}
	if (GlobalPausedShaderBatchingCount == 0 && FShaderPipelineCache::IsBatchingPaused())
	{
		FShaderPipelineCache::ResumeBatching();
	}
}

void UPGXPSOSubsystem::ResumeWarmUp()
{
	if (CurrentState != EPGXPSOWarmUpState::Paused)
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::ResumeWarmUp — Not paused (state: %d)"),
			static_cast<int32>(CurrentState));
		return;
	}

	// EN: Release only this instance's pause ref on UE shader pipeline batching
	// ES: Liberar solo el ref de pausa de esta instancia sobre el pipeline de shaders
	ReleaseLocalShaderBatchingPause();

	// EN: Handle pending entries for both batched (BatchSize > 0) and unbatched (BatchSize == 0) modes
	// ES: Manejar entradas pendientes tanto en modo batched (BatchSize > 0) como inmediato (BatchSize == 0)
	if (!PendingBatchEntries.IsEmpty())
	{
		SetState(EPGXPSOWarmUpState::Loading);

		if (CurrentBatchSize > 0)
		{
			if (!BatchTickerHandle.IsValid())
			{
				BatchTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
					FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnBatchTimerTick),
					CurrentBatchDelay);
			}
			if (!ProgressTickerHandle.IsValid())
			{
				ProgressTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
					FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnProgressCheckTick),
					0.1f);
			}
		}
		else
		{
			TArray<FPGXPSOEntry> EntriesToFlush = MoveTemp(PendingBatchEntries);
			PendingBatchEntries.Reset();
			SubmitEntries(EntriesToFlush);
		}
	}
	else
	{
		SetState(EPGXPSOWarmUpState::Compiling);
		if (!ProgressTickerHandle.IsValid())
		{
			ProgressTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnProgressCheckTick),
				0.1f);
		}
	}

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Warm-up resumed"));
}

void UPGXPSOSubsystem::CancelWarmUp()
{
	if (CurrentState == EPGXPSOWarmUpState::Idle)
	{
		return;
	}

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Cancelling warm-up (state: %d, submitted: %d)"),
		static_cast<int32>(CurrentState), TotalSubmitted);

	CancelWarmUpInternal(/*bBroadcastState=*/true);
}

void UPGXPSOSubsystem::CancelWarmUpInternal(bool bBroadcastState)
{
	PipelineGeneration++;

	if (BatchTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(BatchTickerHandle);
		BatchTickerHandle.Reset();
	}
	if (ProgressTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ProgressTickerHandle);
		ProgressTickerHandle.Reset();
	}
	StartOrStopPeriodicSaveTicker(false);

	ReleaseLocalShaderBatchingPause();

	PendingBatchEntries.Empty();
	TrackedEntries.Empty();
	ActiveGraphEvents.Empty();
	TransientLoadedMaterials.Empty();
	LoadedMaterials.Empty();
	SubmittedKeys.Empty();
	TotalSubmitted = 0;
	CurrentLoadedMaterialCount = 0;
	PeakLoadedMaterialCount = 0;
	WarmUpStartTime = 0.0;
	ActiveWarmUpConfig = nullptr;

	// EN: Reset CachedProgress BEFORE SetState(Idle) so bridge broadcasts do not emit stale progress
	// ES: Resetear CachedProgress ANTES de SetState(Idle) para no emitir progreso obsoleto
	CachedProgress = FPGXPSOWarmUpProgress();

	if (bBroadcastState)
	{
		SetState(EPGXPSOWarmUpState::Idle);
	}
	else
	{
		CurrentState = EPGXPSOWarmUpState::Idle;
		CachedProgress.State = EPGXPSOWarmUpState::Idle;
	}
}

void UPGXPSOSubsystem::FailWarmUp(const FString& Reason)
{
	PipelineGeneration++;

	if (BatchTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(BatchTickerHandle);
		BatchTickerHandle.Reset();
	}
	if (ProgressTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ProgressTickerHandle);
		ProgressTickerHandle.Reset();
	}
	StartOrStopPeriodicSaveTicker(false);

	ReleaseLocalShaderBatchingPause();

	PendingBatchEntries.Empty();
	TrackedEntries.Empty();
	ActiveGraphEvents.Empty();
	TransientLoadedMaterials.Empty();
	CurrentLoadedMaterialCount = LoadedMaterials.Num();
	ActiveWarmUpConfig = nullptr;

	CachedProgress.PercentComplete = 0.0f;
	CachedProgress.ElapsedTimeSeconds = WarmUpStartTime > 0.0
		? static_cast<float>(FPlatformTime::Seconds() - WarmUpStartTime)
		: 0.0f;

	PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Warm-up FAILED — %s"), *Reason);

	SetState(EPGXPSOWarmUpState::Failed);
	OnWarmUpFailed.Broadcast(Reason);
}

void UPGXPSOSubsystem::AddPSOContext(FGameplayTag ContextTag)
{
	if (ContextTag.IsValid())
	{
		ActiveContexts.Add(ContextTag);
		PGX_LOG_VERBOSE(LogPGXPSO, TEXT("UPGXPSOSubsystem: Added context %s"), *ContextTag.ToString());
	}
}

void UPGXPSOSubsystem::RemovePSOContext(FGameplayTag ContextTag)
{
	// EN: Guard: cannot remove Global context
	// ES: Guard: no se puede remover el contexto Global
	if (ContextTag == TAG_PGX_PSO_Context_Global)
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Cannot remove Global context"));
		return;
	}

	if (ContextTag.IsValid())
	{
		ActiveContexts.Remove(ContextTag);
		PGX_LOG_VERBOSE(LogPGXPSO, TEXT("UPGXPSOSubsystem: Removed context %s"), *ContextTag.ToString());
	}
}

TArray<FGameplayTag> UPGXPSOSubsystem::GetActiveContexts() const
{
	return ActiveContexts.Array();
}

void UPGXPSOSubsystem::SaveCacheToDisk()
{
	if (!FApp::CanEverRender())
	{
		PGX_LOG_VERBOSE(LogPGXPSO, TEXT("UPGXPSOSubsystem::SaveCacheToDisk — skipped in non-rendering context"));
		return;
	}

	const bool bSaved = FShaderPipelineCache::SavePipelineFileCache(FPipelineFileCacheManager::SaveMode::Incremental);
	if (bSaved)
	{
		bCacheDirty = false;
		PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: PSO cache saved to disk (incremental)"));
	}
	else
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: SavePipelineFileCache returned false — cache remains marked dirty"));
	}
}

void UPGXPSOSubsystem::StartOrStopPeriodicSaveTicker(bool bStart, float IntervalSeconds)
{
	if (PeriodicSaveTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PeriodicSaveTickerHandle);
		PeriodicSaveTickerHandle.Reset();
	}

	if (bStart)
	{
		const float SafeInterval = (FMath::IsFinite(IntervalSeconds) && IntervalSeconds >= 5.0f) ? IntervalSeconds : 30.0f;
		PeriodicSaveTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnPeriodicSaveTick),
			SafeInterval);
	}
}

bool UPGXPSOSubsystem::OnPeriodicSaveTick(float /*DeltaTime*/)
{
	if (CurrentState == EPGXPSOWarmUpState::Idle
		|| CurrentState == EPGXPSOWarmUpState::Complete
		|| CurrentState == EPGXPSOWarmUpState::Failed)
	{
		PeriodicSaveTickerHandle.Reset();
		return false;
	}

	if (bCacheDirty)
	{
		SaveCacheToDisk();
	}
	return true;
}

void UPGXPSOSubsystem::PruneCompletedTransientMaterials()
{
	if (TransientLoadedMaterials.Num() < MaxSimultaneousLoads)
	{
		return;
	}

	TSet<FSoftObjectPath> StillPendingPaths;
	for (FPGXPendingPSOEntryTrack& Track : TrackedEntries)
	{
		if (Track.bCompleted)
		{
			continue;
		}
		bool bDone = true;
		for (const FGraphEventRef& Event : Track.Events)
		{
			if (Event.IsValid() && !Event->IsComplete())
			{
				bDone = false;
				break;
			}
		}
		if (!bDone && Track.Entry.EntryType == EPGXPSOEntryType::Material && !Track.Entry.Material.IsNull())
		{
			StillPendingPaths.Add(Track.Entry.Material.ToSoftObjectPath());
		}
	}

	TransientLoadedMaterials.RemoveAll([&StillPendingPaths](const TObjectPtr<UMaterialInterface>& Mat)
	{
		if (!IsValid(Mat))
		{
			return true;
		}
		return !StillPendingPaths.Contains(FSoftObjectPath(Mat.Get()));
	});
	CurrentLoadedMaterialCount = LoadedMaterials.Num() + TransientLoadedMaterials.Num();
}

// ============================================================================
// EN: Discovery
// ES: Descubrimiento
// ============================================================================

void UPGXPSOSubsystem::DiscoverConfigs()
{
	const UPGXPSOSettings* Settings = GetDefault<UPGXPSOSettings>();

	auto SortDiscoveredConfigs = [this]()
	{
		Algo::Sort(DiscoveredConfigs, [](const TObjectPtr<UPGXPSOWarmUpConfig>& A, const TObjectPtr<UPGXPSOWarmUpConfig>& B)
		{
			const FString PathA = IsValid(A.Get()) ? A->GetPathName() : FString();
			const FString PathB = IsValid(B.Get()) ? B->GetPathName() : FString();
			return PathA < PathB;
		});
	};

	if (Settings && !Settings->PSOConfigTable.IsNull())
	{
		UDataTable* Table = Settings->PSOConfigTable.LoadSynchronous();
		if (IsValid(Table))
		{
			const UScriptStruct* RowStruct = Table->GetRowStruct();
			if (!RowStruct || !RowStruct->IsChildOf(FPGXPSOConfigRow::StaticStruct()))
			{
				PGX_LOG_WARNING(LogPGXPSO,
					TEXT("[PSO] DataTable '%s' has incompatible RowStruct '%s' (expected FPGXPSOConfigRow) — falling back to discovery."),
					*Table->GetName(),
					RowStruct ? *RowStruct->GetName() : TEXT("None"));
			}
			else
			{
				TArray<FPGXPSOConfigRow*> Rows;
				Table->GetAllRows<FPGXPSOConfigRow>(TEXT("PSODiscovery"), Rows);

				for (const FPGXPSOConfigRow* Row : Rows)
				{
					if (!Row || Row->ConfigRef.IsNull()) { continue; }
					UPGXPSOWarmUpConfig* Config = Row->ConfigRef.LoadSynchronous();
					if (!IsValid(Config) || DiscoveredConfigs.Contains(Config)) { continue; }

					DiscoveredConfigs.Add(Config);
					PGX_LOG_INFO(LogPGXPSO, TEXT("[PSO Discovery] Config from DataTable: '%s' (tag: %s) — %d entries, activation: %d"),
						*Config->GetName(),
						*Row->ConfigTag.ToString(),
						Config->Entries.Num(),
						static_cast<int32>(Config->ActivationMode));
				}

				SortDiscoveredConfigs();
				PGX_LOG_INFO(LogPGXPSO, TEXT("[PSO] %d configs resolved from DataTable."), DiscoveredConfigs.Num());
				return;
			}
		}
		else
		{
			PGX_LOG_WARNING(LogPGXPSO, TEXT("[PSO] DataTable assigned in Settings but failed to load: %s"),
				*Settings->PSOConfigTable.ToString());
		}
	}

	if (Settings && Settings->DiscoveryMode == EPGXPSODiscoveryMode::PrimaryAssetType)
	{
		for (const FSoftObjectPath& ExplicitPath : Settings->ExplicitConfigPaths)
		{
			if (!ExplicitPath.IsValid())
			{
				continue;
			}
			if (UPGXPSOWarmUpConfig* Config = Cast<UPGXPSOWarmUpConfig>(ExplicitPath.TryLoad()))
			{
				DiscoveredConfigs.AddUnique(Config);
			}
			else
			{
				PGX_LOG_WARNING(LogPGXPSO, TEXT("[PSO Discovery] Failed to load ExplicitConfigPath: %s"), *ExplicitPath.ToString());
			}
		}

		if (UAssetManager* AssetManager = UAssetManager::GetIfInitialized())
		{
			TArray<FAssetData> PrimaryAssets;
			AssetManager->GetPrimaryAssetDataList(FPrimaryAssetType(UPGXPSOWarmUpConfig::StaticClass()->GetFName()), PrimaryAssets);
			for (const FAssetData& AssetData : PrimaryAssets)
			{
				if (UPGXPSOWarmUpConfig* Config = Cast<UPGXPSOWarmUpConfig>(AssetData.GetAsset()))
				{
					DiscoveredConfigs.AddUnique(Config);
				}
			}
		}

		if (!DiscoveredConfigs.IsEmpty())
		{
			SortDiscoveredConfigs();
			PGX_LOG_INFO(LogPGXPSO, TEXT("[PSO] %d configs resolved via PrimaryAssetType/ExplicitConfigPaths."), DiscoveredConfigs.Num());
			return;
		}
	}

	// EN: AssetRegistry fallback
	// ES: Fallback AssetRegistry
	const FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	const IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

	FARFilter Filter;
	Filter.ClassPaths.Add(UPGXPSOWarmUpConfig::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;

	TArray<FAssetData> AssetDataList;
	AssetRegistry.GetAssets(Filter, AssetDataList);

	for (const FAssetData& AssetData : AssetDataList)
	{
		UPGXPSOWarmUpConfig* Config = Cast<UPGXPSOWarmUpConfig>(AssetData.GetAsset());
		if (!Config)
		{
			PGX_LOG_WARNING(LogPGXPSO, TEXT("[PSO Discovery] Failed to load WarmUpConfig: %s"),
				*AssetData.GetObjectPathString());
			continue;
		}

		if (DiscoveredConfigs.Contains(Config))
		{
			continue;
		}

		DiscoveredConfigs.Add(Config);

		PGX_LOG_INFO(LogPGXPSO, TEXT("[PSO Discovery] Registered config '%s' — %d entries, activation: %d"),
			*Config->GetName(),
			Config->Entries.Num(),
			static_cast<int32>(Config->ActivationMode));
	}

	SortDiscoveredConfigs();

	if (DiscoveredConfigs.Num() > 0)
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("[PSO] %d configs auto-discovered from AssetRegistry. "
			"Configure a DataTable in Project Settings > PGX > PSO System to remove this warning. "
			"Auto-discovery is deprecated and will be removed in v0.6.0."),
			DiscoveredConfigs.Num());
	}
}

void UPGXPSOSubsystem::MergeEntries(const FGameplayTag& ContextFilter, TArray<FPGXPSOEntry>& OutEntries)
{
	TSet<FPGXPSOKey> LocalDedup;

	for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
	{
		if (!IsValid(Config)) continue;

		for (const FPGXPSOEntry& Entry : Config->Entries)
		{
			if (ContextFilter.IsValid())
			{
				const bool bMatchesFilter = (Entry.ContextTag == ContextFilter)
					|| (!Entry.ContextTag.IsValid() && ContextFilter == TAG_PGX_PSO_Context_Global.GetTag());
				if (!bMatchesFilter)
				{
					continue;
				}
			}

			const FPGXPSOKey Key = Entry.MakeKey();
			if (LocalDedup.Contains(Key))
			{
				continue;
			}
			LocalDedup.Add(Key);

			OutEntries.Add(Entry);
		}
	}
}

// ============================================================================
// EN: Pipeline Core
// ES: Pipeline Core
// ============================================================================

void UPGXPSOSubsystem::ProcessActivationMode(const UPGXPSOWarmUpConfig* Config)
{
	if (!IsValid(Config)) return;

	switch (Config->ActivationMode)
	{
	case EPGXPSOActivationMode::OnSubsystemInit:
	{
		if (Config->Entries.Num() > 0)
		{
			StartOrMergePipeline(Config->Entries, Config);
		}
		break;
	}
	case EPGXPSOActivationMode::OnGameFlowTag:
		break;
	case EPGXPSOActivationMode::OnLevelLoad:
		break;
	case EPGXPSOActivationMode::OnExplicitCall:
		break;
	}
}

bool UPGXPSOSubsystem::StartOrMergePipeline(const TArray<FPGXPSOEntry>& NewEntries, const UPGXPSOWarmUpConfig* SourceConfig)
{
	if (NewEntries.IsEmpty())
	{
		return false;
	}

	if (CurrentState == EPGXPSOWarmUpState::Loading
		|| CurrentState == EPGXPSOWarmUpState::Compiling
		|| CurrentState == EPGXPSOWarmUpState::Paused)
	{
		const EPGXPSOConcurrencyPolicy Policy = ActiveWarmUpConfig
			? ActiveWarmUpConfig->ConcurrencyPolicy
			: EPGXPSOConcurrencyPolicy::MergeAndContinue;

		if (Policy == EPGXPSOConcurrencyPolicy::RejectNew)
		{
			PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Warm-up request rejected (policy: RejectNew, state: %d)"),
				static_cast<int32>(CurrentState));
			OnWarmUpFailed.Broadcast(TEXT("Warm-up request rejected: already active (RejectNew policy)"));
			return false;
		}

		if (Policy == EPGXPSOConcurrencyPolicy::CancelAndRestart)
		{
			if (bIsRestartingPipeline)
			{
				PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Reentrant CancelAndRestart suppressed"));
				return false;
			}
			bIsRestartingPipeline = true;
			PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Cancelling current warm-up to restart (CancelAndRestart policy)"));
			CancelWarmUpInternal(/*bBroadcastState=*/false);
			bIsRestartingPipeline = false;
		}
		else // EPGXPSOConcurrencyPolicy::MergeAndContinue
		{
			TArray<FPGXPSOEntry> EntriesToMerge = NewEntries;
			if (EffectiveMaxEntries > 0)
			{
				const int32 RemainingBudget = FMath::Max(0, EffectiveMaxEntries - CachedProgress.TotalEntries);
				if (RemainingBudget == 0)
				{
					PGX_LOG_WARNING(LogPGXPSO,
						TEXT("UPGXPSOSubsystem::StartOrMergePipeline — Merge blocked by Profile cap EffectiveMaxEntries=%d"),
						EffectiveMaxEntries);
					return false;
				}
				if (EntriesToMerge.Num() > RemainingBudget)
				{
					PGX_LOG_WARNING(LogPGXPSO,
						TEXT("UPGXPSOSubsystem::StartOrMergePipeline — Merge truncated from %d to %d (EffectiveMaxEntries=%d)"),
						EntriesToMerge.Num(), RemainingBudget, EffectiveMaxEntries);
					EntriesToMerge.SetNum(RemainingBudget);
				}
			}

			CachedProgress.TotalEntries += EntriesToMerge.Num();

			if (CurrentState == EPGXPSOWarmUpState::Paused)
			{
				PendingBatchEntries.Append(EntriesToMerge);
				PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Merged %d entries (paused — will process on resume)"),
					EntriesToMerge.Num());
			}
			else if (CurrentBatchSize == 0)
			{
				PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Merged %d entries immediately into active unbatched pipeline"),
					EntriesToMerge.Num());
				SubmitEntries(EntriesToMerge);
			}
			else
			{
				PendingBatchEntries.Append(EntriesToMerge);
				if (CurrentState == EPGXPSOWarmUpState::Compiling)
				{
					SetState(EPGXPSOWarmUpState::Loading);
				}
				if (!BatchTickerHandle.IsValid())
				{
					BatchTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
						FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnBatchTimerTick),
						CurrentBatchDelay);
				}
				PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Merged %d entries into active batched pipeline"),
					EntriesToMerge.Num());
			}
			return true;
		}
	}

	TArray<FPGXPSOEntry> CappedEntries = NewEntries;
	if (EffectiveMaxEntries > 0 && CappedEntries.Num() > EffectiveMaxEntries)
	{
		PGX_LOG_WARNING(LogPGXPSO,
			TEXT("UPGXPSOSubsystem::StartOrMergePipeline — Profile clamp: %d entries truncated to EffectiveMaxEntries=%d"),
			CappedEntries.Num(), EffectiveMaxEntries);
		CappedEntries.SetNum(EffectiveMaxEntries);
	}

	ResetPipelineState();
	const uint64 Gen = PipelineGeneration;
	ActiveWarmUpConfig = IsValid(SourceConfig) ? SourceConfig : nullptr;

	CurrentBatchSize = SourceConfig ? FMath::Clamp(SourceConfig->BatchSize, 0, 1000) : 0;
	const float RawDelay = SourceConfig ? SourceConfig->BatchDelaySeconds : 0.016f;
	CurrentBatchDelay = (FMath::IsFinite(RawDelay) && RawDelay >= 0.0f) ? RawDelay : 0.016f;
	MaxSimultaneousLoads = SourceConfig ? FMath::Clamp(SourceConfig->MaxSimultaneousLoads, 1, 100) : 20;

	CachedProgress.TotalEntries = CappedEntries.Num();
	WarmUpStartTime = FPlatformTime::Seconds();

	if (SourceConfig && SourceConfig->bSaveCacheAfterWarmUp && SourceConfig->SavePolicy == EPGXPSOSavePolicy::Periodic)
	{
		StartOrStopPeriodicSaveTicker(true, SourceConfig->PeriodicSaveIntervalSeconds);
	}

	SetState(EPGXPSOWarmUpState::Loading);
	OnWarmUpBegin.Broadcast();
	OnWarmUpBeginNative.Broadcast();

	if (PipelineGeneration != Gen || CurrentState != EPGXPSOWarmUpState::Loading)
	{
		return false;
	}

	SubmitEntries(CappedEntries);
	return true;
}

void UPGXPSOSubsystem::SubmitEntries(const TArray<FPGXPSOEntry>& EntriesToSubmit)
{
	if (CurrentBatchSize == 0)
	{
		const uint64 Gen = PipelineGeneration;
		for (const FPGXPSOEntry& Entry : EntriesToSubmit)
		{
			if (PipelineGeneration != Gen || CurrentState == EPGXPSOWarmUpState::Idle || CurrentState == EPGXPSOWarmUpState::Failed)
			{
				return;
			}
			SubmitSingleEntry(Entry);
		}

		if (PipelineGeneration != Gen || CurrentState == EPGXPSOWarmUpState::Idle || CurrentState == EPGXPSOWarmUpState::Paused)
		{
			return;
		}

		if (TotalSubmitted > 0)
		{
			SetState(EPGXPSOWarmUpState::Compiling);
			if (!ProgressTickerHandle.IsValid())
			{
				ProgressTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
					FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnProgressCheckTick),
					0.1f);
			}
		}
		else if (CachedProgress.FailedEntries > 0)
		{
			FailWarmUp(FString::Printf(TEXT("All %d PSO entries failed to load or resolve"), CachedProgress.FailedEntries));
		}
		else
		{
			OnAllCompilationsComplete();
		}
	}
	else
	{
		PendingBatchEntries.Append(EntriesToSubmit);

		if (!BatchTickerHandle.IsValid())
		{
			BatchTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnBatchTimerTick),
				CurrentBatchDelay);
		}
	}
}

void UPGXPSOSubsystem::SubmitSingleEntry(const FPGXPSOEntry& Entry)
{
	const FPGXPSOKey Key = Entry.MakeKey();
	if (SubmittedKeys.Contains(Key))
	{
		CachedProgress.DeduplicatedEntries++;
		return;
	}

	if (Entry.EntryType == EPGXPSOEntryType::RawCache)
	{
		SubmittedKeys.Add(Key);
		if (FApp::CanEverRender() && GlobalPausedShaderBatchingCount == 0 && FShaderPipelineCache::IsBatchingPaused())
		{
			FShaderPipelineCache::ResumeBatching();
		}

		FPGXPendingPSOEntryTrack Track;
		Track.Entry = Entry;
		Track.SubmittedTimeSeconds = FPlatformTime::Seconds();
		TrackedEntries.Add(MoveTemp(Track));
		TotalSubmitted++;
		CachedProgress.TotalPrecacheRequests++;
		return;
	}

	UMaterialInterface* Mat = Entry.Material.LoadSynchronous();
	if (!IsValid(Mat))
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Failed to load material '%s' for entry '%s' — skipped"),
			*Entry.Material.GetAssetName(), *Entry.Label);
		CachedProgress.FailedEntries++;
		return;
	}

	const FVertexFactoryType* VF = ResolveVertexFactory(Entry.VertexFactory, Entry.CustomVertexFactoryName, Entry.bNaniteMesh);
	if (!VF)
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Could not resolve VF '%s' for entry '%s' — skipped"),
			*Entry.GetResolvedVertexFactoryName().ToString(), *Entry.Label);
		CachedProgress.FailedEntries++;
		return;
	}

	SubmittedKeys.Add(Key);

	if (Entry.bKeepLoadedAfterPrecache)
	{
		LoadedMaterials.AddUnique(Mat);
	}
	else
	{
		PruneCompletedTransientMaterials();
		TransientLoadedMaterials.AddUnique(Mat);
	}

	CurrentLoadedMaterialCount = LoadedMaterials.Num() + TransientLoadedMaterials.Num();
	PeakLoadedMaterialCount = FMath::Max(PeakLoadedMaterialCount, CurrentLoadedMaterialCount);

	FPSOPrecacheParams Params = BuildPrecacheParams(Entry);
	FGraphEventArray EntryEvents;
	const double SubStartTime = FPlatformTime::Seconds();
	if (FApp::CanEverRender())
	{
		EntryEvents = Mat->PrecachePSOs(VF, Params);
	}

	FPGXPendingPSOEntryTrack Track;
	Track.Entry = Entry;
	Track.SubmittedTimeSeconds = SubStartTime;

	for (const FGraphEventRef& Event : EntryEvents)
	{
		if (Event.IsValid())
		{
			Track.Events.Add(Event);
			ActiveGraphEvents.Add(Event);
		}
	}

	TrackedEntries.Add(MoveTemp(Track));
	TotalSubmitted++;
	CachedProgress.TotalPrecacheRequests++;

	PGX_LOG_VERBOSE(LogPGXPSO, TEXT("UPGXPSOSubsystem: Submitted '%s' (VF: %s, %d events)"),
		*Entry.Label,
		*Entry.GetResolvedVertexFactoryName().ToString(),
		EntryEvents.Num());
}

bool UPGXPSOSubsystem::OnBatchTimerTick(float /*DeltaTime*/)
{
	if (CurrentState != EPGXPSOWarmUpState::Loading)
	{
		BatchTickerHandle.Reset();
		return false;
	}

	if (PendingBatchEntries.IsEmpty())
	{
		BatchTickerHandle.Reset();

		if (TotalSubmitted > 0)
		{
			SetState(EPGXPSOWarmUpState::Compiling);

			if (!ProgressTickerHandle.IsValid())
			{
				ProgressTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
					FTickerDelegate::CreateUObject(this, &UPGXPSOSubsystem::OnProgressCheckTick),
					0.1f);
			}
		}
		else if (CachedProgress.FailedEntries > 0)
		{
			FailWarmUp(FString::Printf(TEXT("All %d PSO entries failed to load or resolve"), CachedProgress.FailedEntries));
		}
		else
		{
			OnAllCompilationsComplete();
		}

		return false;
	}

	const int32 Count = FMath::Min(CurrentBatchSize, PendingBatchEntries.Num());
	TArray<FPGXPSOEntry> Batch;
	Batch.Reserve(Count);
	for (int32 i = 0; i < Count; ++i)
	{
		Batch.Add(PendingBatchEntries[i]);
	}
	PendingBatchEntries.RemoveAt(0, Count);

	const uint64 Gen = PipelineGeneration;
	for (const FPGXPSOEntry& Entry : Batch)
	{
		if (PipelineGeneration != Gen || CurrentState != EPGXPSOWarmUpState::Loading)
		{
			BatchTickerHandle.Reset();
			return false;
		}
		SubmitSingleEntry(Entry);
	}

	if (PipelineGeneration != Gen || CurrentState != EPGXPSOWarmUpState::Loading)
	{
		BatchTickerHandle.Reset();
		return false;
	}

	UpdateProgress();
	OnWarmUpProgressDelegate.Broadcast(CachedProgress.CompletedEntries, CachedProgress.TotalEntries, CachedProgress.PercentComplete);
	OnWarmUpProgressNative.Broadcast(CachedProgress.CompletedEntries, CachedProgress.TotalEntries, CachedProgress.PercentComplete);
	if (PipelineGeneration == Gen && CurrentState == EPGXPSOWarmUpState::Loading)
	{
		BroadcastLoadingBridgeProgress();
	}

	return true;
}

bool UPGXPSOSubsystem::OnProgressCheckTick(float /*DeltaTime*/)
{
	if (CurrentState != EPGXPSOWarmUpState::Compiling)
	{
		ProgressTickerHandle.Reset();
		return false;
	}

	const uint64 Gen = PipelineGeneration;
	const double NowTime = FPlatformTime::Seconds();
	TArray<FPGXPSOEntry> NewlyCompletedEntries;

	int32 CompletedCount = 0;
	for (FPGXPendingPSOEntryTrack& Track : TrackedEntries)
	{
		if (!Track.bCompleted)
		{
			bool bAllDone = true;
			for (const FGraphEventRef& Event : Track.Events)
			{
				if (Event.IsValid() && !Event->IsComplete())
				{
					bAllDone = false;
					break;
				}
			}

			if (bAllDone)
			{
				Track.bCompleted = true;
				NewlyCompletedEntries.Add(Track.Entry);

#if WITH_EDITORONLY_DATA
				if (bIsRecording)
				{
					const float CompileMs = static_cast<float>(FMath::Max(0.0, (NowTime - Track.SubmittedTimeSeconds) * 1000.0));
					FPGXPSORecordedEntry Recorded;
					Recorded.MaterialPath = Track.Entry.Material.ToSoftObjectPath().ToString();
					Recorded.VertexFactoryName = Track.Entry.GetResolvedVertexFactoryName();
					Recorded.MeshPassName = StaticEnum<EPGXPSOMeshPassHint>()->GetNameStringByValue(static_cast<int64>(Track.Entry.PassHint));
					Recorded.Timestamp = FDateTime::Now();
					Recorded.FrameNumber = GFrameNumber;
					Recorded.PrecacheResult = FString::Printf(TEXT("%d events"), Track.Events.Num());
					Recorded.CompilationTimeMs = CompileMs;

					const UPGXPSOSettings* Settings = GetDefault<UPGXPSOSettings>();
					if (Settings)
					{
						Recorded.bCausedHitch = (CompileMs > Settings->HitchThresholdMs);
					}

					RecordedEntries.Add(Recorded);
					OnRecordingUpdate.Broadcast(Recorded);
					if (PipelineGeneration != Gen || CurrentState != EPGXPSOWarmUpState::Compiling)
					{
						ProgressTickerHandle.Reset();
						return false;
					}
				}
#endif
			}
		}

		if (Track.bCompleted)
		{
			CompletedCount++;
		}
	}

	for (const FPGXPSOEntry& CompletedEntry : NewlyCompletedEntries)
	{
		OnEntryCompiled.Broadcast(CompletedEntry);
		if (PipelineGeneration != Gen || CurrentState != EPGXPSOWarmUpState::Compiling)
		{
			ProgressTickerHandle.Reset();
			return false;
		}
	}

	const int32 TotalTracked = TrackedEntries.Num();
	CachedProgress.CompletedEntries = FMath::Min(CompletedCount, CachedProgress.TotalEntries);
	CachedProgress.ElapsedTimeSeconds = static_cast<float>(FPlatformTime::Seconds() - WarmUpStartTime);

	if (TotalTracked > 0)
	{
		const float CompileFraction = static_cast<float>(CompletedCount) / static_cast<float>(TotalTracked);
		const float MonotonicPercent = FMath::Clamp(0.5f + 0.5f * CompileFraction, 0.0f, 1.0f);
		CachedProgress.PercentComplete = FMath::Max(CachedProgress.PercentComplete, MonotonicPercent);
	}
	else
	{
		CachedProgress.PercentComplete = 1.0f;
	}

	if (CompletedCount >= TotalTracked)
	{
		ProgressTickerHandle.Reset();
		OnAllCompilationsComplete();
		return false;
	}

	OnWarmUpProgressDelegate.Broadcast(CachedProgress.CompletedEntries, TotalTracked, CachedProgress.PercentComplete);
	OnWarmUpProgressNative.Broadcast(CachedProgress.CompletedEntries, TotalTracked, CachedProgress.PercentComplete);
	if (PipelineGeneration != Gen || CurrentState != EPGXPSOWarmUpState::Compiling)
	{
		ProgressTickerHandle.Reset();
		return false;
	}
	BroadcastLoadingBridgeProgress();

	return true;
}

void UPGXPSOSubsystem::OnAllCompilationsComplete()
{
	const double ElapsedTime = FPlatformTime::Seconds() - WarmUpStartTime;

	StartOrStopPeriodicSaveTicker(false);
	TransientLoadedMaterials.Empty();
	CurrentLoadedMaterialCount = LoadedMaterials.Num();

	const UPGXPSOWarmUpConfig* CompletedConfig = ActiveWarmUpConfig.Get();
	ActiveWarmUpConfig = nullptr;

	if (TotalSubmitted > 0)
	{
		bCacheDirty = true;
	}

	if (IsValid(CompletedConfig) && CompletedConfig->bSaveCacheAfterWarmUp
		&& CompletedConfig->SavePolicy == EPGXPSOSavePolicy::OnCompleteOnly)
	{
		SaveCacheToDisk();
	}

	CachedProgress.CompletedEntries = FMath::Max(CachedProgress.CompletedEntries, TotalSubmitted);
	CachedProgress.PercentComplete = 1.0f;
	CachedProgress.ElapsedTimeSeconds = static_cast<float>(ElapsedTime);
	CachedProgress.PeakLoadedMaterials = PeakLoadedMaterialCount;

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Warm-up COMPLETE — %d entries, %d submitted, %d failed, %d dedup, %.2fs"),
		CachedProgress.TotalEntries,
		TotalSubmitted,
		CachedProgress.FailedEntries,
		CachedProgress.DeduplicatedEntries,
		ElapsedTime);

	SetState(EPGXPSOWarmUpState::Complete);

	OnWarmUpComplete.Broadcast();
	OnWarmUpCompleteNative.Broadcast();
	BroadcastLoadingBridgeComplete();
}

const FVertexFactoryType* UPGXPSOSubsystem::ResolveVertexFactory(EPGXVertexFactoryType Type, FName CustomName, bool bNaniteMesh) const
{
	if (bNaniteMesh && Type == EPGXVertexFactoryType::StaticMesh)
	{
		if (const FVertexFactoryType* NaniteVF = FVertexFactoryType::GetVFByName(FHashedName(FName(TEXT("FNaniteVertexFactory")))))
		{
			return NaniteVF;
		}
	}

	const FName VFName = PGXPSOUtils::ResolveVertexFactoryType(Type, CustomName);
	if (const FVertexFactoryType* DirectVF = FVertexFactoryType::GetVFByName(FHashedName(VFName)))
	{
		return DirectVF;
	}

	if (Type == EPGXVertexFactoryType::SkeletalMesh)
	{
		static const FName SkeletalCandidates[] =
		{
			FName(TEXT("TGPUSkinVertexFactoryDefault")),
			FName(TEXT("TGPUSkinVertexFactoryUnlimited")),
			FName(TEXT("FGPUSkinPassthroughVertexFactory")),
			FName(TEXT("FGPUSkinVertexFactory"))
		};
		for (const FName& Candidate : SkeletalCandidates)
		{
			if (const FVertexFactoryType* Resolved = FVertexFactoryType::GetVFByName(FHashedName(Candidate)))
			{
				return Resolved;
			}
		}
		for (TLinkedList<FVertexFactoryType*>::TIterator It(FVertexFactoryType::GetTypeList()); It; It.Next())
		{
			const FVertexFactoryType* CandidateVF = *It;
			if (CandidateVF && FCString::Stristr(CandidateVF->GetName(), TEXT("GPUSkin")) != nullptr)
			{
				return CandidateVF;
			}
		}
	}

	return nullptr;
}

FPSOPrecacheParams UPGXPSOSubsystem::BuildPrecacheParams(const FPGXPSOEntry& Entry) const
{
	FPSOPrecacheParams Params;
	Params.bRenderInMainPass = Entry.bRenderInMainPass;
	Params.bRenderInDepthPass = Entry.bRenderInDepthPass;
	Params.bCastShadow = Entry.bCastShadow;
	Params.bSkinnedMesh = Entry.bSkinnedMesh;
	Params.bRenderCustomDepth = Entry.bRenderCustomDepth;
	Params.SetMobility(Entry.Mobility.GetValue());
	Params.bSplineMesh = (Entry.VertexFactory == EPGXVertexFactoryType::SplineMesh);

	switch (Entry.PassHint)
	{
	case EPGXPSOMeshPassHint::ShadowDepth:
		Params.bCastShadow = true;
		break;
	case EPGXPSOMeshPassHint::DepthOnly:
		Params.bRenderInDepthPass = true;
		break;
	case EPGXPSOMeshPassHint::CustomDepth:
		Params.bRenderCustomDepth = true;
		break;
	default:
		break;
	}

	return Params;
}

void UPGXPSOSubsystem::ResetPipelineState()
{
	PipelineGeneration++;

	if (BatchTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(BatchTickerHandle);
		BatchTickerHandle.Reset();
	}
	if (ProgressTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ProgressTickerHandle);
		ProgressTickerHandle.Reset();
	}
	StartOrStopPeriodicSaveTicker(false);

	TrackedEntries.Empty();
	ActiveGraphEvents.Empty();
	PendingBatchEntries.Empty();
	TransientLoadedMaterials.Empty();
	SubmittedKeys.Empty();
	TotalSubmitted = 0;
	CurrentLoadedMaterialCount = LoadedMaterials.Num();
	PeakLoadedMaterialCount = CurrentLoadedMaterialCount;
	WarmUpStartTime = 0.0;

	CachedProgress = FPGXPSOWarmUpProgress();
}

void UPGXPSOSubsystem::UpdateProgress()
{
	CachedProgress.ElapsedTimeSeconds = static_cast<float>(FPlatformTime::Seconds() - WarmUpStartTime);

	int32 CompletedCount = 0;
	for (FPGXPendingPSOEntryTrack& Track : TrackedEntries)
	{
		if (Track.bCompleted)
		{
			CompletedCount++;
			continue;
		}

		bool bDone = true;
		for (const FGraphEventRef& Event : Track.Events)
		{
			if (Event.IsValid() && !Event->IsComplete())
			{
				bDone = false;
				break;
			}
		}
		if (bDone)
		{
			CompletedCount++;
		}
	}
	CachedProgress.CompletedEntries = FMath::Min(CompletedCount, CachedProgress.TotalEntries);

	if (CachedProgress.TotalEntries > 0)
	{
		const int32 Processed = TotalSubmitted + CachedProgress.FailedEntries + CachedProgress.DeduplicatedEntries;
		const float SubmissionFraction = static_cast<float>(FMath::Min(Processed, CachedProgress.TotalEntries))
			/ static_cast<float>(CachedProgress.TotalEntries);
		CachedProgress.PercentComplete = FMath::Max(CachedProgress.PercentComplete, 0.5f * SubmissionFraction);
	}

	CachedProgress.PeakLoadedMaterials = PeakLoadedMaterialCount;
}

// ============================================================================
// EN: GameFlow Bridge Messaging
// ES: Mensajeria de puente GameFlow
// ============================================================================

void UPGXPSOSubsystem::BindToGameFlowBridgeMessages()
{
	if (bGameFlowBridgeBound) return;

	const FGameplayTag GameFlowBridgeTag = TAG_PGX_Bridge_GameFlow_StateChanged.GetTag();
	if (!GameFlowBridgeTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: GameFlow bridge tag unavailable — OnGameFlowTag configs will not auto-trigger"));
		return;
	}

	TWeakObjectPtr<ThisClass> WeakThis(this);
	GameFlowBridgeMessageHandles.Add(PGXBaseMessaging::Listen<FPGXBridgeGameFlowChanged>(
		this,
		GameFlowBridgeTag,
		[WeakThis](FGameplayTag Channel, const FPGXBridgeGameFlowChanged& Payload)
		{
			if (ThisClass* StrongThis = WeakThis.Get())
			{
				StrongThis->OnGameFlowBridgeChanged(Channel, Payload);
			}
		}));

	if (!GameFlowBridgeMessageHandles.Last().IsValid())
	{
		GameFlowBridgeMessageHandles.RemoveAt(GameFlowBridgeMessageHandles.Num() - 1, 1, EAllowShrinking::No);
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: GameFlow bridge listener registration failed — OnGameFlowTag configs will not auto-trigger"));
		return;
	}

	bGameFlowBridgeBound = true;
	PGX_LOG_VERBOSE(LogPGXPSO, TEXT("UPGXPSOSubsystem: Bound to GameFlow bridge state-change messages"));
}

void UPGXPSOSubsystem::UnbindGameFlowBridgeMessages()
{
	PGXBaseMessaging::UnregisterAll(GameFlowBridgeMessageHandles);
	bGameFlowBridgeBound = false;
}

void UPGXPSOSubsystem::BindLevelFlowBridgeMessages()
{
	UnbindLevelFlowBridgeMessages();

	const FGameplayTag LevelFlowCompletedTag = TAG_PGX_Bridge_LevelFlow_TransitionCompleted.GetTag();
	if (!LevelFlowCompletedTag.IsValid())
	{
		return;
	}

	TWeakObjectPtr<ThisClass> WeakThis(this);
	FPGXMessageListenerHandle Handle = PGXBaseMessaging::Listen<FPGXBridgeLevelTransition>(
		this,
		LevelFlowCompletedTag,
		[WeakThis](FGameplayTag Channel, const FPGXBridgeLevelTransition& Payload)
		{
			if (ThisClass* StrongThis = WeakThis.Get())
			{
				StrongThis->OnLevelFlowBridgeCompleted(Channel, Payload);
			}
		});

	if (Handle.IsValid())
	{
		LevelFlowBridgeMessageHandles.Add(MoveTemp(Handle));
	}
}

void UPGXPSOSubsystem::UnbindLevelFlowBridgeMessages()
{
	PGXBaseMessaging::UnregisterAll(LevelFlowBridgeMessageHandles);
}

void UPGXPSOSubsystem::OnLevelFlowBridgeCompleted(FGameplayTag /*Channel*/, const FPGXBridgeLevelTransition& /*Payload*/)
{
	// EN: Persist cache on level transition if any discovered config enables SavePolicy::OnLevelTransition
	// ES: Persistir cache al transicionar de nivel si algun config habilita SavePolicy::OnLevelTransition
	if (bCacheDirty)
	{
		bool bShouldSaveOnTransition = (ActiveWarmUpConfig && ActiveWarmUpConfig->bSaveCacheAfterWarmUp
			&& ActiveWarmUpConfig->SavePolicy == EPGXPSOSavePolicy::OnLevelTransition);
		if (!bShouldSaveOnTransition)
		{
			for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
			{
				if (IsValid(Config) && Config->bSaveCacheAfterWarmUp
					&& Config->SavePolicy == EPGXPSOSavePolicy::OnLevelTransition)
				{
					bShouldSaveOnTransition = true;
					break;
				}
			}
		}
		if (bShouldSaveOnTransition)
		{
			SaveCacheToDisk();
		}
	}

	// EN: Trigger OnLevelLoad configs filtered by ActiveContexts
	// ES: Disparar configs OnLevelLoad filtrados por ActiveContexts
	for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
	{
		if (!IsValid(Config) || Config->ActivationMode != EPGXPSOActivationMode::OnLevelLoad)
		{
			continue;
		}

		TArray<FPGXPSOEntry> MatchingEntries;
		for (const FPGXPSOEntry& Entry : Config->Entries)
		{
			if (!Entry.ContextTag.IsValid() || ActiveContexts.Contains(Entry.ContextTag))
			{
				MatchingEntries.Add(Entry);
			}
		}

		if (!MatchingEntries.IsEmpty())
		{
			PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Level transition triggered OnLevelLoad config '%s' (%d entries)"),
				*Config->GetName(), MatchingEntries.Num());
			StartOrMergePipeline(MatchingEntries, Config);
		}
	}
}

void UPGXPSOSubsystem::OnGameFlowBridgeChanged(FGameplayTag /*Channel*/, const FPGXBridgeGameFlowChanged& Payload)
{
	const FGameplayTag FlowTag = Payload.NewState;
	if (!FlowTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem: Ignoring GameFlow bridge payload without valid NewState tag"));
		return;
	}

	for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
	{
		if (!IsValid(Config)) continue;
		if (Config->ActivationMode != EPGXPSOActivationMode::OnGameFlowTag) continue;
		if (!Config->TriggerGameFlowTag.IsValid()) continue;
		if (Config->TriggerGameFlowTag != FlowTag) continue;

		PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: GameFlow bridge tag '%s' triggered warm-up for config '%s'"),
			*FlowTag.ToString(), *Config->GetName());

		StartOrMergePipeline(Config->Entries, Config);
	}
}

#if WITH_DEV_AUTOMATION_TESTS
void UPGXPSOSubsystem::RebindGameFlowBridgeForTesting()
{
	UnbindGameFlowBridgeMessages();

	for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
	{
		if (IsValid(Config) && Config->ActivationMode == EPGXPSOActivationMode::OnGameFlowTag)
		{
			BindToGameFlowBridgeMessages();
			return;
		}
	}
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
void UPGXPSOSubsystem::InjectTestConfigForTesting(UPGXPSOWarmUpConfig* Config)
{
	if (!IsValid(Config))
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("[TestHarness] InjectTestConfigForTesting — invalid Config"));
		return;
	}

	DiscoveredConfigs.AddUnique(Config);
	PGX_LOG_INFO(LogPGXPSO, TEXT("[TestHarness] Injected test PSOWarmUpConfig: %s"), *Config->GetName());
}

void UPGXPSOSubsystem::ClearTestConfigsForTesting()
{
	const int32 Before = DiscoveredConfigs.Num();
	if (ActiveWarmUpConfig && ActiveWarmUpConfig->HasAnyFlags(RF_Transient)
		&& (CurrentState == EPGXPSOWarmUpState::Idle || CurrentState == EPGXPSOWarmUpState::Complete || CurrentState == EPGXPSOWarmUpState::Failed))
	{
		ActiveWarmUpConfig = nullptr;
	}
	DiscoveredConfigs.RemoveAll([](const TObjectPtr<UPGXPSOWarmUpConfig>& Cfg)
	{
		return IsValid(Cfg) && Cfg->HasAnyFlags(RF_Transient);
	});
	PGX_LOG_INFO(LogPGXPSO, TEXT("[TestHarness] ClearTestConfigsForTesting — removed %d transient configs"),
		Before - DiscoveredConfigs.Num());
}
#endif

TArray<FString> UPGXPSOSubsystem::ValidateConfigInternal(const UPGXPSOWarmUpConfig* Config) const
{
	TArray<FString> Errors;

	if (!IsValid(Config))
	{
		Errors.Add(TEXT("Config is null"));
		return Errors;
	}

	for (int32 i = 0; i < Config->Entries.Num(); ++i)
	{
		const FPGXPSOEntry& Entry = Config->Entries[i];

		if (Entry.EntryType == EPGXPSOEntryType::Material && Entry.Material.IsNull())
		{
			Errors.Add(FString::Printf(TEXT("[%d] '%s': Material is NULL"), i, *Entry.Label));
		}
		else if (Entry.EntryType == EPGXPSOEntryType::Material && !Entry.Material.IsNull())
		{
			const FSoftObjectPath& Path = Entry.Material.ToSoftObjectPath();
			if (!Path.IsValid())
			{
				Errors.Add(FString::Printf(TEXT("[%d] '%s': Material path invalid: %s"), i, *Entry.Label, *Path.ToString()));
			}
		}

		if (Entry.VertexFactory == EPGXVertexFactoryType::Custom && Entry.CustomVertexFactoryName.IsNone())
		{
			Errors.Add(FString::Printf(TEXT("[%d] '%s': Custom VF selected but name is empty"), i, *Entry.Label));
		}

		const FVertexFactoryType* VF = ResolveVertexFactory(Entry.VertexFactory, Entry.CustomVertexFactoryName, Entry.bNaniteMesh);
		if (!VF)
		{
			Errors.Add(FString::Printf(TEXT("[%d] '%s': VF '%s' could not be resolved"),
				i, *Entry.Label, *Entry.GetResolvedVertexFactoryName().ToString()));
		}
	}

	return Errors;
}

// ============================================================================
// EN: Console Commands
// ES: Comandos de Consola
// ============================================================================

void UPGXPSOSubsystem::ExecuteConsoleCommand(const FString& CommandName, const TArray<FString>& Args, UWorld* World)
{
	if (CommandName == TEXT("pgx.pso.cancel"))
	{
		CancelWarmUp();
		PGX_LOG_INFO(LogPGXPSO, TEXT("pgx.pso.cancel: Warm-up cancelled"));
		return;
	}
	if (CommandName == TEXT("pgx.pso.configs"))
	{
		const TCHAR* ModeNames[] = { TEXT("OnSubsystemInit"), TEXT("OnLevelLoad"), TEXT("OnGameFlowTag"), TEXT("OnExplicitCall") };
		PGX_LOG_INFO(LogPGXPSO, TEXT("=== PGX PSO Configs (%d) ==="), DiscoveredConfigs.Num());
		for (int32 i = 0; i < DiscoveredConfigs.Num(); ++i)
		{
			const UPGXPSOWarmUpConfig* Config = DiscoveredConfigs[i];
			if (!Config) continue;
			const int32 ModeIdx = static_cast<int32>(Config->ActivationMode);
			PGX_LOG_INFO(LogPGXPSO, TEXT("  [%d] '%s' — %d entries, activation: %s, batch: %d, concurrency: %d"),
				i,
				*Config->GetName(),
				Config->Entries.Num(),
				(ModeIdx >= 0 && ModeIdx < 4) ? ModeNames[ModeIdx] : TEXT("Unknown"),
				Config->BatchSize,
				static_cast<int32>(Config->ConcurrencyPolicy));
			if (Config->ActivationMode == EPGXPSOActivationMode::OnGameFlowTag && Config->TriggerGameFlowTag.IsValid())
			{
				PGX_LOG_INFO(LogPGXPSO, TEXT("        Trigger Tag: %s"), *Config->TriggerGameFlowTag.ToString());
			}
		}
		return;
	}
	if (CommandName == TEXT("pgx.pso.pause"))
	{
		PauseWarmUp();
		PGX_LOG_INFO(LogPGXPSO, TEXT("pgx.pso.pause: State is now %d"), static_cast<int32>(CurrentState));
		return;
	}
	if (CommandName == TEXT("pgx.pso.progress"))
	{
		PGX_LOG_INFO(LogPGXPSO, TEXT("=== PGX PSO Progress ==="));
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Total Entries: %d"), CachedProgress.TotalEntries);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Completed: %d"), CachedProgress.CompletedEntries);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Failed: %d"), CachedProgress.FailedEntries);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Deduplicated: %d"), CachedProgress.DeduplicatedEntries);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Percent: %.1f%%"), CachedProgress.PercentComplete * 100.0f);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Elapsed: %.2fs"), CachedProgress.ElapsedTimeSeconds);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Peak Materials Loaded: %d"), CachedProgress.PeakLoadedMaterials);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Precache Requests: %d"), CachedProgress.TotalPrecacheRequests);
		return;
	}
	if (CommandName == TEXT("pgx.pso.record.clear"))
	{
		#if WITH_EDITOR
					ClearRecording();
		#else
					PGX_LOG_WARNING(LogPGXPSO, TEXT("pgx.pso.record.clear: Recording is editor-only"));
		#endif
		return;
	}
	if (CommandName == TEXT("pgx.pso.record.export"))
	{
		#if WITH_EDITOR
					const FString Path = Args.Num() > 0 ? Args[0] : TEXT("");
					ExportRecordingToJson(Path);
		#else
					PGX_LOG_WARNING(LogPGXPSO, TEXT("pgx.pso.record.export: Recording is editor-only"));
		#endif
		return;
	}
	if (CommandName == TEXT("pgx.pso.record.start"))
	{
		#if WITH_EDITOR
					const FString SessionName = Args.Num() > 0 ? Args[0] : TEXT("");
					StartRecording(SessionName);
		#else
					PGX_LOG_WARNING(LogPGXPSO, TEXT("pgx.pso.record.start: Recording is editor-only"));
		#endif
		return;
	}
	if (CommandName == TEXT("pgx.pso.record.stop"))
	{
		#if WITH_EDITOR
					StopRecording();
		#else
					PGX_LOG_WARNING(LogPGXPSO, TEXT("pgx.pso.record.stop: Recording is editor-only"));
		#endif
		return;
	}
	if (CommandName == TEXT("pgx.pso.resume"))
	{
		ResumeWarmUp();
		PGX_LOG_INFO(LogPGXPSO, TEXT("pgx.pso.resume: State is now %d"), static_cast<int32>(CurrentState));
		return;
	}
	if (CommandName == TEXT("pgx.pso.save"))
	{
		SaveCacheToDisk();
		PGX_LOG_INFO(LogPGXPSO, TEXT("pgx.pso.save: Cache saved to disk"));
		return;
	}
	if (CommandName == TEXT("pgx.pso.stats"))
	{
		PGX_LOG_INFO(LogPGXPSO, TEXT("=== UE Native PSO Stats ==="));
		const int32 Remaining = static_cast<int32>(FShaderPipelineCache::NumPrecompilesRemaining());
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Precompiles Remaining: %d"), Remaining);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Batching Paused: %s"), FShaderPipelineCache::IsBatchingPaused() ? TEXT("YES") : TEXT("NO"));
		PGX_LOG_INFO(LogPGXPSO, TEXT("  PGX Submitted: %d"), TotalSubmitted);
		PGX_LOG_INFO(LogPGXPSO, TEXT("  PGX Active Graph Events: %d"), ActiveGraphEvents.Num());
		return;
	}
	if (CommandName == TEXT("pgx.pso.status"))
	{
		const TCHAR* StateNames[] = { TEXT("Idle"), TEXT("Loading"), TEXT("Compiling"), TEXT("Complete"), TEXT("Failed"), TEXT("Paused") };
		const int32 StateIdx = static_cast<int32>(CurrentState);
		PGX_LOG_INFO(LogPGXPSO, TEXT("=== PGX PSO Status ==="));
		PGX_LOG_INFO(LogPGXPSO, TEXT("  State: %s"), (StateIdx >= 0 && StateIdx < 6) ? StateNames[StateIdx] : TEXT("Unknown"));
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Discovered Configs: %d"), DiscoveredConfigs.Num());
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Active Contexts: %d"), ActiveContexts.Num());
		for (const FGameplayTag& Ctx : ActiveContexts)
		{
			PGX_LOG_INFO(LogPGXPSO, TEXT("    - %s"), *Ctx.ToString());
		}
		PGX_LOG_INFO(LogPGXPSO, TEXT("  Cache Dirty: %s"), bCacheDirty ? TEXT("YES") : TEXT("NO"));
		PGX_LOG_INFO(LogPGXPSO, TEXT("  GameFlow Bridge Bound: %s"), bGameFlowBridgeBound ? TEXT("YES") : TEXT("NO"));
		return;
	}
	if (CommandName == TEXT("pgx.pso.validate"))
	{
		TArray<const UPGXPSOWarmUpConfig*> ConfigsToValidate;

		if (Args.Num() > 0)
		{
			for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
			{
				if (IsValid(Config) && Config->GetName().Contains(Args[0]))
				{
					ConfigsToValidate.Add(Config);
				}
			}
			if (ConfigsToValidate.IsEmpty())
			{
				PGX_LOG_WARNING(LogPGXPSO, TEXT("pgx.pso.validate: No config matching '%s'"), *Args[0]);
				return;
			}
		}
		else
		{
			for (const TObjectPtr<UPGXPSOWarmUpConfig>& Config : DiscoveredConfigs)
			{
				if (IsValid(Config)) ConfigsToValidate.Add(Config);
			}
		}

		int32 TotalErrors = 0;
		int32 TotalEntries = 0;

		for (const UPGXPSOWarmUpConfig* Config : ConfigsToValidate)
		{
			PGX_LOG_INFO(LogPGXPSO, TEXT("--- Validating '%s' (%d entries) ---"), *Config->GetName(), Config->Entries.Num());
			TotalEntries += Config->Entries.Num();
			const TArray<FString> ConfigErrors = ValidateConfigInternal(Config);
			for (const FString& ErrorLine : ConfigErrors)
			{
				PGX_LOG_WARNING(LogPGXPSO, TEXT("  %s"), *ErrorLine);
				TotalErrors++;
			}
		}

		PGX_LOG_INFO(LogPGXPSO, TEXT("=== Validation Complete: %d entries, %d errors ==="), TotalEntries, TotalErrors);
		return;
	}
	if (CommandName == TEXT("pgx.pso.warmup"))
	{
		if (Args.Num() == 0)
		{
			const bool bResult = RequestWarmUpAll();
			PGX_LOG_INFO(LogPGXPSO, TEXT("pgx.pso.warmup (all): %s"), bResult ? TEXT("STARTED") : TEXT("FAILED/NO ENTRIES"));
		}
		else
		{
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
			if (!Tag.IsValid())
			{
				PGX_LOG_WARNING(LogPGXPSO, TEXT("pgx.pso.warmup: Invalid tag '%s'"), *Args[0]);
				return;
			}
			const bool bResult = RequestWarmUp(Tag);
			PGX_LOG_INFO(LogPGXPSO, TEXT("pgx.pso.warmup [%s]: %s"), *Tag.ToString(), bResult ? TEXT("STARTED") : TEXT("FAILED/NO ENTRIES"));
		}
		return;
	}
}


// ============================================================================
// EN: Recording API (Editor-only)
// ES: API de Grabacion (Solo-editor)
// ============================================================================

#if WITH_EDITOR

void UPGXPSOSubsystem::StartRecording(const FString& SessionName)
{
	if (bIsRecording)
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::StartRecording — Already recording session '%s'"), *RecordingSessionName);
		return;
	}

	const FString RawSession = SessionName.IsEmpty() ? FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")) : SessionName;
	RecordingSessionName = FPaths::MakeValidFileName(RawSession);
	if (RecordingSessionName.IsEmpty())
	{
		RecordingSessionName = TEXT("PSOSession");
	}
	RecordingStartTime = FPlatformTime::Seconds();
	RecordedEntries.Empty();
	bIsRecording = true;

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Recording started — session '%s'"), *RecordingSessionName);
}

void UPGXPSOSubsystem::StopRecording()
{
	if (!bIsRecording)
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::StopRecording — Not recording"));
		return;
	}

	bIsRecording = false;
	const double ElapsedTime = FPlatformTime::Seconds() - RecordingStartTime;

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Recording stopped — session '%s', %d entries, %.2fs"),
		*RecordingSessionName, RecordedEntries.Num(), ElapsedTime);
}

void UPGXPSOSubsystem::ClearRecording()
{
	if (bIsRecording)
	{
		StopRecording();
	}
	RecordedEntries.Empty();
	RecordingSessionName.Empty();
	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Recording cleared"));
}

bool UPGXPSOSubsystem::ExportRecordingToJson(const FString& FilePath)
{
	if (RecordedEntries.IsEmpty())
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("UPGXPSOSubsystem::ExportRecordingToJson — No recorded entries to export"));
		return false;
	}

	// EN: Build JSON array
	// ES: Construir array JSON
	TArray<TSharedPtr<FJsonValue>> JsonEntries;
	for (const FPGXPSORecordedEntry& Entry : RecordedEntries)
	{
		TSharedPtr<FJsonObject> EntryObj = MakeShared<FJsonObject>();
		EntryObj->SetStringField(TEXT("MaterialPath"), Entry.MaterialPath);
		EntryObj->SetStringField(TEXT("VertexFactory"), Entry.VertexFactoryName.ToString());
		EntryObj->SetStringField(TEXT("MeshPass"), Entry.MeshPassName);
		EntryObj->SetStringField(TEXT("Timestamp"), Entry.Timestamp.ToString());
		EntryObj->SetNumberField(TEXT("CompilationTimeMs"), Entry.CompilationTimeMs);
		EntryObj->SetBoolField(TEXT("CausedHitch"), Entry.bCausedHitch);
		EntryObj->SetNumberField(TEXT("FrameNumber"), static_cast<double>(Entry.FrameNumber));
		EntryObj->SetStringField(TEXT("PrecacheResult"), Entry.PrecacheResult);
		JsonEntries.Add(MakeShared<FJsonValueObject>(EntryObj));
	}

	// EN: Build root object
	// ES: Construir objeto raiz
	TSharedPtr<FJsonObject> RootObj = MakeShared<FJsonObject>();
	RootObj->SetStringField(TEXT("SessionName"), RecordingSessionName);
	RootObj->SetStringField(TEXT("ExportDate"), FDateTime::Now().ToString());
	RootObj->SetNumberField(TEXT("EntryCount"), RecordedEntries.Num());
	RootObj->SetArrayField(TEXT("Entries"), JsonEntries);

	// EN: Serialize to string
	// ES: Serializar a string
	FString OutputString;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputString);
	FJsonSerializer::Serialize(RootObj.ToSharedRef(), Writer);

	// EN: Resolve and confine output path strictly within ProjectSavedDir
	// ES: Resolver y confinar ruta de salida estrictamente bajo ProjectSavedDir
	const FString SafeBaseDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("PGX") / TEXT("PSO"));
	FString SavedRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
	FPaths::NormalizeFilename(SavedRoot);
	FPaths::CollapseRelativeDirectories(SavedRoot);
	if (!SavedRoot.EndsWith(TEXT("/")))
	{
		SavedRoot += TEXT("/");
	}

	FString ResolvedPath;
	if (FilePath.IsEmpty())
	{
		const FString SafeSession = FPaths::MakeValidFileName(
			RecordingSessionName.IsEmpty() ? FString(TEXT("Session")) : RecordingSessionName);
		ResolvedPath = SafeBaseDir / FString::Printf(TEXT("PSORecording_%s.json"),
			SafeSession.IsEmpty() ? TEXT("Session") : *SafeSession);
	}
	else if (FPaths::IsRelative(FilePath))
	{
		ResolvedPath = SafeBaseDir / FilePath;
	}
	else
	{
		ResolvedPath = FilePath;
	}

	ResolvedPath = FPaths::ConvertRelativePathToFull(ResolvedPath);
	FPaths::NormalizeFilename(ResolvedPath);
	FPaths::CollapseRelativeDirectories(ResolvedPath);

	if (!ResolvedPath.StartsWith(SavedRoot, ESearchCase::IgnoreCase))
	{
		PGX_LOG_ERROR(LogPGXPSO,
			TEXT("UPGXPSOSubsystem::ExportRecordingToJson — Rejected path outside ProjectSavedDir: '%s'"),
			*ResolvedPath);
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(ResolvedPath), true);

	if (FFileHelper::SaveStringToFile(OutputString, *ResolvedPath))
	{
		PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: Recording exported to '%s' (%d entries)"),
			*ResolvedPath, RecordedEntries.Num());
		return true;
	}

	PGX_LOG_ERROR(LogPGXPSO, TEXT("UPGXPSOSubsystem::ExportRecordingToJson — Failed to write file '%s'"), *ResolvedPath);
	return false;
}

TArray<FPGXPSOEntry> UPGXPSOSubsystem::ConvertRecordingToCatalogEntries(FGameplayTag DefaultContext) const
{
	TArray<FPGXPSOEntry> Result;
	TSet<FString> SeenKeys;

	for (const FPGXPSORecordedEntry& Recorded : RecordedEntries)
	{
		// EN: Deduplicate by (MaterialPath, VertexFactoryName, MeshPassName) so multi-VF variants survive
		// ES: Deduplicar por (MaterialPath, VertexFactoryName, MeshPassName) conservando variantes multi-VF
		const FString TupleKey = FString::Printf(TEXT("%s|%s|%s"),
			*Recorded.MaterialPath,
			*Recorded.VertexFactoryName.ToString(),
			*Recorded.MeshPassName);
		if (SeenKeys.Contains(TupleKey))
		{
			continue;
		}
		SeenKeys.Add(TupleKey);

		FPGXPSOEntry NewEntry;
		NewEntry.Material = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Recorded.MaterialPath));
		NewEntry.ContextTag = DefaultContext;
		NewEntry.Label = FPaths::GetBaseFilename(Recorded.MaterialPath);

		const FName VFName = Recorded.VertexFactoryName;
		if (VFName == TEXT("FLocalVertexFactory"))                      NewEntry.VertexFactory = EPGXVertexFactoryType::StaticMesh;
		else if (VFName == TEXT("FGPUSkinVertexFactory"))               NewEntry.VertexFactory = EPGXVertexFactoryType::SkeletalMesh;
		else if (VFName == TEXT("FInstancedStaticMeshVertexFactory"))   NewEntry.VertexFactory = EPGXVertexFactoryType::InstancedMesh;
		else if (VFName == TEXT("FSplineMeshVertexFactory"))            NewEntry.VertexFactory = EPGXVertexFactoryType::SplineMesh;
		else if (VFName == TEXT("FLandscapeVertexFactory"))             NewEntry.VertexFactory = EPGXVertexFactoryType::Landscape;
		else if (VFName == TEXT("FNiagaraSpriteVertexFactory"))         NewEntry.VertexFactory = EPGXVertexFactoryType::NiagaraSprite;
		else if (VFName == TEXT("FNiagaraMeshVertexFactory"))           NewEntry.VertexFactory = EPGXVertexFactoryType::NiagaraMesh;
		else
		{
			NewEntry.VertexFactory = EPGXVertexFactoryType::Custom;
			NewEntry.CustomVertexFactoryName = VFName;
		}

		Result.Add(NewEntry);
	}

	return Result;
}

TArray<FString> UPGXPSOSubsystem::ValidateConfig(const UPGXPSOWarmUpConfig* Config) const
{
	return ValidateConfigInternal(Config);
}

#endif // WITH_EDITOR

// ============================================================================
// EN: State Management
// ES: Gestion de Estado
// ============================================================================

void UPGXPSOSubsystem::SetState(EPGXPSOWarmUpState NewState)
{
	if (CurrentState == NewState)
	{
		return;
	}

	const EPGXPSOWarmUpState OldState = CurrentState;
	CurrentState = NewState;
	CachedProgress.State = NewState;

	PGX_LOG_INFO(LogPGXPSO, TEXT("UPGXPSOSubsystem: State %d -> %d"),
		static_cast<int32>(OldState), static_cast<int32>(NewState));

	// EN: Broadcast native state change
	// ES: Emitir cambio de estado nativo
	OnStateChangedNative.Broadcast(NewState);
	BroadcastLoadingBridgeState();
}

// ============================================================================
// Profile Integration
// ============================================================================

void UPGXPSOSubsystem::ApplyProfileConstraints(const FPGXResolvedProfile& Profile)
{
	// EN: Profile clamp materializes via RecomputeEffectiveBudgets (single source of truth).
	//     Budgets resolve into EffectiveMaxEntries/TimeBudgetMs/MaxShaders members, and
	//     RequestWarmUp/All apply them as hard caps using the runtime request path's effective-cap rule.
	// ES: El clamp por Profile se materializa via RecomputeEffectiveBudgets (fuente unica de verdad).
	//     Los presupuestos resuelven a EffectiveXxx y RequestWarmUp/All
	//     los aplican como tope duro.
	RecomputeEffectiveBudgets();

	PGX_LOG_INFO(LogPGXPSO, TEXT("[PSOSubsystem] Profile constraints applied via RecomputeEffectiveBudgets. Global ShaderBudget=%d, PSOBudget=%d"),
		Profile.Budgets.ShaderBudget, Profile.Budgets.PSOBudget);
}

void UPGXPSOSubsystem::HandleProfileChanged(const FPGXResolvedProfile& /*OldProfile*/, const FPGXResolvedProfile& NewProfile)
{
	ApplyProfileConstraints(NewProfile);
}

void UPGXPSOSubsystem::RecomputeEffectiveBudgets()
{
	int32 NewMaxEntries = 0;
	float NewTimeBudgetMs = 0.f;
	int32 NewMaxShaders = 0;

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const auto& B = PlatformCfg->PSOBudgets;
			NewMaxEntries = FMath::Max(0, B.MaxWarmUpEntries);
			NewTimeBudgetMs = (FMath::IsFinite(B.WarmUpTimeBudgetMs) && B.WarmUpTimeBudgetMs >= 0.f)
				? B.WarmUpTimeBudgetMs
				: 0.f;
			NewMaxShaders = FMath::Max(0, B.MaxShaderPermutations);
		}
	}

	const bool bChanged = (NewMaxEntries != EffectiveMaxEntries)
		|| (!FMath::IsNearlyEqual(NewTimeBudgetMs, EffectiveTimeBudgetMs))
		|| (NewMaxShaders != EffectiveMaxShaders);

	if (bChanged)
	{
		PGX_LOG_INFO(LogPGXPSO,
			TEXT("[PSOSubsystem] EffectiveBudgets: MaxEntries %d->%d, TimeBudgetMs %.1f->%.1f, MaxShaders %d->%d"),
			EffectiveMaxEntries, NewMaxEntries,
			EffectiveTimeBudgetMs, NewTimeBudgetMs,
			EffectiveMaxShaders, NewMaxShaders);

		EffectiveMaxEntries = NewMaxEntries;
		EffectiveTimeBudgetMs = NewTimeBudgetMs;
		EffectiveMaxShaders = NewMaxShaders;
	}
}

// ============================================================================
// EN: Test injection API (editor only)
// ES: API de inyeccion de test (solo editor)
// ============================================================================

#if WITH_EDITOR
void UPGXPSOSubsystem::InjectTestConfig(UPGXPSOWarmUpConfig* Config)
{
	if (!IsValid(Config))
	{
		PGX_LOG_WARNING(LogPGXPSO, TEXT("[TestHarness] InjectTestConfig — invalid Config"));
		return;
	}

	DiscoveredConfigs.AddUnique(Config);
	PGX_LOG_INFO(LogPGXPSO, TEXT("[TestHarness] Injected test PSOWarmUpConfig: %s"), *Config->GetName());
}

void UPGXPSOSubsystem::ClearTestConfigs()
{
	const int32 Before = DiscoveredConfigs.Num();
	if (ActiveWarmUpConfig && ActiveWarmUpConfig->HasAnyFlags(RF_Transient)
		&& (CurrentState == EPGXPSOWarmUpState::Idle || CurrentState == EPGXPSOWarmUpState::Complete || CurrentState == EPGXPSOWarmUpState::Failed))
	{
		ActiveWarmUpConfig = nullptr;
	}
	DiscoveredConfigs.RemoveAll([](const TObjectPtr<UPGXPSOWarmUpConfig>& Cfg)
	{
		return IsValid(Cfg) && Cfg->HasAnyFlags(RF_Transient);
	});
	PGX_LOG_INFO(LogPGXPSO, TEXT("[TestHarness] ClearTestConfigs — removed %d transient configs"),
		Before - DiscoveredConfigs.Num());
}
#endif

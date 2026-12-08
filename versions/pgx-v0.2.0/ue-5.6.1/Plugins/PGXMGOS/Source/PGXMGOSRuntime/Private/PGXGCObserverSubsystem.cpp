// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXGCObserverSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXGCObserverConfig.h"
#include "PGXMGOSSettings.h"
#include "Utils/PGXConfigResolution.h"
#include "PGXMGOSRuntime.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXPlatformConfig.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/UObjectArray.h"
#include "UObject/UObjectHash.h"
#include "UObject/UObjectIterator.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "HAL/PlatformMemory.h"
#include "HAL/IConsoleManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Containers/Ticker.h"

namespace
{
	float SanitizeEffectiveFloat(float Value, float DefaultValue, float MinVal, float MaxVal)
	{
		if (!FMath::IsFinite(Value))
		{
			return DefaultValue;
		}
		return FMath::Clamp(Value, MinVal, MaxVal);
	}

	bool IsGameplaySessionWorld(const UWorld* World)
	{
		if (!IsValid(World))
		{
			return false;
		}
		return World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE;
	}
}

// EN: Static instance cache / ES: Cache estatico de instancia
TWeakObjectPtr<UPGXGCObserverSubsystem> UPGXGCObserverSubsystem::CachedInstance = nullptr;

// ============================================================================
// Lifecycle
// ============================================================================

void UPGXGCObserverSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CachedInstance = this;
	bHasPendingPreSnapshot = false;
	bHasLastFullSnapshot = false;
	WarmupCycleCounter = 0;
	NonUObjectDriftConfirmCounter = 0;
	BudgetHistoryWindowSize = 0;
	BudgetMaxTrackedClasses = 0;
	BudgetMaxIncidentHistory = 0;

	// EN: Discover config DA via AssetRegistry / ES: Descubrir config DA via AssetRegistry
	DiscoverConfig();

	const FEffectiveConfig Eff = GetEffectiveConfig();
	EffectiveHistoryWindowSize = Eff.HistoryWindowSize;
	HistoryStore.Init(EffectiveHistoryWindowSize);

	// EN: Register GC delegates / ES: Registrar delegados GC
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddUObject(this, &UPGXGCObserverSubsystem::OnPreGarbageCollect);
	FCoreUObjectDelegates::GetPostGarbageCollect().AddUObject(this, &UPGXGCObserverSubsystem::OnPostGarbageCollect);

	// EN: Register engine travel and GameInstance delegates / ES: Registrar delegados de viaje y GameInstance
	FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UPGXGCObserverSubsystem::OnPreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UPGXGCObserverSubsystem::OnPostLoadMapWithWorld);
	FWorldDelegates::OnWorldCleanup.AddUObject(this, &UPGXGCObserverSubsystem::OnWorldCleanup);
	FWorldDelegates::OnStartGameInstance.AddUObject(this, &UPGXGCObserverSubsystem::OnStartGameInstance);

	// EN: Set initial mode through Shipping guard / ES: Establecer modo inicial pasando por guard de Shipping
	const EPGXGCObserverMode DesiredMode = ActiveConfig ? ActiveConfig->DefaultMode : EPGXGCObserverMode::Passive;
	if (DesiredMode == EPGXGCObserverMode::DeepTrack && DetermineExecutionMode() == EPGXExecutionMode::Shipping && !Eff.bAllowDeepTrackInShipping)
	{
		CurrentMode = EPGXGCObserverMode::Snapshot;
		PGX_LOG_WARNING(LogPGXMGOS, TEXT("DefaultMode DeepTrack disallowed in Shipping; falling back to Snapshot"));
	}
	else
	{
		CurrentMode = DesiredMode;
	}

	// EN: Resolve tracked/excluded classes from config / ES: Resolver clases rastreadas/excluidas desde config
	RebuildClassFilters();

#if !UE_BUILD_SHIPPING
	// EN: Register console commands / ES: Registrar comandos de consola
	RegisterConsoleCommands();
#endif

	// EN: Start inter-cycle ticker if enabled / ES: Iniciar ticker inter-ciclo si esta habilitado
	RestartInterCycleTicker();

	// EN: Bind to Profile subsystem if a GameInstance already exists / ES: Enlazar a Profile si ya existe un GameInstance
	if (UPGXProfileSubsystem* ProfileSS = UPGXProfileSubsystem::GetCachedInstance())
	{
		BindToProfileSubsystem(ProfileSS);
	}

	bIsInitialized = true;

#if !UE_BUILD_SHIPPING
	PGX_LOG_INFO(LogPGXMGOS, TEXT("UPGXGCObserverSubsystem initialized. Mode: %s, Config: %s"),
		*UEnum::GetValueAsString(CurrentMode),
		ActiveConfig ? *ActiveConfig->GetName() : TEXT("None (defaults)"));
#endif
}

void UPGXGCObserverSubsystem::Deinitialize()
{
	bIsInitialized = false;
	bHasPendingPreSnapshot = false;
	bHasLastFullSnapshot = false;

	// EN: Clear inter-cycle ticker / ES: Limpiar ticker inter-ciclo
	if (InterCycleTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(InterCycleTickerHandle);
		InterCycleTickerHandle.Reset();
	}

	// EN: Unregister GC delegates / ES: Desregistrar delegados GC
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().RemoveAll(this);
	FCoreUObjectDelegates::GetPostGarbageCollect().RemoveAll(this);

	// EN: Unregister engine travel and GameInstance delegates / ES: Desregistrar delegados de viaje y GameInstance
	FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FWorldDelegates::OnStartGameInstance.RemoveAll(this);

#if !UE_BUILD_SHIPPING
	// EN: Unregister console commands / ES: Desregistrar comandos de consola
	UnregisterConsoleCommands();
#endif

	// EN: Profile Unbind / ES: Desenlazar Profile
	if (BoundProfileSubsystem.IsValid())
	{
		BoundProfileSubsystem->OnProfileChangedNative.RemoveAll(this);
		BoundProfileSubsystem->OnProfileResolvedNative.RemoveAll(this);
		BoundProfileSubsystem.Reset();
	}
	if (UPGXProfileSubsystem* ProfileSS = UPGXProfileSubsystem::GetCachedInstance())
	{
		ProfileSS->OnProfileChangedNative.RemoveAll(this);
		ProfileSS->OnProfileResolvedNative.RemoveAll(this);
	}

	ResolvedTrackedClasses.Reset();
	ResolvedExcludedClasses.Reset();
	ClassPeakDeviation.Reset();
	ClassEverReturnedToBaseline.Reset();
	PreSnapshot = FPGXGCSnapshot();
	LastFullSnapshot = FPGXGCSnapshot();

#if !UE_BUILD_SHIPPING
	const uint64 ObservedCycles = NextCycleID > 0 ? (NextCycleID - 1) : 0;
	PGX_LOG_INFO(LogPGXMGOS, TEXT("UPGXGCObserverSubsystem deinitialized. Total cycles observed: %lld"), ObservedCycles);
#endif

	CachedInstance = nullptr;

	Super::Deinitialize();
}

// ============================================================================
// Static Access
// ============================================================================

UPGXGCObserverSubsystem* UPGXGCObserverSubsystem::GetCachedInstance()
{
	if (CachedInstance.IsValid())
	{
		return CachedInstance.Get();
	}
	if (GEngine)
	{
		UPGXGCObserverSubsystem* Sub = GEngine->GetEngineSubsystem<UPGXGCObserverSubsystem>();
		CachedInstance = Sub;
		return Sub;
	}
	return nullptr;
}

// ============================================================================
// GC Hooks
// ============================================================================

void UPGXGCObserverSubsystem::OnPreGarbageCollect()
{
	if (!bIsInitialized || CurrentMode == EPGXGCObserverMode::Off)
	{
		bHasPendingPreSnapshot = false;
		return;
	}

	bHasPendingPreSnapshot = true;
	CycleStartTime = FPlatformTime::Seconds();
	PreSnapshot = CaptureSnapshot(EPGXGCPhase::PreGC);

	// EN: Broadcast GC started / ES: Notificar GC iniciado
	const int64 CurrentCycleID = static_cast<int64>(NextCycleID);
	OnGCStarted.Broadcast(CurrentCycleID);
	OnGCStartedNative.Broadcast(NextCycleID);
}

void UPGXGCObserverSubsystem::OnPostGarbageCollect()
{
	if (!bIsInitialized || CurrentMode == EPGXGCObserverMode::Off)
	{
		bHasPendingPreSnapshot = false;
		return;
	}

	if (!bHasPendingPreSnapshot)
	{
		PGX_LOG_VERBOSE(LogPGXMGOS, TEXT("Ignoring unpaired PostGarbageCollect notification without matching PreGarbageCollect."));
		return;
	}
	bHasPendingPreSnapshot = false;

	const FPGXGCSnapshot PostSnapshot = CaptureSnapshot(EPGXGCPhase::PostGC);
	const double Duration = FMath::Max(0.0, FPlatformTime::Seconds() - CycleStartTime);
	const FPGXGCSnapshotDiff Diff = BuildDiff(PreSnapshot, PostSnapshot, Duration);

	// EN: Sample prior history statistics before pushing the current cycle so BurstClean evaluates against prior baseline
	// ES: Muestrear estadisticas previas del historial antes de insertar el ciclo actual
	const int32 PriorHistoryCount = HistoryStore.Count;
	const double PriorMovingAvgDelta = HistoryStore.MovingAvgDelta;
	const double PriorDeltaStdDev = HistoryStore.GetDeltaStdDev();

	HistoryStore.Push(PostSnapshot, Diff);

	// EN: Baseline auto-capture after independent warmup counter / ES: Auto-captura de baseline con contador independiente de warmup
	const FEffectiveConfig Eff = GetEffectiveConfig();
	if (CurrentBaseline.BaselineState == EPGXGCBaselineState::Uninitialized ||
		CurrentBaseline.BaselineState == EPGXGCBaselineState::Stale)
	{
		CurrentBaseline.BaselineState = EPGXGCBaselineState::Warmup;
		WarmupCycleCounter = 1;
	}
	else if (CurrentBaseline.BaselineState == EPGXGCBaselineState::Warmup)
	{
		WarmupCycleCounter++;
	}

	if (CurrentBaseline.BaselineState == EPGXGCBaselineState::Warmup && WarmupCycleCounter >= Eff.WarmupCycles)
	{
		TryCaptureBaseline(PostSnapshot);
	}

	// EN: Profile evaluation (skip if suppressed) / ES: Evaluacion de perfil (omitir si esta suprimido)
	if (!bIsSuppressed && CurrentBaseline.BaselineState == EPGXGCBaselineState::Valid)
	{
		EvaluateProfile(PostSnapshot, Diff, PriorHistoryCount, PriorMovingAvgDelta, PriorDeltaStdDev);
		CheckNonUObjectLeak(PostSnapshot);
	}

	// EN: Broadcast completion / ES: Notificar completado
	const int64 CurrentCycleID = static_cast<int64>(NextCycleID);
	OnGCCompleted.Broadcast(CurrentCycleID, Diff);
	OnGCCompletedNative.Broadcast(NextCycleID, PostSnapshot, Diff);

	NextCycleID++;
	CycleModCounter++;

	// EN: Reset inter-cycle counter / ES: Resetear contador inter-ciclo
	LastInterCycleUObjectCount = static_cast<uint32>(FMath::Max<int64>(0, PostSnapshot.TotalUObjectCount));
}

// ============================================================================
// Engine Hooks
// ============================================================================

void UPGXGCObserverSubsystem::OnPreLoadMap(const FString& MapName)
{
	// EN: Invalidate baseline on map change / ES: Invalidar baseline en cambio de mapa
	if (CurrentBaseline.BaselineState == EPGXGCBaselineState::Valid ||
		CurrentBaseline.BaselineState == EPGXGCBaselineState::Warmup)
	{
		InvalidateBaseline();
#if !UE_BUILD_SHIPPING
		PGX_LOG_INFO(LogPGXMGOS, TEXT("Baseline invalidated due to map load: %s"), *MapName);
#endif
	}
}

void UPGXGCObserverSubsystem::OnPostLoadMapWithWorld(UWorld* LoadedWorld)
{
	// EN: Log new world loaded / ES: Registrar nuevo mundo cargado
	if (IsValid(LoadedWorld))
	{
		PGX_LOG_VERBOSE(LogPGXMGOS, TEXT("New world loaded: %s — baseline will recapture after warmup"), *LoadedWorld->GetName());
	}
}

void UPGXGCObserverSubsystem::OnWorldCleanup(UWorld* World, bool bSessionEnded, bool /*bCleanupResources*/)
{
	if (!bSessionEnded)
	{
		return;
	}

	if (CurrentBaseline.BaselineState != EPGXGCBaselineState::Valid &&
		CurrentBaseline.BaselineState != EPGXGCBaselineState::Warmup)
	{
		return;
	}

	// EN: Ignore preview/inactive auxiliary worlds so closing editor preview tabs does not drop live baseline
	// ES: Ignorar mundos preview/inactivos para no invalidar el baseline de una sesion activa
	if (World && !IsGameplaySessionWorld(World))
	{
		return;
	}

	// EN: In Multi-PIE, keep engine baseline alive while another Game/PIE world remains active
	// ES: En Multi-PIE, mantener el baseline mientras siga activo otro mundo Game/PIE
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* ContextWorld = Context.World();
			if (ContextWorld && ContextWorld != World && IsGameplaySessionWorld(ContextWorld) && !ContextWorld->bIsTearingDown)
			{
				return;
			}
		}
	}

	InvalidateBaseline();
#if !UE_BUILD_SHIPPING
	PGX_LOG_INFO(LogPGXMGOS, TEXT("Baseline invalidated due to session end"));
#endif
}

// ============================================================================
// Inter-Cycle Monitoring
// ============================================================================

bool UPGXGCObserverSubsystem::OnInterCycleCheck(float /*DeltaTime*/)
{
	if (CurrentMode == EPGXGCObserverMode::Off || !bIsInitialized) return true;

	const FEffectiveConfig Eff = GetEffectiveConfig();
	const uint32 CurrentCount = static_cast<uint32>(FMath::Max<int32>(0, GUObjectArray.GetObjectArrayNumMinusAvailable()));
	const int64 Delta = static_cast<int64>(CurrentCount) - static_cast<int64>(LastInterCycleUObjectCount);

	if (Eff.bEnableIncidents && !bIsSuppressed && static_cast<float>(Delta) > Eff.CriticalGrowthThreshold)
	{
		RaiseIncident(EPGXGCSeverity::Info, FName("GCPressureWarning"),
			FString::Printf(TEXT("UObject growth of %lld without GC (threshold: %.0f)"), Delta, Eff.CriticalGrowthThreshold));
	}

	LastInterCycleUObjectCount = CurrentCount;
	return true; // EN: Continue ticking / ES: Continuar ticking
}

// ============================================================================
// Snapshot Builder
// ============================================================================

FPGXGCSnapshot UPGXGCObserverSubsystem::CaptureSnapshot(EPGXGCPhase Phase)
{
	const FEffectiveConfig Eff = GetEffectiveConfig();

	FPGXGCSnapshot Snapshot;
	Snapshot.CycleID = static_cast<int64>(NextCycleID);
	Snapshot.Timestamp = FPlatformTime::Seconds();
	Snapshot.Phase = Phase;
	Snapshot.ExecMode = DetermineExecutionMode();

#if UE_BUILD_DEBUG
	Snapshot.BuildConfig = FName("Debug");
#elif UE_BUILD_DEVELOPMENT
	Snapshot.BuildConfig = FName("Development");
#elif UE_BUILD_SHIPPING
	Snapshot.BuildConfig = FName("Shipping");
#else
	Snapshot.BuildConfig = FName("Unknown");
#endif

	// EN: O(1) live UObject count (excluding freed/available indices) / ES: Conteo O(1) de UObjects vivos
	Snapshot.TotalUObjectCount = static_cast<int64>(FMath::Max<int32>(0, GUObjectArray.GetObjectArrayNumMinusAvailable()));

	// EN: Process memory (gated by config flag) / ES: Memoria del proceso (controlado por flag de config)
	Snapshot.ProcessMemoryMB = Eff.bEnableProcessMemoryTracking ? CaptureProcessMemory() : 0.0f;

	if (CurrentMode == EPGXGCObserverMode::Passive)
	{
		// EN: Passive mode — zero UObject iteration / ES: Modo pasivo — sin iteracion
		return Snapshot;
	}

	// EN: Targeted per-class tracking (O(instances of tracked classes), never stored twice in TopClasses)
	// ES: Rastreo dirigido por clase (nunca duplicado en TopClasses)
	CaptureTrackedClassCounts(Snapshot);

	const bool bFullCapture = (Eff.SnapshotFrequency <= 1)
		|| (CycleModCounter % static_cast<uint32>(Eff.SnapshotFrequency) == 0)
		|| !bHasLastFullSnapshot;

	if (bFullCapture)
	{
		int64 ActorCount = 0;
		int64 ComponentCount = 0;
		int64 PendingKillCount = 0;
		int64 RootSetCount = 0;
		TMap<FName, int32> ClassCountMap;

		// EN: Single thread-safe raw GUObjectArray pass accurately capturing RootSet and Garbage/Unreachable objects
		// ES: Pasada unica thread-safe sobre GUObjectArray capturando RootSet y objetos Garbage/Unreachable
		GUObjectArray.LockInternalArray();
		for (FRawObjectIterator It; It; ++It)
		{
			FUObjectItem* Item = *It;
			if (!Item)
			{
				continue;
			}

			if (Item->IsRootSet())
			{
				RootSetCount++;
			}

			if (Item->IsGarbage() || Item->IsUnreachable())
			{
				PendingKillCount++;
				continue;
			}

			if (Item->HasAnyFlags(EInternalObjectFlags::PendingConstruction | EInternalObjectFlags::AutoRTFMConstructionAborted))
			{
				continue;
			}

			UObject* Obj = static_cast<UObject*>(Item->GetObject());
			if (!Obj || Obj->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject | RF_BeginDestroyed | RF_FinishDestroyed))
			{
				continue;
			}

			if (Obj->IsA<AActor>())
			{
				ActorCount++;
			}
			else if (Obj->IsA<UActorComponent>())
			{
				ComponentCount++;
			}

			if (CurrentMode == EPGXGCObserverMode::DeepTrack)
			{
				UClass* ObjClass = Obj->GetClass();
				const FName ClassName = ObjClass ? ObjClass->GetFName() : NAME_None;
				if (!ClassName.IsNone() && !IsClassExcluded(ClassName))
				{
					ClassCountMap.FindOrAdd(ClassName)++;
				}
			}
		}
		GUObjectArray.UnlockInternalArray();

		if (CurrentMode == EPGXGCObserverMode::DeepTrack)
		{
			ClassCountMap.ValueSort([](int32 A, int32 B) { return A > B; });
			int32 Added = 0;
			for (const auto& Pair : ClassCountMap)
			{
				if (Added >= Eff.TopKClasses)
				{
					break;
				}
				FPGXGCClassCount Entry;
				Entry.ClassName = Pair.Key;
				Entry.InstanceCount = Pair.Value;
				Snapshot.TopClasses.Add(Entry);
				Added++;
			}
		}
		else
		{
			// EN: In Snapshot mode, expose tracked class counts via TopClasses sorted descending
			// ES: En modo Snapshot, exponer conteos rastreados en TopClasses ordenados descendentemente
			for (const auto& Pair : Snapshot.TrackedClassCounts)
			{
				FPGXGCClassCount Entry;
				Entry.ClassName = Pair.Key;
				Entry.InstanceCount = Pair.Value;
				Snapshot.TopClasses.Add(Entry);
			}
			Snapshot.TopClasses.Sort([](const FPGXGCClassCount& A, const FPGXGCClassCount& B)
			{
				return A.InstanceCount > B.InstanceCount;
			});
		}

		Snapshot.TotalActorCount = ActorCount;
		Snapshot.TotalComponentCount = ComponentCount;
		Snapshot.PendingKillCount = PendingKillCount;
		Snapshot.RootSetEstimate = RootSetCount;

		if (Phase == EPGXGCPhase::PostGC)
		{
			LastFullSnapshot = Snapshot;
			bHasLastFullSnapshot = true;
		}
	}
	else
	{
		// EN: Carry forward full-iteration metrics on skipped frequency cycles to avoid synthetic zero-drops
		// ES: Mantener metricas de iteracion completa en ciclos saltados para evitar caidas sinteticas a cero
		const FPGXGCSnapshot& SourceSnapshot = (Phase == EPGXGCPhase::PostGC && PreSnapshot.Phase == EPGXGCPhase::PreGC)
			? PreSnapshot
			: LastFullSnapshot;
		Snapshot.TotalActorCount = SourceSnapshot.TotalActorCount;
		Snapshot.TotalComponentCount = SourceSnapshot.TotalComponentCount;
		Snapshot.PendingKillCount = SourceSnapshot.PendingKillCount;
		Snapshot.RootSetEstimate = SourceSnapshot.RootSetEstimate;
		Snapshot.TopClasses = SourceSnapshot.TopClasses;
	}

	return Snapshot;
}

void UPGXGCObserverSubsystem::CaptureTrackedClassCounts(FPGXGCSnapshot& OutSnapshot)
{
	OutSnapshot.TrackedClassCounts.Reset();

	TArray<UObject*> FoundObjects;
	TSet<FName> SeenClassNames;
	for (const TWeakObjectPtr<UClass>& WeakTrackedClass : ResolvedTrackedClasses)
	{
		UClass* TrackedClass = WeakTrackedClass.Get();
		if (!IsValid(TrackedClass))
		{
			continue;
		}

		const FName ClassName = TrackedClass->GetFName();
		if (IsClassExcluded(ClassName) || SeenClassNames.Contains(ClassName))
		{
			continue;
		}
		SeenClassNames.Add(ClassName);

		FoundObjects.Reset();
		GetObjectsOfClass(
			TrackedClass,
			FoundObjects,
			true,
			RF_ClassDefaultObject | RF_ArchetypeObject,
			EInternalObjectFlags::Garbage | EInternalObjectFlags::Unreachable);

		OutSnapshot.TrackedClassCounts.Add(ClassName, FoundObjects.Num());
	}
}

float UPGXGCObserverSubsystem::CaptureProcessMemory() const
{
	FPlatformMemoryStats MemStats = FPlatformMemory::GetStats();
	return static_cast<float>(MemStats.UsedPhysical) / (1024.0f * 1024.0f);
}

// ============================================================================
// Diff Builder
// ============================================================================

FPGXGCSnapshotDiff UPGXGCObserverSubsystem::BuildDiff(const FPGXGCSnapshot& Pre, const FPGXGCSnapshot& Post, double Duration)
{
	FPGXGCSnapshotDiff Diff;
	Diff.CycleID = Post.CycleID;
	Diff.DurationSeconds = FMath::Max(0.0, Duration);
	Diff.DeltaTotalUObject = Post.TotalUObjectCount - Pre.TotalUObjectCount;
	Diff.DeltaActorCount = Post.TotalActorCount - Pre.TotalActorCount;
	Diff.DeltaComponentCount = Post.TotalComponentCount - Pre.TotalComponentCount;
	Diff.DeltaPendingKill = Post.PendingKillCount - Pre.PendingKillCount;
	Diff.DeltaRootSet = Post.RootSetEstimate - Pre.RootSetEstimate;
	Diff.ProcessMemoryDeltaMB = Post.ProcessMemoryMB - Pre.ProcessMemoryMB;

	// EN: Build deduplicated per-class deltas (TrackedClassCounts take precedence, TopClasses fill any extras)
	// ES: Construir deltas por clase sin duplicados
	TSet<FName> ProcessedClasses;
	for (const auto& Pair : Post.TrackedClassCounts)
	{
		ProcessedClasses.Add(Pair.Key);
		const int32* PreCountPtr = Pre.TrackedClassCounts.Find(Pair.Key);
		const int32 PreCount = PreCountPtr ? *PreCountPtr : 0;
		const int32 Delta = Pair.Value - PreCount;
		if (Delta != 0)
		{
			FPGXGCClassDelta ClassDelta;
			ClassDelta.ClassName = Pair.Key;
			ClassDelta.DeltaCount = Delta;
			Diff.ClassDeltas.Add(ClassDelta);
		}
	}

	TMap<FName, int64> PreTopMap;
	for (const FPGXGCClassCount& Entry : Pre.TopClasses)
	{
		PreTopMap.Add(Entry.ClassName, Entry.InstanceCount);
	}
	for (const FPGXGCClassCount& Entry : Post.TopClasses)
	{
		if (ProcessedClasses.Contains(Entry.ClassName))
		{
			continue;
		}
		ProcessedClasses.Add(Entry.ClassName);
		const int64* PreCountPtr = PreTopMap.Find(Entry.ClassName);
		const int64 PreCount = PreCountPtr ? *PreCountPtr : 0;
		const int32 Delta = static_cast<int32>(static_cast<int64>(Entry.InstanceCount) - PreCount);
		if (Delta != 0)
		{
			FPGXGCClassDelta ClassDelta;
			ClassDelta.ClassName = Entry.ClassName;
			ClassDelta.DeltaCount = Delta;
			Diff.ClassDeltas.Add(ClassDelta);
		}
	}

	return Diff;
}

// ============================================================================
// Profile Engine
// ============================================================================

void UPGXGCObserverSubsystem::EvaluateProfile(
	const FPGXGCSnapshot& PostSnapshot,
	const FPGXGCSnapshotDiff& Diff,
	int32 PriorHistoryCount,
	double PriorMovingAvgDelta,
	double PriorDeltaStdDev)
{
	const FEffectiveConfig Eff = GetEffectiveConfig();
	const EPGXGCProfileState NewState = ClassifyState(PostSnapshot, Diff, PriorHistoryCount, PriorMovingAvgDelta, PriorDeltaStdDev);

	if (NewState != CurrentProfile.CurrentState)
	{
		const EPGXGCProfileState OldState = CurrentProfile.CurrentState;
		CurrentProfile.CurrentState = NewState;
		CurrentProfile.CyclesInState = 1;
		CurrentProfile.Confidence = FMath::Min(1.0f, 1.0f / static_cast<float>(Eff.ConfirmCycles));

		// EN: Broadcast state change / ES: Notificar cambio de estado
		OnProfileStateChanged.Broadcast(NewState, OldState);
		OnProfileStateChangedNative.Broadcast(NewState, OldState);

#if !UE_BUILD_SHIPPING
		PGX_LOG_INFO(LogPGXMGOS, TEXT("Profile state changed: %s -> %s"),
			*UEnum::GetValueAsString(OldState), *UEnum::GetValueAsString(NewState));
#endif
	}
	else
	{
		CurrentProfile.CyclesInState++;
		CurrentProfile.Confidence = FMath::Min(1.0f, static_cast<float>(CurrentProfile.CyclesInState) / static_cast<float>(Eff.ConfirmCycles));
	}

	// EN: Generate incidents for confirmed anomalous states (works with defaults or DA)
	// ES: Generar incidentes para estados anomalos confirmados (funciona con defaults o DA)
	if (Eff.bEnableIncidents && CurrentProfile.CyclesInState == Eff.ConfirmCycles)
	{
		switch (CurrentProfile.CurrentState)
		{
		case EPGXGCProfileState::Accumulation:
			RaiseIncident(EPGXGCSeverity::Warning, FName("Accumulation"),
				FString::Printf(TEXT("UObject accumulation confirmed after %d cycles (drift: %lld)"),
					Eff.ConfirmCycles, PostSnapshot.TotalUObjectCount - CurrentBaseline.TotalUObjectCount));
			break;
		case EPGXGCProfileState::LeakSuspected:
			RaiseIncident(EPGXGCSeverity::Critical, FName("LeakSuspected"),
				FString::Printf(TEXT("Memory leak suspected — persistent growth confirmed after %d cycles"), Eff.ConfirmCycles));
			break;
		case EPGXGCProfileState::PendingKillSaturation:
			RaiseIncident(EPGXGCSeverity::Warning, FName("PendingKillSaturation"),
				FString::Printf(TEXT("PendingKill saturation detected — ratio: %.3f"),
					PostSnapshot.TotalUObjectCount > 0
						? static_cast<float>(PostSnapshot.PendingKillCount) / static_cast<float>(PostSnapshot.TotalUObjectCount)
						: 0.0f));
			break;
		case EPGXGCProfileState::RootExpansion:
			RaiseIncident(EPGXGCSeverity::Warning, FName("RootExpansion"),
				TEXT("Root set expanding without matching destruction"));
			break;
		default:
			break;
		}
	}

	// EN: BurstClean is an immediate single-cycle event / ES: BurstClean es un evento inmediato de un solo ciclo
	if (Eff.bEnableIncidents && CurrentProfile.CurrentState == EPGXGCProfileState::BurstClean && CurrentProfile.CyclesInState == 1)
	{
		RaiseIncident(EPGXGCSeverity::Info, FName("BurstClean"),
			FString::Printf(TEXT("Burst destruction observed (delta: %lld UObjects)"), Diff.DeltaTotalUObject));
	}

	// EN: Evaluate per-class health if applicable / ES: Evaluar salud por clase si aplica
	if (CurrentMode == EPGXGCObserverMode::DeepTrack || CurrentMode == EPGXGCObserverMode::Snapshot)
	{
		EvaluateClassHealth();
	}
}

EPGXGCProfileState UPGXGCObserverSubsystem::ClassifyState(
	const FPGXGCSnapshot& Snapshot,
	const FPGXGCSnapshotDiff& Diff,
	int32 PriorHistoryCount,
	double PriorMovingAvgDelta,
	double PriorDeltaStdDev)
{
	if (!CurrentBaseline.bValid) return EPGXGCProfileState::Stable;

	// EN: Check for BurstClean first (high priority) / ES: Verificar BurstClean primero (alta prioridad)
	if (DetectBurstClean(Diff, PriorHistoryCount, PriorMovingAvgDelta, PriorDeltaStdDev))
	{
		return EPGXGCProfileState::BurstClean;
	}

	// EN: Check PendingKill saturation / ES: Verificar saturacion PendingKill
	if (DetectPKSaturation(Snapshot))
	{
		return EPGXGCProfileState::PendingKillSaturation;
	}

	// EN: Check root expansion / ES: Verificar expansion del root set
	if (DetectRootExpansion(Diff))
	{
		return EPGXGCProfileState::RootExpansion;
	}

	if (HistoryStore.Count >= 2)
	{
		const TArray<FPGXGCSnapshot> LastTwo = HistoryStore.GetRecentSnapshots(2);
		if (LastTwo.Num() == 2 &&
			LastTwo[0].CycleID == Snapshot.CycleID &&
			LastTwo[0].RootSetEstimate > LastTwo[1].RootSetEstimate &&
			LastTwo[0].TotalUObjectCount > LastTwo[1].TotalUObjectCount)
		{
			return EPGXGCProfileState::RootExpansion;
		}
	}

	// EN: Check for leak vs accumulation / ES: Verificar leak vs acumulacion
	const FEffectiveConfig Eff = GetEffectiveConfig();
	const int64 Drift = Snapshot.TotalUObjectCount - CurrentBaseline.TotalUObjectCount;
	const float DriftRatio = CurrentBaseline.TotalUObjectCount > 0
		? static_cast<float>(Drift) / static_cast<float>(CurrentBaseline.TotalUObjectCount)
		: 0.0f;

	if (static_cast<float>(Drift) > Eff.EpsilonAbsolute)
	{
		if (DriftRatio > Eff.ThresholdLeak)
		{
			return EPGXGCProfileState::LeakSuspected;
		}
		if (DriftRatio > Eff.ThresholdAccumulation)
		{
			return EPGXGCProfileState::Accumulation;
		}
	}

	return EPGXGCProfileState::Stable;
}

bool UPGXGCObserverSubsystem::DetectBurstClean(
	const FPGXGCSnapshotDiff& Diff,
	int32 PriorHistoryCount,
	double PriorMovingAvgDelta,
	double PriorDeltaStdDev) const
{
	const FEffectiveConfig Eff = GetEffectiveConfig();
	if (PriorHistoryCount < 2 || Diff.DeltaTotalUObject >= 0)
	{
		return false;
	}

	const double DestructionMag = static_cast<double>(FMath::Abs(Diff.DeltaTotalUObject));
	if (DestructionMag <= static_cast<double>(Eff.EpsilonAbsolute))
	{
		return false;
	}

	const double DropBelowMean = PriorMovingAvgDelta - static_cast<double>(Diff.DeltaTotalUObject);
	const double ThresholdMag = FMath::Max(
		PriorDeltaStdDev * static_cast<double>(Eff.ThresholdZScoreDestruction),
		FMath::Max(static_cast<double>(Eff.EpsilonAbsolute), FMath::Abs(PriorMovingAvgDelta) * static_cast<double>(Eff.ThresholdZScoreDestruction)));
	return DropBelowMean > ThresholdMag;
}

bool UPGXGCObserverSubsystem::DetectPKSaturation(const FPGXGCSnapshot& Snapshot) const
{
	const FEffectiveConfig Eff = GetEffectiveConfig();
	if (Snapshot.TotalUObjectCount <= 0) return false;

	const float Ratio = static_cast<float>(Snapshot.PendingKillCount) / static_cast<float>(Snapshot.TotalUObjectCount);
	return Ratio > Eff.ThresholdPKRatio;
}

bool UPGXGCObserverSubsystem::DetectRootExpansion(const FPGXGCSnapshotDiff& Diff) const
{
	// EN: Root set growing without proportional destruction
	// ES: Root set creciendo sin destruccion proporcional
	return Diff.DeltaRootSet > 0 && Diff.DeltaTotalUObject > 0;
}

void UPGXGCObserverSubsystem::CheckNonUObjectLeak(const FPGXGCSnapshot& Snapshot)
{
	const FEffectiveConfig Eff = GetEffectiveConfig();
	if (!Eff.bEnableProcessMemoryTracking || !Eff.bEnableIncidents || !CurrentBaseline.bValid)
	{
		NonUObjectDriftConfirmCounter = 0;
		return;
	}

	const float MemDrift = Snapshot.ProcessMemoryMB - CurrentBaseline.BaselineProcessMemoryMB;
	const int64 UObjDrift = Snapshot.TotalUObjectCount - CurrentBaseline.TotalUObjectCount;

	// EN: Memory growing consistently over ConfirmCycles while UObjects remain stable
	// ES: Memoria creciendo consistentemente durante ConfirmCycles mientras UObjects permanecen estables
	if (MemDrift > Eff.ProcessMemoryDriftThresholdMB && static_cast<float>(FMath::Abs(UObjDrift)) < Eff.EpsilonAbsolute * 10.0f)
	{
		NonUObjectDriftConfirmCounter++;
		if (NonUObjectDriftConfirmCounter == Eff.ConfirmCycles)
		{
			RaiseIncident(EPGXGCSeverity::Warning, FName("NonUObjectLeakSuspected"),
				FString::Printf(TEXT("Process memory grew %.1f MB with stable UObject count (drift: %lld) for %d consecutive cycles — possible non-UObject leak"),
					MemDrift, UObjDrift, Eff.ConfirmCycles));
		}
	}
	else
	{
		NonUObjectDriftConfirmCounter = 0;
	}
}

void UPGXGCObserverSubsystem::EvaluateClassHealth()
{
	if (!CurrentBaseline.bValid) return;

	TrackedClassReports.Reset();

	const FEffectiveConfig Eff = GetEffectiveConfig();
	const FPGXGCSnapshot* Latest = HistoryStore.GetLatestSnapshot();
	const TArray<FPGXGCSnapshot> RecentSnapshots = HistoryStore.GetRecentSnapshots(FMath::Min(8, HistoryStore.Count));
	const TArray<FPGXGCSnapshotDiff> RecentDiffs = HistoryStore.GetRecentDiffs(FMath::Min(8, HistoryStore.Count));

	TSet<FName> SeenClasses;
	for (const TWeakObjectPtr<UClass>& WeakClass : ResolvedTrackedClasses)
	{
		UClass* TrackedClass = WeakClass.Get();
		if (!IsValid(TrackedClass))
		{
			continue;
		}

		const FName ClassName = TrackedClass->GetFName();
		if (IsClassExcluded(ClassName) || SeenClasses.Contains(ClassName))
		{
			continue;
		}
		SeenClasses.Add(ClassName);

		FPGXGCClassHealthReport Report;
		Report.ClassName = ClassName;

		// EN: Lookup current count from dedicated TrackedClassCounts (falling back to TopClasses)
		// ES: Buscar conteo actual en TrackedClassCounts (fallback a TopClasses)
		if (Latest)
		{
			if (const int32* TrackedCountPtr = Latest->TrackedClassCounts.Find(ClassName))
			{
				Report.CurrentCount = *TrackedCountPtr;
			}
			else
			{
				for (const FPGXGCClassCount& Entry : Latest->TopClasses)
				{
					if (Entry.ClassName == ClassName)
					{
						Report.CurrentCount = Entry.InstanceCount;
						break;
					}
				}
			}
		}

		// EN: Get baseline count / ES: Obtener conteo baseline
		if (const int32* BaseCount = CurrentBaseline.ClassCounts.Find(ClassName))
		{
			Report.BaselineCount = *BaseCount;
		}

		// EN: Compute OverBaselineRatio / ES: Calcular ratio sobre baseline
		if (Report.BaselineCount > 0)
		{
			Report.OverBaselineRatio = static_cast<float>(Report.CurrentCount) / static_cast<float>(Report.BaselineCount);
		}
		else
		{
			Report.OverBaselineRatio = (Report.CurrentCount > 0) ? static_cast<float>(Report.CurrentCount) : 1.0f;
		}

		// EN: Track persistent PeakDeviation above baseline / ES: Rastrear desviacion pico sobre baseline
		const float CurrentDeviation = (Report.BaselineCount > 0)
			? static_cast<float>(Report.CurrentCount - Report.BaselineCount) / static_cast<float>(Report.BaselineCount)
			: static_cast<float>(Report.CurrentCount);
		float& StoredPeak = ClassPeakDeviation.FindOrAdd(ClassName);
		StoredPeak = FMath::Max(StoredPeak, FMath::Max(0.0f, CurrentDeviation));
		Report.PeakDeviation = StoredPeak;

		// EN: Compute inter-cycle GrowthSlope across retained PostGC snapshots (oldest -> newest)
		// ES: Calcular GrowthSlope inter-ciclo entre snapshots PostGC consecutivos
		TArray<int32> SampleCounts;
		SampleCounts.Reserve(RecentSnapshots.Num());
		for (int32 i = RecentSnapshots.Num() - 1; i >= 0; --i)
		{
			if (const int32* CntPtr = RecentSnapshots[i].TrackedClassCounts.Find(ClassName))
			{
				SampleCounts.Add(*CntPtr);
			}
			else
			{
				for (const FPGXGCClassCount& Entry : RecentSnapshots[i].TopClasses)
				{
					if (Entry.ClassName == ClassName)
					{
						SampleCounts.Add(Entry.InstanceCount);
						break;
					}
				}
			}
		}

		if (SampleCounts.Num() >= 2)
		{
			Report.GrowthSlope = static_cast<float>(SampleCounts.Last() - SampleCounts[0])
				/ static_cast<float>(SampleCounts.Num() - 1);
		}
		else
		{
			float SumSlope = 0.0f;
			int32 SlopeCount = 0;
			for (const FPGXGCSnapshotDiff& D : RecentDiffs)
			{
				for (const FPGXGCClassDelta& CD : D.ClassDeltas)
				{
					if (CD.ClassName == ClassName)
					{
						SumSlope += static_cast<float>(CD.DeltaCount);
						SlopeCount++;
						break;
					}
				}
			}
			if (SlopeCount > 0)
			{
				Report.GrowthSlope = SumSlope / static_cast<float>(SlopeCount);
			}
		}

		// EN: Determine bNoReturn (stayed strictly above baseline threshold without returning)
		// ES: Determinar bNoReturn (permanecio sobre baseline sin regresar)
		const int64 AllowedUpperCount = Report.BaselineCount + static_cast<int64>(FMath::CeilToInt(Eff.EpsilonAbsolute));
		bool& bReturned = ClassEverReturnedToBaseline.FindOrAdd(ClassName, true);
		if (Report.CurrentCount <= AllowedUpperCount)
		{
			bReturned = true;
			Report.bNoReturn = false;
		}
		else if (SampleCounts.Num() >= 2)
		{
			bool bAllAbove = true;
			for (int32 Cnt : SampleCounts)
			{
				if (static_cast<int64>(Cnt) <= AllowedUpperCount)
				{
					bAllAbove = false;
					break;
				}
			}
			if (bAllAbove)
			{
				bReturned = false;
			}
			Report.bNoReturn = !bReturned;
		}

		// EN: Classify health / ES: Clasificar salud
		if (Report.BaselineCount > 0)
		{
			const float RelGrowth = Report.GrowthSlope / static_cast<float>(Report.BaselineCount);
			if (RelGrowth > Eff.ThresholdLeak)
			{
				Report.HealthState = EPGXGCClassHealth::LeakSuspected;
			}
			else if (Report.OverBaselineRatio > 1.0f + Eff.ThresholdAccumulation * 10.0f || Report.bNoReturn)
			{
				Report.HealthState = EPGXGCClassHealth::PersistentOverBaseline;
			}
			else if (RelGrowth > Eff.ThresholdAccumulation)
			{
				Report.HealthState = EPGXGCClassHealth::Accumulating;
			}
		}
		else if (Report.CurrentCount > static_cast<int64>(FMath::CeilToInt(Eff.EpsilonAbsolute)))
		{
			if (Report.GrowthSlope > 1.0f)
			{
				Report.HealthState = EPGXGCClassHealth::LeakSuspected;
			}
			else if (Report.bNoReturn)
			{
				Report.HealthState = EPGXGCClassHealth::PersistentOverBaseline;
			}
			else if (Report.GrowthSlope > 0.0f)
			{
				Report.HealthState = EPGXGCClassHealth::Accumulating;
			}
		}

		TrackedClassReports.Add(Report);
	}
}

// ============================================================================
// Baseline Management
// ============================================================================

void UPGXGCObserverSubsystem::TryCaptureBaseline(const FPGXGCSnapshot& Snapshot)
{
	CurrentBaseline.bValid = true;
	CurrentBaseline.BaselineCycleID = Snapshot.CycleID;
	CurrentBaseline.Timestamp = Snapshot.Timestamp;
	CurrentBaseline.TotalUObjectCount = Snapshot.TotalUObjectCount;
	CurrentBaseline.PendingKillCount = Snapshot.PendingKillCount;
	CurrentBaseline.BaselineProcessMemoryMB = Snapshot.ProcessMemoryMB;
	CurrentBaseline.BaselineState = EPGXGCBaselineState::Valid;

	// EN: Store per-class baseline counts (preferring TrackedClassCounts) / ES: Almacenar conteos baseline por clase
	CurrentBaseline.ClassCounts.Reset();
	if (Snapshot.TrackedClassCounts.Num() > 0)
	{
		for (const auto& Pair : Snapshot.TrackedClassCounts)
		{
			CurrentBaseline.ClassCounts.Add(Pair.Key, Pair.Value);
		}
	}
	else
	{
		for (const FPGXGCClassCount& Entry : Snapshot.TopClasses)
		{
			CurrentBaseline.ClassCounts.Add(Entry.ClassName, Entry.InstanceCount);
		}
	}

	ClassPeakDeviation.Reset();
	ClassEverReturnedToBaseline.Reset();
	NonUObjectDriftConfirmCounter = 0;

#if !UE_BUILD_SHIPPING
	PGX_LOG_INFO(LogPGXMGOS, TEXT("Baseline captured at cycle %lld — UObjects: %lld, Memory: %.1f MB"),
		Snapshot.CycleID, Snapshot.TotalUObjectCount, Snapshot.ProcessMemoryMB);
#endif
}

bool UPGXGCObserverSubsystem::ValidateBaseline()
{
	if (!CurrentBaseline.bValid || CurrentBaseline.TotalUObjectCount <= 0)
	{
		if (CurrentBaseline.BaselineState == EPGXGCBaselineState::Valid)
		{
			InvalidateBaseline();
		}
		return false;
	}

	CurrentBaseline.BaselineState = EPGXGCBaselineState::Valid;
	return true;
}

void UPGXGCObserverSubsystem::InvalidateBaseline()
{
	CurrentBaseline.BaselineState = EPGXGCBaselineState::Stale;
	CurrentBaseline.bValid = false;
	WarmupCycleCounter = 0;
	NonUObjectDriftConfirmCounter = 0;

	// EN: Reset profile to Stable and clear per-class baseline tracking / ES: Resetear perfil y rastreo por clase al invalidar baseline
	CurrentProfile.CurrentState = EPGXGCProfileState::Stable;
	CurrentProfile.CyclesInState = 0;
	CurrentProfile.Confidence = 0.0f;
	ClassPeakDeviation.Reset();
	ClassEverReturnedToBaseline.Reset();
}

// ============================================================================
// Incident Management
// ============================================================================

void UPGXGCObserverSubsystem::RaiseIncident(EPGXGCSeverity Severity, FName Category, const FString& Description)
{
	const FEffectiveConfig Eff = GetEffectiveConfig();
	if (!Eff.bEnableIncidents)
	{
		return;
	}

	FPGXGCIncident Incident;
	Incident.CycleID = static_cast<int64>(NextCycleID);
	Incident.Severity = Severity;
	Incident.Category = Category;
	Incident.Description = Description;

	ActiveIncidents.Add(Incident);

	// EN: FIFO trim bounded by effective cap (works with DA, defaults, or Profile budget)
	// ES: Trim FIFO acotado por limite efectivo (funciona con DA, defaults o presupuesto de Profile)
	if (Eff.MaxIncidentHistory > 0)
	{
		const int32 Excess = ActiveIncidents.Num() - Eff.MaxIncidentHistory;
		if (Excess > 0)
		{
			ActiveIncidents.RemoveAt(0, Excess);
		}
	}

	// EN: Broadcast incident / ES: Notificar incidente
	OnIncidentRaised.Broadcast(Incident);
	OnIncidentRaisedNative.Broadcast(Incident);

	// EN: Log based on severity / ES: Registrar basado en severidad
	switch (Severity)
	{
	case EPGXGCSeverity::Critical:
		PGX_LOG_ERROR(LogPGXMGOS, TEXT("[INCIDENT:%s] %s"), *Category.ToString(), *Description);
		break;
	case EPGXGCSeverity::Warning:
		PGX_LOG_WARNING(LogPGXMGOS, TEXT("[INCIDENT:%s] %s"), *Category.ToString(), *Description);
		break;
	default:
#if !UE_BUILD_SHIPPING
		PGX_LOG_INFO(LogPGXMGOS, TEXT("[INCIDENT:%s] %s"), *Category.ToString(), *Description);
#endif
		break;
	}
}

// ============================================================================
// Public API — Control
// ============================================================================

void UPGXGCObserverSubsystem::SetMode(EPGXGCObserverMode NewMode)
{
	const FEffectiveConfig Eff = GetEffectiveConfig();
	if (NewMode == EPGXGCObserverMode::DeepTrack && DetermineExecutionMode() == EPGXExecutionMode::Shipping && !Eff.bAllowDeepTrackInShipping)
	{
		PGX_LOG_WARNING(LogPGXMGOS, TEXT("DeepTrack mode not allowed in Shipping builds"));
		return;
	}

#if !UE_BUILD_SHIPPING
	const EPGXGCObserverMode OldMode = CurrentMode;
#endif
	CurrentMode = NewMode;
	if (NewMode == EPGXGCObserverMode::Off)
	{
		bHasPendingPreSnapshot = false;
	}

#if !UE_BUILD_SHIPPING
	PGX_LOG_INFO(LogPGXMGOS, TEXT("Mode changed: %s -> %s"),
		*UEnum::GetValueAsString(OldMode), *UEnum::GetValueAsString(NewMode));
#endif
}

void UPGXGCObserverSubsystem::RequestBaselineCapture()
{
	const FPGXGCSnapshot* Latest = HistoryStore.GetLatestSnapshot();
	if (Latest)
	{
		TryCaptureBaseline(*Latest);
	}
	else
	{
		PGX_LOG_WARNING(LogPGXMGOS, TEXT("Cannot capture baseline — no snapshots in history"));
	}
}

void UPGXGCObserverSubsystem::ResetBaseline()
{
	CurrentBaseline = FPGXGCBaseline();
	CurrentProfile = FPGXGCProfile();
	ActiveIncidents.Reset();
	TrackedClassReports.Reset();
	ClassPeakDeviation.Reset();
	ClassEverReturnedToBaseline.Reset();
	WarmupCycleCounter = 0;
	NonUObjectDriftConfirmCounter = 0;
	bHasPendingPreSnapshot = false;

#if !UE_BUILD_SHIPPING
	PGX_LOG_INFO(LogPGXMGOS, TEXT("Baseline reset to Uninitialized"));
#endif
}

void UPGXGCObserverSubsystem::SetSuppressed(bool bSuppress)
{
	bIsSuppressed = bSuppress;
#if !UE_BUILD_SHIPPING
	PGX_LOG_INFO(LogPGXMGOS, TEXT("Suppression %s"), bSuppress ? TEXT("enabled") : TEXT("disabled"));
#endif
}

void UPGXGCObserverSubsystem::SetObserverConfig(UPGXGCObserverConfig* InConfig)
{
	ActiveConfig = InConfig;
	if (IsValid(ActiveConfig))
	{
		ActiveConfig->SanitizeSettings();
	}

	const FEffectiveConfig Eff = GetEffectiveConfig();
	EffectiveHistoryWindowSize = Eff.HistoryWindowSize;
	HistoryStore.ResizePreserveRecent(EffectiveHistoryWindowSize);

	RebuildClassFilters();
	RestartInterCycleTicker();

	if (CurrentMode == EPGXGCObserverMode::DeepTrack && DetermineExecutionMode() == EPGXExecutionMode::Shipping && !Eff.bAllowDeepTrackInShipping)
	{
		SetMode(EPGXGCObserverMode::Snapshot);
	}

	if (Eff.MaxIncidentHistory > 0 && ActiveIncidents.Num() > Eff.MaxIncidentHistory)
	{
		ActiveIncidents.RemoveAt(0, ActiveIncidents.Num() - Eff.MaxIncidentHistory);
	}
}

// ============================================================================
// Public API — Query
// ============================================================================

TArray<FPGXGCClassHealthReport> UPGXGCObserverSubsystem::GetTrackedClassReport() const
{
	return TrackedClassReports;
}

TArray<FPGXGCSnapshotDiff> UPGXGCObserverSubsystem::GetHistorySummary(int32 Count) const
{
	return HistoryStore.GetRecentDiffs(Count);
}

bool UPGXGCObserverSubsystem::GetLatestSnapshot(FPGXGCSnapshot& OutSnapshot) const
{
	if (const FPGXGCSnapshot* Latest = HistoryStore.GetLatestSnapshot())
	{
		OutSnapshot = *Latest;
		return true;
	}
	OutSnapshot = FPGXGCSnapshot();
	return false;
}

// ============================================================================
// Utility
// ============================================================================

UPGXGCObserverSubsystem::FEffectiveConfig UPGXGCObserverSubsystem::GetEffectiveConfig() const
{
	FEffectiveConfig Eff;
	if (IsValid(ActiveConfig))
	{
		Eff.bEnableIncidents = ActiveConfig->bEnableIncidents;
		Eff.bAllowDeepTrackInShipping = ActiveConfig->bAllowDeepTrackInShipping;
		Eff.bEnableInterCycleMonitoring = ActiveConfig->bEnableInterCycleMonitoring;
		Eff.bEnableProcessMemoryTracking = ActiveConfig->bEnableProcessMemoryTracking;

		Eff.HistoryWindowSize = FMath::Clamp(ActiveConfig->HistoryWindowSize, 1, 256);
		Eff.WarmupCycles = FMath::Clamp(ActiveConfig->WarmupCycles, 1, 128);
		Eff.ConfirmCycles = FMath::Clamp(ActiveConfig->ConfirmCycles, 1, 32);
		Eff.TopKClasses = FMath::Clamp(ActiveConfig->TopKClasses, 1, 50);
		Eff.SnapshotFrequency = FMath::Clamp(ActiveConfig->SnapshotFrequency, 1, 10);
		Eff.MaxIncidentHistory = FMath::Clamp(ActiveConfig->MaxIncidentHistory, 0, 10000);

		Eff.ThresholdAccumulation = SanitizeEffectiveFloat(ActiveConfig->ThresholdAccumulation, 0.005f, 0.001f, 0.1f);
		Eff.ThresholdLeak = FMath::Max(
			Eff.ThresholdAccumulation,
			SanitizeEffectiveFloat(ActiveConfig->ThresholdLeak, 0.01f, 0.005f, 0.5f));
		Eff.ThresholdPKRatio = SanitizeEffectiveFloat(ActiveConfig->ThresholdPKRatio, 0.1f, 0.01f, 0.5f);
		Eff.ThresholdZScoreDestruction = SanitizeEffectiveFloat(ActiveConfig->ThresholdZScoreDestruction, 2.5f, 1.0f, 10.0f);
		Eff.EpsilonAbsolute = SanitizeEffectiveFloat(ActiveConfig->EpsilonAbsolute, 5.0f, 0.0f, 100.0f);
		Eff.InterCycleCheckInterval = SanitizeEffectiveFloat(ActiveConfig->InterCycleCheckInterval, 5.0f, 0.1f, 60.0f);
		Eff.CriticalGrowthThreshold = SanitizeEffectiveFloat(ActiveConfig->CriticalGrowthThreshold, 10000.0f, 100.0f, 100000.0f);
		Eff.ProcessMemoryDriftThresholdMB = SanitizeEffectiveFloat(ActiveConfig->ProcessMemoryDriftThresholdMB, 100.0f, 10.0f, 2048.0f);
	}

	if (BudgetHistoryWindowSize > 0)
	{
		Eff.HistoryWindowSize = FMath::Clamp(FMath::Min(Eff.HistoryWindowSize, BudgetHistoryWindowSize), 1, 256);
	}
	if (BudgetMaxIncidentHistory > 0)
	{
		Eff.MaxIncidentHistory = (Eff.MaxIncidentHistory > 0)
			? FMath::Min(Eff.MaxIncidentHistory, BudgetMaxIncidentHistory)
			: BudgetMaxIncidentHistory;
	}

	return Eff;
}

EPGXExecutionMode UPGXGCObserverSubsystem::DetermineExecutionMode() const
{
#if UE_BUILD_SHIPPING
	return EPGXExecutionMode::Shipping;
#else
	if (GEngine && GEngine->GetWorldContexts().Num() > 0)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE)
			{
				return EPGXExecutionMode::PIE;
			}
		}
	}
	return EPGXExecutionMode::Standalone;
#endif
}

bool UPGXGCObserverSubsystem::IsClassExcluded(FName ClassName) const
{
	return ResolvedExcludedClasses.Contains(ClassName);
}

void UPGXGCObserverSubsystem::DiscoverConfig()
{
	// EN: Settings-first resolution with AssetRegistry fallback (deprecated)
	// ES: Resolucion Settings-first con fallback a AssetRegistry (deprecated)
	const UPGXMGOSSettings* Settings = GetDefault<UPGXMGOSSettings>();
	ActiveConfig = PGX::ResolveSingleConfig<UPGXGCObserverConfig>(Settings->ActiveConfig, TEXT("MGOS"));

	if (IsValid(ActiveConfig))
	{
		ActiveConfig->SanitizeSettings();
#if !UE_BUILD_SHIPPING
		PGX_LOG_INFO(LogPGXMGOS, TEXT("Config DA discovered: %s"), *ActiveConfig->GetName());
#endif
	}
	else
	{
#if !UE_BUILD_SHIPPING
		PGX_LOG_INFO(LogPGXMGOS, TEXT("No MGOS Config DA found — using defaults"));
#endif
	}
}

void UPGXGCObserverSubsystem::RebuildClassFilters()
{
	ResolvedTrackedClasses.Reset();
	ResolvedExcludedClasses.Reset();

	if (!IsValid(ActiveConfig))
	{
		return;
	}

	for (const TSoftClassPtr<UObject>& SoftClass : ActiveConfig->ExcludedClasses)
	{
		if (UClass* LoadedClass = SoftClass.LoadSynchronous())
		{
			ResolvedExcludedClasses.Add(LoadedClass->GetFName());
		}
	}

	TSet<FName> SeenTracked;
	for (const TSoftClassPtr<UObject>& SoftClass : ActiveConfig->TrackedClasses)
	{
		if (BudgetMaxTrackedClasses > 0 && ResolvedTrackedClasses.Num() >= BudgetMaxTrackedClasses)
		{
			break;
		}
		if (UClass* LoadedClass = SoftClass.LoadSynchronous())
		{
			const FName ClassName = LoadedClass->GetFName();
			if (!ResolvedExcludedClasses.Contains(ClassName) && !SeenTracked.Contains(ClassName))
			{
				SeenTracked.Add(ClassName);
				ResolvedTrackedClasses.Add(LoadedClass);
			}
		}
	}
}

void UPGXGCObserverSubsystem::RestartInterCycleTicker()
{
	if (InterCycleTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(InterCycleTickerHandle);
		InterCycleTickerHandle.Reset();
	}

	const FEffectiveConfig Eff = GetEffectiveConfig();
	if (ActiveConfig && ActiveConfig->bEnableInterCycleMonitoring)
	{
		LastInterCycleUObjectCount = static_cast<uint32>(FMath::Max<int32>(0, GUObjectArray.GetObjectArrayNumMinusAvailable()));
		InterCycleTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &UPGXGCObserverSubsystem::OnInterCycleCheck),
			Eff.InterCycleCheckInterval
		);
	}
}

void UPGXGCObserverSubsystem::OnStartGameInstance(UGameInstance* GameInstance)
{
	if (!IsValid(GameInstance))
	{
		return;
	}

	if (UPGXProfileSubsystem* ProfileSS = GameInstance->GetSubsystem<UPGXProfileSubsystem>())
	{
		BindToProfileSubsystem(ProfileSS);
	}
}

void UPGXGCObserverSubsystem::BindToProfileSubsystem(UPGXProfileSubsystem* ProfileSS)
{
	if (!IsValid(ProfileSS))
	{
		return;
	}

	if (BoundProfileSubsystem.IsValid() && BoundProfileSubsystem.Get() != ProfileSS)
	{
		BoundProfileSubsystem->OnProfileChangedNative.RemoveAll(this);
		BoundProfileSubsystem->OnProfileResolvedNative.RemoveAll(this);
	}

	BoundProfileSubsystem = ProfileSS;
	ProfileSS->OnProfileChangedNative.RemoveAll(this);
	ProfileSS->OnProfileResolvedNative.RemoveAll(this);
	ProfileSS->OnProfileChangedNative.AddUObject(this, &ThisClass::HandleProfileChanged);
	ProfileSS->OnProfileResolvedNative.AddUObject(this, &ThisClass::HandleProfileResolved);

	if (ProfileSS->IsProfileResolved())
	{
		ApplyProfileConstraints(ProfileSS->GetResolvedProfile());
	}
}

void UPGXGCObserverSubsystem::RegisterConsoleCommands()
{
#if !UE_BUILD_SHIPPING
	if (RegisteredCommands.Num() > 0)
	{
		return;
	}

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.status"),
		TEXT("Print MGOS status (mode, baseline, cycles, memory)"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			const FPGXGCSnapshot* Latest = HistoryStore.GetLatestSnapshot();
			PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Status ==="));
			PGX_LOG_INFO(LogPGXMGOS, TEXT("Mode: %s"), *UEnum::GetValueAsString(CurrentMode));
			PGX_LOG_INFO(LogPGXMGOS, TEXT("Baseline: %s"), *UEnum::GetValueAsString(CurrentBaseline.BaselineState));
			PGX_LOG_INFO(LogPGXMGOS, TEXT("Profile: %s (Confidence: %.2f, Cycles: %d)"),
				*UEnum::GetValueAsString(CurrentProfile.CurrentState), CurrentProfile.Confidence, CurrentProfile.CyclesInState);
			PGX_LOG_INFO(LogPGXMGOS, TEXT("Cycles: %lld"), GetCycleCount());
			PGX_LOG_INFO(LogPGXMGOS, TEXT("Incidents: %d"), ActiveIncidents.Num());
			PGX_LOG_INFO(LogPGXMGOS, TEXT("Suppressed: %s"), bIsSuppressed ? TEXT("Yes") : TEXT("No"));
			if (Latest)
			{
				PGX_LOG_INFO(LogPGXMGOS, TEXT("Last UObjects: %lld, Memory: %.1f MB"), Latest->TotalUObjectCount, Latest->ProcessMemoryMB);
			}
		}),
		ECVF_Default));

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.mode"),
		TEXT("Set MGOS mode (Off, Passive, Snapshot, DeepTrack)"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() < 1)
			{
				PGX_LOG_INFO(LogPGXMGOS, TEXT("Current mode: %s"), *UEnum::GetValueAsString(CurrentMode));
				return;
			}
			const FString& ModeStr = Args[0];
			if (ModeStr == TEXT("Off")) SetMode(EPGXGCObserverMode::Off);
			else if (ModeStr == TEXT("Passive")) SetMode(EPGXGCObserverMode::Passive);
			else if (ModeStr == TEXT("Snapshot")) SetMode(EPGXGCObserverMode::Snapshot);
			else if (ModeStr == TEXT("DeepTrack")) SetMode(EPGXGCObserverMode::DeepTrack);
			else PGX_LOG_WARNING(LogPGXMGOS, TEXT("Unknown mode: %s (use Off, Passive, Snapshot, DeepTrack)"), *ModeStr);
		}),
		ECVF_Default));

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.baseline"),
		TEXT("Print current baseline info"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Baseline ==="));
			PGX_LOG_INFO(LogPGXMGOS, TEXT("State: %s"), *UEnum::GetValueAsString(CurrentBaseline.BaselineState));
			if (CurrentBaseline.bValid)
			{
				PGX_LOG_INFO(LogPGXMGOS, TEXT("CycleID: %lld, UObjects: %lld, PK: %lld, Memory: %.1f MB"),
					CurrentBaseline.BaselineCycleID, CurrentBaseline.TotalUObjectCount,
					CurrentBaseline.PendingKillCount, CurrentBaseline.BaselineProcessMemoryMB);
				PGX_LOG_INFO(LogPGXMGOS, TEXT("Tracked classes: %d"), CurrentBaseline.ClassCounts.Num());
			}
		}),
		ECVF_Default));

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.baseline.capture"),
		TEXT("Force baseline capture from latest snapshot"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			RequestBaselineCapture();
		}),
		ECVF_Default));

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.baseline.reset"),
		TEXT("Reset baseline to uninitialized"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			ResetBaseline();
		}),
		ECVF_Default));

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.incidents"),
		TEXT("Print all active incidents"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Incidents (%d) ==="), ActiveIncidents.Num());
			for (const FPGXGCIncident& Inc : ActiveIncidents)
			{
				PGX_LOG_INFO(LogPGXMGOS, TEXT("[Cycle %lld] %s (%s): %s"),
					Inc.CycleID, *Inc.Category.ToString(),
					*UEnum::GetValueAsString(Inc.Severity), *Inc.Description);
			}
		}),
		ECVF_Default));

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.history"),
		TEXT("Print recent GC cycle history"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			TArray<FPGXGCSnapshotDiff> Recent = HistoryStore.GetRecentDiffs(10);
			PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS History (last %d cycles) ==="), Recent.Num());
			for (const FPGXGCSnapshotDiff& D : Recent)
			{
				PGX_LOG_INFO(LogPGXMGOS, TEXT("Cycle %lld: Duration=%.3fms Delta=%lld PK=%lld Mem=%.1fMB"),
					D.CycleID, D.DurationSeconds * 1000.0, D.DeltaTotalUObject, D.DeltaPendingKill, D.ProcessMemoryDeltaMB);
			}
			PGX_LOG_INFO(LogPGXMGOS, TEXT("Avg Duration: %.3fms, Avg Delta: %.1f, Avg PK: %.1f"),
				HistoryStore.MovingAvgDuration * 1000.0, HistoryStore.MovingAvgDelta, HistoryStore.MovingAvgPendingKill);
		}),
		ECVF_Default));

	RegisteredCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pgx.mgos.export"),
		TEXT("Export MGOS data to log (for external analysis)"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Export ==="));
			PGX_LOG_INFO(LogPGXMGOS, TEXT("CycleID,Duration,DeltaUObj,DeltaPK,MemDeltaMB"));
			TArray<FPGXGCSnapshotDiff> All = HistoryStore.GetRecentDiffs(HistoryStore.Count);
			for (const FPGXGCSnapshotDiff& D : All)
			{
				PGX_LOG_INFO(LogPGXMGOS, TEXT("%lld,%.6f,%lld,%lld,%.2f"),
					D.CycleID, D.DurationSeconds, D.DeltaTotalUObject, D.DeltaPendingKill, D.ProcessMemoryDeltaMB);
			}
		}),
		ECVF_Default));
#endif
}

void UPGXGCObserverSubsystem::UnregisterConsoleCommands()
{
#if !UE_BUILD_SHIPPING
	for (IConsoleCommand* Cmd : RegisteredCommands)
	{
		if (Cmd)
		{
			IConsoleManager::Get().UnregisterConsoleObject(static_cast<IConsoleObject*>(Cmd));
		}
	}
	RegisteredCommands.Reset();
#endif
}

// ============================================================================
// Profile Integration
// ============================================================================

void UPGXGCObserverSubsystem::ApplyProfileConstraints(const FPGXResolvedProfile& /*Profile*/)
{
	UPGXProfileSubsystem* ProfileSS = BoundProfileSubsystem.IsValid()
		? BoundProfileSubsystem.Get()
		: UPGXProfileSubsystem::GetCachedInstance();

	BudgetHistoryWindowSize = 0;
	BudgetMaxTrackedClasses = 0;
	BudgetMaxIncidentHistory = 0;

	if (IsValid(ProfileSS))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const FPGXMGOSPlatformBudgets& B = PlatformCfg->MGOSBudgets;
			BudgetHistoryWindowSize = FMath::Max(0, B.HistoryWindowSize);
			BudgetMaxTrackedClasses = FMath::Max(0, B.MaxTrackedClasses);
			BudgetMaxIncidentHistory = FMath::Max(0, B.MaxIncidentHistory);
		}
	}

	const FEffectiveConfig Eff = GetEffectiveConfig();
	EffectiveHistoryWindowSize = Eff.HistoryWindowSize;
	HistoryStore.ResizePreserveRecent(EffectiveHistoryWindowSize);

	RebuildClassFilters();

	if (Eff.MaxIncidentHistory > 0 && ActiveIncidents.Num() > Eff.MaxIncidentHistory)
	{
		ActiveIncidents.RemoveAt(0, ActiveIncidents.Num() - Eff.MaxIncidentHistory);
	}

#if !UE_BUILD_SHIPPING
	PGX_LOG_INFO(LogPGXMGOS, TEXT("[GCObserverSubsystem] Applied profile constraints — HistoryWindow=%d (Effective=%d), MaxTracked=%d, MaxIncidents=%d"),
		BudgetHistoryWindowSize, EffectiveHistoryWindowSize, BudgetMaxTrackedClasses, Eff.MaxIncidentHistory);
#endif
}

void UPGXGCObserverSubsystem::HandleProfileChanged(const FPGXResolvedProfile& /*OldProfile*/, const FPGXResolvedProfile& NewProfile)
{
	ApplyProfileConstraints(NewProfile);
}

void UPGXGCObserverSubsystem::HandleProfileResolved(const FPGXResolvedProfile& Profile)
{
	ApplyProfileConstraints(Profile);
}

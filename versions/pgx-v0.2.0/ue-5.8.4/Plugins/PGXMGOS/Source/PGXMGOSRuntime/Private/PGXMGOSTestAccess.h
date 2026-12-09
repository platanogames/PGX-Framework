// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXGCObserverSubsystem.h"

struct FPGXMGOSStateSnapshot
{
	EPGXGCObserverMode CurrentMode = EPGXGCObserverMode::Passive;
	bool bIsSuppressed = false;
	FPGXGCBaseline CurrentBaseline;
	FPGXGCProfile CurrentProfile;
	TArray<FPGXGCIncident> ActiveIncidents;
	TArray<FPGXGCClassHealthReport> TrackedClassReports;
	FPGXGCHistoryStore HistoryStore;
	FPGXGCSnapshot PreSnapshot;
	FPGXGCSnapshot LastFullSnapshot;
	bool bHasPendingPreSnapshot = false;
	bool bHasLastFullSnapshot = false;
	int32 WarmupCycleCounter = 0;
	int32 NonUObjectDriftConfirmCounter = 0;
	TObjectPtr<UPGXGCObserverConfig> ActiveConfig = nullptr;
	int32 BudgetHistoryWindowSize = 0;
	int32 BudgetMaxTrackedClasses = 0;
	int32 BudgetMaxIncidentHistory = 0;
	int32 EffectiveHistoryWindowSize = 64;
	TMap<FName, float> ClassPeakDeviation;
	TMap<FName, bool> ClassEverReturnedToBaseline;
	uint64 NextCycleID = 1;
	uint32 CycleModCounter = 0;
};

struct FPGXMGOSTestAccess
{
	static FPGXMGOSStateSnapshot CaptureState(const UPGXGCObserverSubsystem* Sub)
	{
		FPGXMGOSStateSnapshot Out;
		if (!IsValid(Sub)) return Out;

		Out.CurrentMode = Sub->CurrentMode;
		Out.bIsSuppressed = Sub->bIsSuppressed;
		Out.CurrentBaseline = Sub->CurrentBaseline;
		Out.CurrentProfile = Sub->CurrentProfile;
		Out.ActiveIncidents = Sub->ActiveIncidents;
		Out.TrackedClassReports = Sub->TrackedClassReports;
		Out.HistoryStore = Sub->HistoryStore;
		Out.PreSnapshot = Sub->PreSnapshot;
		Out.LastFullSnapshot = Sub->LastFullSnapshot;
		Out.bHasPendingPreSnapshot = Sub->bHasPendingPreSnapshot;
		Out.bHasLastFullSnapshot = Sub->bHasLastFullSnapshot;
		Out.WarmupCycleCounter = Sub->WarmupCycleCounter;
		Out.NonUObjectDriftConfirmCounter = Sub->NonUObjectDriftConfirmCounter;
		Out.ActiveConfig = Sub->ActiveConfig;
		Out.BudgetHistoryWindowSize = Sub->BudgetHistoryWindowSize;
		Out.BudgetMaxTrackedClasses = Sub->BudgetMaxTrackedClasses;
		Out.BudgetMaxIncidentHistory = Sub->BudgetMaxIncidentHistory;
		Out.EffectiveHistoryWindowSize = Sub->EffectiveHistoryWindowSize;
		Out.ClassPeakDeviation = Sub->ClassPeakDeviation;
		Out.ClassEverReturnedToBaseline = Sub->ClassEverReturnedToBaseline;
		Out.NextCycleID = Sub->NextCycleID;
		Out.CycleModCounter = Sub->CycleModCounter;
		return Out;
	}

	static void RestoreState(UPGXGCObserverSubsystem* Sub, const FPGXMGOSStateSnapshot& Saved)
	{
		if (!IsValid(Sub)) return;

		Sub->CurrentMode = Saved.CurrentMode;
		Sub->bIsSuppressed = Saved.bIsSuppressed;
		Sub->CurrentBaseline = Saved.CurrentBaseline;
		Sub->CurrentProfile = Saved.CurrentProfile;
		Sub->ActiveIncidents = Saved.ActiveIncidents;
		Sub->TrackedClassReports = Saved.TrackedClassReports;
		Sub->HistoryStore = Saved.HistoryStore;
		Sub->PreSnapshot = Saved.PreSnapshot;
		Sub->LastFullSnapshot = Saved.LastFullSnapshot;
		Sub->bHasPendingPreSnapshot = Saved.bHasPendingPreSnapshot;
		Sub->bHasLastFullSnapshot = Saved.bHasLastFullSnapshot;
		Sub->WarmupCycleCounter = Saved.WarmupCycleCounter;
		Sub->NonUObjectDriftConfirmCounter = Saved.NonUObjectDriftConfirmCounter;
		Sub->ActiveConfig = Saved.ActiveConfig;
		Sub->BudgetHistoryWindowSize = Saved.BudgetHistoryWindowSize;
		Sub->BudgetMaxTrackedClasses = Saved.BudgetMaxTrackedClasses;
		Sub->BudgetMaxIncidentHistory = Saved.BudgetMaxIncidentHistory;
		Sub->EffectiveHistoryWindowSize = Saved.EffectiveHistoryWindowSize;
		Sub->ClassPeakDeviation = Saved.ClassPeakDeviation;
		Sub->ClassEverReturnedToBaseline = Saved.ClassEverReturnedToBaseline;
		Sub->NextCycleID = Saved.NextCycleID;
		Sub->CycleModCounter = Saved.CycleModCounter;

		Sub->RebuildClassFilters();
		Sub->RestartInterCycleTicker();
	}

	static void TriggerPreGC(UPGXGCObserverSubsystem* Sub)
	{
		if (IsValid(Sub)) Sub->OnPreGarbageCollect();
	}

	static void TriggerPostGC(UPGXGCObserverSubsystem* Sub)
	{
		if (IsValid(Sub)) Sub->OnPostGarbageCollect();
	}

	static void TriggerWorldCleanup(UPGXGCObserverSubsystem* Sub, UWorld* World, bool bSessionEnded)
	{
		if (IsValid(Sub)) Sub->OnWorldCleanup(World, bSessionEnded, true);
	}

	static void TriggerPreLoadMap(UPGXGCObserverSubsystem* Sub, const FString& MapName)
	{
		if (IsValid(Sub)) Sub->OnPreLoadMap(MapName);
	}

	static void PushSnapshotDiff(UPGXGCObserverSubsystem* Sub, const FPGXGCSnapshot& Snapshot, const FPGXGCSnapshotDiff& Diff)
	{
		if (IsValid(Sub)) Sub->HistoryStore.Push(Snapshot, Diff);
	}

	static const FPGXGCHistoryStore& GetHistoryStore(const UPGXGCObserverSubsystem* Sub)
	{
		return Sub->HistoryStore;
	}

	static void SetBaselineDirect(UPGXGCObserverSubsystem* Sub, const FPGXGCBaseline& Baseline)
	{
		if (IsValid(Sub)) Sub->CurrentBaseline = Baseline;
	}

	static void SetTrackedClassesDirect(UPGXGCObserverSubsystem* Sub, const TArray<TWeakObjectPtr<UClass>>& Classes)
	{
		if (IsValid(Sub)) Sub->ResolvedTrackedClasses = Classes;
	}

	static const TArray<TWeakObjectPtr<UClass>>& GetTrackedClasses(const UPGXGCObserverSubsystem* Sub)
	{
		return Sub->ResolvedTrackedClasses;
	}

	static int32 GetWarmupCounter(const UPGXGCObserverSubsystem* Sub)
	{
		return Sub ? Sub->WarmupCycleCounter : 0;
	}

	static void SetBudgetsDirect(UPGXGCObserverSubsystem* Sub, int32 HistoryWindow, int32 MaxTracked, int32 MaxIncidents)
	{
		if (!IsValid(Sub)) return;
		Sub->BudgetHistoryWindowSize = FMath::Max(0, HistoryWindow);
		Sub->BudgetMaxTrackedClasses = FMath::Max(0, MaxTracked);
		Sub->BudgetMaxIncidentHistory = FMath::Max(0, MaxIncidents);
		const UPGXGCObserverSubsystem::FEffectiveConfig Eff = Sub->GetEffectiveConfig();
		Sub->EffectiveHistoryWindowSize = Eff.HistoryWindowSize;
		Sub->HistoryStore.ResizePreserveRecent(Sub->EffectiveHistoryWindowSize);
		Sub->RebuildClassFilters();
		if (Eff.MaxIncidentHistory > 0 && Sub->ActiveIncidents.Num() > Eff.MaxIncidentHistory)
		{
			Sub->ActiveIncidents.RemoveAt(0, Sub->ActiveIncidents.Num() - Eff.MaxIncidentHistory);
		}
	}

	static UPGXGCObserverSubsystem::FEffectiveConfig GetEffectiveConfig(const UPGXGCObserverSubsystem* Sub)
	{
		return Sub ? Sub->GetEffectiveConfig() : UPGXGCObserverSubsystem::FEffectiveConfig();
	}

	static bool TestBurstClean(const UPGXGCObserverSubsystem* Sub, const FPGXGCSnapshotDiff& Diff,
		int32 PriorCount, double PriorAvg, double PriorStdDev)
	{
		return Sub ? Sub->DetectBurstClean(Diff, PriorCount, PriorAvg, PriorStdDev) : false;
	}

	static EPGXGCProfileState TriggerClassifyState(UPGXGCObserverSubsystem* Sub, const FPGXGCSnapshot& Snapshot,
		const FPGXGCSnapshotDiff& Diff, int32 PriorCount, double PriorAvg, double PriorStdDev)
	{
		return Sub ? Sub->ClassifyState(Snapshot, Diff, PriorCount, PriorAvg, PriorStdDev) : EPGXGCProfileState::Stable;
	}

	static void TriggerEvaluateProfile(UPGXGCObserverSubsystem* Sub, const FPGXGCSnapshot& Snapshot,
		const FPGXGCSnapshotDiff& Diff, int32 PriorCount, double PriorAvg, double PriorStdDev)
	{
		if (IsValid(Sub)) Sub->EvaluateProfile(Snapshot, Diff, PriorCount, PriorAvg, PriorStdDev);
	}

	static void TriggerEvaluateClassHealth(UPGXGCObserverSubsystem* Sub)
	{
		if (IsValid(Sub)) Sub->EvaluateClassHealth();
	}

	static bool TriggerValidateBaseline(UPGXGCObserverSubsystem* Sub)
	{
		return IsValid(Sub) ? Sub->ValidateBaseline() : false;
	}

	static void TriggerCheckNonUObjectLeak(UPGXGCObserverSubsystem* Sub, const FPGXGCSnapshot& Snapshot)
	{
		if (IsValid(Sub)) Sub->CheckNonUObjectLeak(Snapshot);
	}

	static FPGXGCSnapshot TriggerCaptureSnapshot(UPGXGCObserverSubsystem* Sub, EPGXGCPhase Phase)
	{
		return IsValid(Sub) ? Sub->CaptureSnapshot(Phase) : FPGXGCSnapshot();
	}

	static void TriggerStartGameInstance(UPGXGCObserverSubsystem* Sub, UGameInstance* GI)
	{
		if (IsValid(Sub)) Sub->OnStartGameInstance(GI);
	}

	static UPGXProfileSubsystem* GetBoundProfile(const UPGXGCObserverSubsystem* Sub)
	{
		return IsValid(Sub) ? Sub->BoundProfileSubsystem.Get() : nullptr;
	}

	static void RaiseTestIncident(UPGXGCObserverSubsystem* Sub, EPGXGCSeverity Sev, FName Cat, const FString& Desc)
	{
		if (IsValid(Sub)) Sub->RaiseIncident(Sev, Cat, Desc);
	}
};

struct FScopedMGOSStateGuard
{
	explicit FScopedMGOSStateGuard(UPGXGCObserverSubsystem* InSub)
		: Sub(InSub)
		, SavedState(FPGXMGOSTestAccess::CaptureState(InSub))
	{
	}

	~FScopedMGOSStateGuard()
	{
		if (Sub.IsValid())
		{
			FPGXMGOSTestAccess::RestoreState(Sub.Get(), SavedState);
		}
	}

	TWeakObjectPtr<UPGXGCObserverSubsystem> Sub;
	FPGXMGOSStateSnapshot SavedState;
};

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "PGXGCObserverConfig.h"
#include "PGXGCObserverSubsystem.h"
#include "PGXMGOSBlueprintLibrary.h"
#include "PGXMGOSTestAccess.h"
#include "PGXMGOSTypes.h"
#include "Tags/PGXMGOSTags.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

#include <limits>

namespace
{
	FPGXGCSnapshot MakeSyntheticSnapshot(int64 CycleID, int64 TotalUObj, int64 RootSet = 10, int64 PendingKill = 0)
	{
		FPGXGCSnapshot Snap;
		Snap.CycleID = CycleID;
		Snap.Timestamp = static_cast<double>(CycleID);
		Snap.Phase = EPGXGCPhase::PostGC;
		Snap.TotalUObjectCount = TotalUObj;
		Snap.RootSetEstimate = RootSet;
		Snap.PendingKillCount = PendingKill;
		return Snap;
	}

	FPGXGCSnapshotDiff MakeSyntheticDiff(int64 CycleID, int64 DeltaTotal, int64 DeltaRoot = 0, int64 DeltaPK = 0)
	{
		FPGXGCSnapshotDiff Diff;
		Diff.CycleID = CycleID;
		Diff.DurationSeconds = 0.001;
		Diff.DeltaTotalUObject = DeltaTotal;
		Diff.DeltaRootSet = DeltaRoot;
		Diff.DeltaPendingKill = DeltaPK;
		return Diff;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXMGOSHistoryStoreBoundsTest,
	"PGX.MGOS.Stabilization.HistoryStoreBoundsAndResize",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXMGOSHistoryStoreBoundsTest::RunTest(const FString& /*Parameters*/)
{
	FPGXGCHistoryStore Store;
	Store.Init(0);
	TestTrue(TEXT("Init(0) clamps MaxCycles >= 1"), Store.MaxCycles >= 1);

	Store.Push(MakeSyntheticSnapshot(1, 100), MakeSyntheticDiff(1, 5));
	TestEqual(TEXT("Push works cleanly after Init(0)"), Store.Count, 1);

	TestEqual(TEXT("GetRecentDiffs(-5) returns empty"), Store.GetRecentDiffs(-5).Num(), 0);
	TestEqual(TEXT("GetRecentDiffs(0) returns empty"), Store.GetRecentDiffs(0).Num(), 0);
	TestEqual(TEXT("GetRecentSnapshots(-3) returns empty"), Store.GetRecentSnapshots(-3).Num(), 0);

	Store.Init(8);
	for (int64 i = 1; i <= 6; ++i)
	{
		Store.Push(MakeSyntheticSnapshot(i, 100 + i), MakeSyntheticDiff(i, i));
	}
	TestEqual(TEXT("Store has 6 entries before shrink"), Store.Count, 6);

	Store.ResizePreserveRecent(3);
	TestEqual(TEXT("Shrink sets MaxCycles = 3"), Store.MaxCycles, 3);
	TestEqual(TEXT("Shrink keeps 3 most recent entries"), Store.Count, 3);

	const TArray<FPGXGCSnapshotDiff> RecentAfterShrink = Store.GetRecentDiffs(5);
	TestEqual(TEXT("GetRecentDiffs returns 3 entries"), RecentAfterShrink.Num(), 3);
	if (RecentAfterShrink.Num() == 3)
	{
		TestEqual(TEXT("Most recent cycle is 6"), RecentAfterShrink[0].CycleID, static_cast<int64>(6));
		TestEqual(TEXT("Second recent cycle is 5"), RecentAfterShrink[1].CycleID, static_cast<int64>(5));
		TestEqual(TEXT("Third recent cycle is 4"), RecentAfterShrink[2].CycleID, static_cast<int64>(4));
	}

	Store.ResizePreserveRecent(6);
	TestEqual(TEXT("Grow sets MaxCycles = 6"), Store.MaxCycles, 6);
	TestEqual(TEXT("Grow preserves Count = 3"), Store.Count, 3);
	const FPGXGCSnapshot* Latest = Store.GetLatestSnapshot();
	TestNotNull(TEXT("Latest snapshot remains accessible after resize"), Latest);
	if (Latest)
	{
		TestEqual(TEXT("Latest snapshot CycleID preserved"), Latest->CycleID, static_cast<int64>(6));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXMGOSConfigSanitizationTest,
	"PGX.MGOS.Stabilization.ConfigSanitizationNaNAndZeroConfirm",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXMGOSConfigSanitizationTest::RunTest(const FString& /*Parameters*/)
{
	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!TestNotNull(TEXT("UPGXGCObserverSubsystem available"), Sub))
	{
		return false;
	}
	FScopedMGOSStateGuard StateGuard(Sub);

	UPGXGCObserverConfig* BadCfg = NewObject<UPGXGCObserverConfig>(
		GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Transient UPGXGCObserverConfig created"), BadCfg))
	{
		return false;
	}

	BadCfg->bEnableIncidents = false;
	BadCfg->ConfirmCycles = 0;
	BadCfg->WarmupCycles = -4;
	BadCfg->HistoryWindowSize = 0;
	BadCfg->SnapshotFrequency = 0;
	BadCfg->ThresholdAccumulation = std::numeric_limits<float>::quiet_NaN();
	BadCfg->ThresholdLeak = std::numeric_limits<float>::infinity();
	BadCfg->ThresholdPKRatio = -2.0f;
	BadCfg->InterCycleCheckInterval = -10.0f;
	BadCfg->EpsilonAbsolute = std::numeric_limits<float>::quiet_NaN();

	Sub->SetObserverConfig(BadCfg);
	const auto Eff = FPGXMGOSTestAccess::GetEffectiveConfig(Sub);
	TestTrue(TEXT("ConfirmCycles sanitized >= 1"), Eff.ConfirmCycles >= 1);
	TestTrue(TEXT("WarmupCycles sanitized >= 1"), Eff.WarmupCycles >= 1);
	TestTrue(TEXT("HistoryWindowSize sanitized >= 1"), Eff.HistoryWindowSize >= 1);
	TestTrue(TEXT("SnapshotFrequency sanitized >= 1"), Eff.SnapshotFrequency >= 1);
	TestTrue(TEXT("ThresholdAccumulation finite"), FMath::IsFinite(Eff.ThresholdAccumulation));
	TestTrue(TEXT("ThresholdLeak finite and >= Accumulation"), FMath::IsFinite(Eff.ThresholdLeak) && Eff.ThresholdLeak >= Eff.ThresholdAccumulation);
	TestTrue(TEXT("ThresholdPKRatio bounded >= 0.01"), Eff.ThresholdPKRatio >= 0.01f);
	TestTrue(TEXT("EpsilonAbsolute finite"), FMath::IsFinite(Eff.EpsilonAbsolute));
	TestTrue(TEXT("InterCycleCheckInterval finite and > 0"), FMath::IsFinite(Eff.InterCycleCheckInterval) && Eff.InterCycleCheckInterval > 0.0f);

	FPGXGCBaseline ValidBase;
	ValidBase.bValid = true;
	ValidBase.BaselineState = EPGXGCBaselineState::Valid;
	ValidBase.TotalUObjectCount = 1000;
	FPGXMGOSTestAccess::SetBaselineDirect(Sub, ValidBase);

	FPGXMGOSTestAccess::TriggerEvaluateProfile(
		Sub, MakeSyntheticSnapshot(1, 2000), MakeSyntheticDiff(1, 1000), 0, 0.0, 0.0);
	const FPGXGCProfile Profile = Sub->GetCurrentProfile();
	TestTrue(TEXT("Profile confidence stays finite even after zero ConfirmCycles config"),
		FMath::IsFinite(Profile.Confidence) && Profile.Confidence >= 0.0f && Profile.Confidence <= 1.0f);

	// Verify ActiveConfig == nullptr still enforces default cap on ActiveIncidents
	Sub->SetObserverConfig(nullptr);
	Sub->ResetBaseline();
	for (int32 i = 0; i < 270; ++i)
	{
		FPGXMGOSTestAccess::RaiseTestIncident(Sub, EPGXGCSeverity::Info, FName("TestCap"), TEXT("Cap probe"));
	}
	TestTrue(TEXT("Incidents capped safely without ActiveConfig"), Sub->GetCurrentIncidents().Num() <= 256);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXMGOSBaselineRecoveryTest,
	"PGX.MGOS.Stabilization.BaselineWarmupRecoveryAndReset",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXMGOSBaselineRecoveryTest::RunTest(const FString& /*Parameters*/)
{
	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!TestNotNull(TEXT("UPGXGCObserverSubsystem available"), Sub))
	{
		return false;
	}
	FScopedMGOSStateGuard StateGuard(Sub);

	UPGXGCObserverConfig* Cfg = NewObject<UPGXGCObserverConfig>(
		GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
	Cfg->HistoryWindowSize = 4; // smaller than WarmupCycles!
	Cfg->WarmupCycles = 6;
	Cfg->bEnableIncidents = false;

	Sub->SetObserverConfig(Cfg);
	Sub->SetMode(EPGXGCObserverMode::Passive);
	Sub->ResetBaseline();
	TestEqual(TEXT("Initial state is Uninitialized"), Sub->GetBaselineState(), EPGXGCBaselineState::Uninitialized);

	for (int32 i = 0; i < 5; ++i)
	{
		FPGXMGOSTestAccess::TriggerPreGC(Sub);
		FPGXMGOSTestAccess::TriggerPostGC(Sub);
		TestEqual(TEXT("Remains in Warmup before 6th cycle"), Sub->GetBaselineState(), EPGXGCBaselineState::Warmup);
	}

	// 6th cycle must succeed even though HistoryStore capacity is 4
	FPGXMGOSTestAccess::TriggerPreGC(Sub);
	FPGXMGOSTestAccess::TriggerPostGC(Sub);
	TestEqual(TEXT("Transitions to Valid on 6th cycle even when WarmupCycles > HistoryWindowSize"),
		Sub->GetBaselineState(), EPGXGCBaselineState::Valid);
	TestTrue(TEXT("ValidateBaseline confirms Valid baseline"), FPGXMGOSTestAccess::TriggerValidateBaseline(Sub));

	// Map transition marks Stale
	FPGXMGOSTestAccess::TriggerPreLoadMap(Sub, TEXT("/Game/Test/NextMap"));
	TestEqual(TEXT("PreLoadMap transitions Valid baseline to Stale"), Sub->GetBaselineState(), EPGXGCBaselineState::Stale);
	TestEqual(TEXT("Warmup counter resets on InvalidateBaseline"), FPGXMGOSTestAccess::GetWarmupCounter(Sub), 0);

	// Stale automatically recovers through Warmup -> Valid
	for (int32 i = 0; i < 6; ++i)
	{
		FPGXMGOSTestAccess::TriggerPreGC(Sub);
		FPGXMGOSTestAccess::TriggerPostGC(Sub);
	}
	TestEqual(TEXT("Stale baseline automatically recovers after WarmupCycles"), Sub->GetBaselineState(), EPGXGCBaselineState::Valid);

	Sub->ResetBaseline();
	TestEqual(TEXT("ResetBaseline transitions to Uninitialized"), Sub->GetBaselineState(), EPGXGCBaselineState::Uninitialized);
	TestFalse(TEXT("ValidateBaseline returns false on Uninitialized"), FPGXMGOSTestAccess::TriggerValidateBaseline(Sub));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXMGOSUnpairedPostGCTest,
	"PGX.MGOS.Stabilization.UnpairedPostGCAndOffModeSafety",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXMGOSUnpairedPostGCTest::RunTest(const FString& /*Parameters*/)
{
	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!TestNotNull(TEXT("UPGXGCObserverSubsystem available"), Sub))
	{
		return false;
	}
	FScopedMGOSStateGuard StateGuard(Sub);

	Sub->ResetBaseline();
	Sub->SetMode(EPGXGCObserverMode::Passive);

	const int64 CyclesBefore = Sub->GetCycleCount();
	const int32 HistoryBefore = FPGXMGOSTestAccess::GetHistoryStore(Sub).Count;

	// PostGC without PreGC must be ignored safely (no bogus CycleStartTime == 0.0 duration)
	FPGXMGOSTestAccess::TriggerPostGC(Sub);
	TestEqual(TEXT("Unpaired PostGC does not advance cycle count"), Sub->GetCycleCount(), CyclesBefore);
	TestEqual(TEXT("Unpaired PostGC does not push bogus diff"), FPGXMGOSTestAccess::GetHistoryStore(Sub).Count, HistoryBefore);

	// Switching Off mid-cycle clears pending PreSnapshot so a later PostGC after re-enable is rejected
	FPGXMGOSTestAccess::TriggerPreGC(Sub);
	Sub->SetMode(EPGXGCObserverMode::Off);
	Sub->SetMode(EPGXGCObserverMode::Passive);
	FPGXMGOSTestAccess::TriggerPostGC(Sub);
	TestEqual(TEXT("Mid-cycle Off->Passive transition discards stale PreSnapshot"), Sub->GetCycleCount(), CyclesBefore);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXMGOSBurstCleanAndRootPKTest,
	"PGX.MGOS.Stabilization.BurstCleanPrePushAndRootSetPKDetection",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXMGOSBurstCleanAndRootPKTest::RunTest(const FString& /*Parameters*/)
{
	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!TestNotNull(TEXT("UPGXGCObserverSubsystem available"), Sub))
	{
		return false;
	}
	FScopedMGOSStateGuard StateGuard(Sub);

	UPGXGCObserverConfig* Cfg = NewObject<UPGXGCObserverConfig>(
		GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
	Cfg->HistoryWindowSize = 16;
	Cfg->bEnableIncidents = false;
	Cfg->ThresholdZScoreDestruction = 2.5f;
	Cfg->EpsilonAbsolute = 5.0f;
	Sub->SetObserverConfig(Cfg);
	Sub->SetMode(EPGXGCObserverMode::DeepTrack);
	Sub->SetSuppressed(false);

	// 1) BurstClean must trigger even when prior MovingAvgDelta >= 0
	const FPGXGCSnapshotDiff BurstDiff = MakeSyntheticDiff(4, -500);
	TestTrue(TEXT("DetectBurstClean triggers with positive prior MovingAvgDelta"),
		FPGXMGOSTestAccess::TestBurstClean(Sub, BurstDiff, 3, 10.0, 2.0));

	// 2) Live RootSetEstimate + PendingKillCount capture verification
	const FPGXGCSnapshot BeforeSnap = FPGXMGOSTestAccess::TriggerCaptureSnapshot(Sub, EPGXGCPhase::PreGC);

	UPGXGCObserverConfig* RootObj = NewObject<UPGXGCObserverConfig>(
		GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
	UPGXGCObserverConfig* GarbageObj = NewObject<UPGXGCObserverConfig>(
		GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
	if (IsValid(RootObj))
	{
		RootObj->AddToRoot();
	}
	if (IsValid(GarbageObj))
	{
		GarbageObj->MarkAsGarbage();
	}

	const FPGXGCSnapshot AfterSnap = FPGXMGOSTestAccess::TriggerCaptureSnapshot(Sub, EPGXGCPhase::PreGC);
	TestTrue(TEXT("RootSetEstimate increments when AddToRoot object is present"),
		AfterSnap.RootSetEstimate >= BeforeSnap.RootSetEstimate + 1);
	TestTrue(TEXT("PendingKillCount captures objects marked Garbage"),
		AfterSnap.PendingKillCount >= BeforeSnap.PendingKillCount + 1);

	if (IsValid(RootObj))
	{
		RootObj->RemoveFromRoot();
	}
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);

	// 3) RootExpansion classification
	FPGXGCBaseline ValidBase;
	ValidBase.bValid = true;
	ValidBase.BaselineState = EPGXGCBaselineState::Valid;
	ValidBase.TotalUObjectCount = 1000;
	FPGXMGOSTestAccess::SetBaselineDirect(Sub, ValidBase);

	const EPGXGCProfileState RootState = FPGXMGOSTestAccess::TriggerClassifyState(
		Sub, MakeSyntheticSnapshot(5, 1050, 20, 0), MakeSyntheticDiff(5, 50, 5, 0), 3, 0.0, 1.0);
	TestEqual(TEXT("ClassifyState identifies RootExpansion"), RootState, EPGXGCProfileState::RootExpansion);

	// 4) PendingKillSaturation classification
	const EPGXGCProfileState PKState = FPGXMGOSTestAccess::TriggerClassifyState(
		Sub, MakeSyntheticSnapshot(6, 100, 10, 30), MakeSyntheticDiff(6, 0, 0, 25), 3, 0.0, 1.0);
	TestEqual(TEXT("ClassifyState identifies PendingKillSaturation"), PKState, EPGXGCProfileState::PendingKillSaturation);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXMGOSClassHealthAndIncidentsTest,
	"PGX.MGOS.Stabilization.ClassHealthTrackingDedupAndNoReturn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXMGOSClassHealthAndIncidentsTest::RunTest(const FString& /*Parameters*/)
{
	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!TestNotNull(TEXT("UPGXGCObserverSubsystem available"), Sub))
	{
		return false;
	}
	FScopedMGOSStateGuard StateGuard(Sub);

	UPGXGCObserverConfig* Cfg = NewObject<UPGXGCObserverConfig>(
		GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
	Cfg->TrackedClasses.Add(TSoftClassPtr<UObject>(UPGXGCObserverConfig::StaticClass()));
	Cfg->TrackedClasses.Add(TSoftClassPtr<UObject>(UPGXGCObserverConfig::StaticClass())); // duplicate
	Cfg->TrackedClasses.Add(TSoftClassPtr<UObject>(UPGXMGOSBlueprintLibrary::StaticClass()));
	Cfg->ExcludedClasses.Add(TSoftClassPtr<UObject>(UPGXMGOSBlueprintLibrary::StaticClass()));
	Cfg->HistoryWindowSize = 8;
	Cfg->EpsilonAbsolute = 2.0f;
	Cfg->ThresholdAccumulation = 0.005f;
	Cfg->ThresholdLeak = 0.01f;

	Sub->SetObserverConfig(Cfg);
	Sub->SetMode(EPGXGCObserverMode::Snapshot);

	const auto& Tracked = FPGXMGOSTestAccess::GetTrackedClasses(Sub);
	TestEqual(TEXT("Duplicate and excluded TrackedClasses filtered cleanly"), Tracked.Num(), 1);

	const FName TargetClassName = UPGXGCObserverConfig::StaticClass()->GetFName();
	FPGXGCBaseline ValidBase;
	ValidBase.bValid = true;
	ValidBase.BaselineState = EPGXGCBaselineState::Valid;
	ValidBase.TotalUObjectCount = 100;
	ValidBase.ClassCounts.Add(TargetClassName, 10);
	FPGXMGOSTestAccess::SetBaselineDirect(Sub, ValidBase);

	// Push 4 steadily growing snapshots (15 -> 20 -> 25 -> 30) with intra-GC diff == 0
	for (int32 Step = 1; Step <= 4; ++Step)
	{
		FPGXGCSnapshot Snap = MakeSyntheticSnapshot(Step, 100 + Step * 5);
		Snap.TrackedClassCounts.Add(TargetClassName, 10 + Step * 5);
		FPGXGCSnapshotDiff Diff = MakeSyntheticDiff(Step, 0);
		FPGXMGOSTestAccess::PushSnapshotDiff(Sub, Snap, Diff);
	}

	FPGXMGOSTestAccess::TriggerEvaluateClassHealth(Sub);
	const TArray<FPGXGCClassHealthReport> Reports = Sub->GetTrackedClassReport();
	TestEqual(TEXT("Single deduplicated health report produced"), Reports.Num(), 1);
	if (Reports.Num() == 1)
	{
		const FPGXGCClassHealthReport& R = Reports[0];
		TestEqual(TEXT("CurrentCount matches latest snapshot"), R.CurrentCount, static_cast<int64>(30));
		TestTrue(TEXT("Inter-cycle GrowthSlope > 0 even when intra-GC diff is 0"), FMath::IsNearlyEqual(R.GrowthSlope, 5.0f, 0.01f));
		TestTrue(TEXT("PeakDeviation computed (>= 2.0)"), R.PeakDeviation >= 2.0f);
		TestTrue(TEXT("bNoReturn set when class never drops back to baseline"), R.bNoReturn);
		TestEqual(TEXT("HealthState classifies persistent growth as LeakSuspected"), R.HealthState, EPGXGCClassHealth::LeakSuspected);
	}

	// Verify GetCurrentIncidents returns a safe copy unaffected by subsequent RaiseIncident mutations
	Sub->ResetBaseline();
	FPGXMGOSTestAccess::RaiseTestIncident(Sub, EPGXGCSeverity::Info, FName("CopyCheck1"), TEXT("First"));
	const TArray<FPGXGCIncident> SnapshotCopy = Sub->GetCurrentIncidents();
	TestEqual(TEXT("Initial incident snapshot size == 1"), SnapshotCopy.Num(), 1);
	FPGXMGOSTestAccess::RaiseTestIncident(Sub, EPGXGCSeverity::Info, FName("CopyCheck2"), TEXT("Second"));
	TestEqual(TEXT("SnapshotCopy retains size 1 after second incident"), SnapshotCopy.Num(), 1);
	TestEqual(TEXT("Subsystem now holds 2 incidents"), Sub->GetCurrentIncidents().Num(), 2);

	// Verify BlueprintLibrary parity
	TestEqual(TEXT("BP Library GetBaselineState matches subsystem"),
		UPGXMGOSBlueprintLibrary::GetBaselineState(), Sub->GetBaselineState());
	TestEqual(TEXT("BP Library GetCurrentBaseline matches state"),
		UPGXMGOSBlueprintLibrary::GetCurrentBaseline().BaselineState, Sub->GetBaselineState());

	// Verify public exported tag symbol works
	TestTrue(TEXT("MGOS System tag is valid"), TAG_PGX_System_MGOS.GetTag().IsValid());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXMGOSMultiPIEAndProfileBudgetsTest,
	"PGX.MGOS.Stabilization.MultiPIEWorldCleanupAndProfileBudgets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXMGOSMultiPIEAndProfileBudgetsTest::RunTest(const FString& /*Parameters*/)
{
	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!TestNotNull(TEXT("UPGXGCObserverSubsystem available"), Sub))
	{
		return false;
	}
	FScopedMGOSStateGuard StateGuard(Sub);

	FPGXGCBaseline ValidBase;
	ValidBase.bValid = true;
	ValidBase.BaselineState = EPGXGCBaselineState::Valid;
	ValidBase.TotalUObjectCount = 500;
	FPGXMGOSTestAccess::SetBaselineDirect(Sub, ValidBase);

	// Cleanup of an EditorPreview world must NOT invalidate active session baseline
	UWorld* PreviewWorld = UWorld::CreateWorld(EWorldType::EditorPreview, false, NAME_None, nullptr, false);
	if (IsValid(PreviewWorld))
	{
		FPGXMGOSTestAccess::TriggerWorldCleanup(Sub, PreviewWorld, true);
		TestEqual(TEXT("Preview world cleanup with bSessionEnded preserves Valid baseline"),
			Sub->GetBaselineState(), EPGXGCBaselineState::Valid);
		PreviewWorld->DestroyWorld(false);
		PreviewWorld->MarkAsGarbage();
	}

	// Enforce Profile budgets (HistoryWindow=3, MaxTrackedClasses=1, MaxIncidentHistory=2)
	UPGXGCObserverConfig* Cfg = NewObject<UPGXGCObserverConfig>(
		GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
	Cfg->HistoryWindowSize = 32;
	Cfg->MaxIncidentHistory = 50;
	Cfg->TrackedClasses.Add(TSoftClassPtr<UObject>(UPGXGCObserverConfig::StaticClass()));
	Cfg->TrackedClasses.Add(TSoftClassPtr<UObject>(UPGXMGOSBlueprintLibrary::StaticClass()));
	Sub->SetObserverConfig(Cfg);

	FPGXMGOSTestAccess::SetBudgetsDirect(Sub, 3, 1, 2);
	TestEqual(TEXT("Effective history window clamped by profile budget"), Sub->GetEffectiveHistoryWindowSize(), 3);
	TestTrue(TEXT("TrackedClasses capped by profile budget <= 1"), FPGXMGOSTestAccess::GetTrackedClasses(Sub).Num() <= 1);

	for (int32 i = 0; i < 5; ++i)
	{
		FPGXMGOSTestAccess::RaiseTestIncident(Sub, EPGXGCSeverity::Info, FName("BudgetTrim"), FString::Printf(TEXT("Incident %d"), i));
	}
	const TArray<FPGXGCIncident> Kept = Sub->GetCurrentIncidents();
	TestEqual(TEXT("ActiveIncidents FIFO-trimmed to MaxIncidentHistory budget (2)"), Kept.Num(), 2);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXMGOSTestUtility.h"
#include "Logging/PGXLogMacros.h"
#include "PGXGCObserverConfig.h"
#include "PGXGCObserverSubsystem.h"
#include "PGXMGOSRuntime.h"
#include "Engine/Engine.h"
#include "UObject/Package.h"

#if !UE_BUILD_SHIPPING
#include "PGXMGOSTestAccess.h"
#endif

// EN: UHT-safe shipping gate.
//     UCLASS/UFUNCTION declarations cannot live inside arbitrary preprocessor
//     blocks, so the reflected class is always declared. In shipping builds this
//     translation unit provides inert stubs; non-shipping builds keep the authored
//     force-GC/test implementation below.
// ES: Gate compatible con UHT: declaracion siempre
//     visible, stubs inertes en Shipping, implementacion real solo non-shipping.
#if UE_BUILD_SHIPPING

namespace
{
	bool ReportMGOSTestUnavailable(const TCHAR* FunctionName)
	{
		PGX_LOG_WARNING(LogPGXMGOS, TEXT("[MGOS TestUtility] %s is disabled in Shipping builds."), FunctionName);
		return false;
	}
}

void UPGXMGOSTestUtility::ForceGCCycle()
{
}

void UPGXMGOSTestUtility::LogTestResult(const FString& TestName, bool bPassed)
{
	PGX_LOG_VERBOSE(LogPGXMGOS, TEXT("[MGOS TestUtility Shipping Stub] %s = %s"), *TestName, bPassed ? TEXT("true") : TEXT("false"));
}

bool UPGXMGOSTestUtility::RunQuickTest()
{
	return ReportMGOSTestUnavailable(TEXT("RunQuickTest"));
}

bool UPGXMGOSTestUtility::TestModeSwitch()
{
	return ReportMGOSTestUnavailable(TEXT("TestModeSwitch"));
}

bool UPGXMGOSTestUtility::TestSnapshotCapture()
{
	return ReportMGOSTestUnavailable(TEXT("TestSnapshotCapture"));
}

bool UPGXMGOSTestUtility::TestBaselineManagement()
{
	return ReportMGOSTestUnavailable(TEXT("TestBaselineManagement"));
}

bool UPGXMGOSTestUtility::TestHistoryStore()
{
	return ReportMGOSTestUnavailable(TEXT("TestHistoryStore"));
}

bool UPGXMGOSTestUtility::RunStressTest()
{
	return ReportMGOSTestUnavailable(TEXT("RunStressTest"));
}

bool UPGXMGOSTestUtility::SimulateLeakDetection()
{
	return ReportMGOSTestUnavailable(TEXT("SimulateLeakDetection"));
}

bool UPGXMGOSTestUtility::RunAllTests(TArray<FString>& OutIssues)
{
	OutIssues.Reset();
	OutIssues.Add(TEXT("PGX MGOS TestUtility is disabled in Shipping builds."));
	return ReportMGOSTestUnavailable(TEXT("RunAllTests"));
}

#else

// ============================================================================
// Helpers
// ============================================================================

void UPGXMGOSTestUtility::ForceGCCycle()
{
	// EN: Force a full garbage collection cycle
	// ES: Forzar un ciclo completo de garbage collection
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
}

void UPGXMGOSTestUtility::LogTestResult(const FString& TestName, bool bPassed)
{
	if (bPassed)
	{
		PGX_LOG_INFO(LogPGXMGOS, TEXT("[MGOS TEST PASS] %s"), *TestName);
	}
	else
	{
		PGX_LOG_ERROR(LogPGXMGOS, TEXT("[MGOS TEST FAIL] %s"), *TestName);
	}
}

// ============================================================================
// Test 1: RunQuickTest
// ============================================================================

bool UPGXMGOSTestUtility::RunQuickTest()
{
	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Quick Test ==="));
	bool bAllPassed = true;

	// EN: 1. Subsystem exists / ES: 1. Subsistema existe
	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	const bool bExists = IsValid(Sub);
	LogTestResult(TEXT("Subsystem exists"), bExists);
	bAllPassed &= bExists;
	if (!bExists) return false;

	FScopedMGOSStateGuard StateGuard(Sub);

	// EN: 2. Is initialized / ES: 2. Esta inicializado
	const bool bInit = Sub->IsInitialized();
	LogTestResult(TEXT("Subsystem initialized"), bInit);
	bAllPassed &= bInit;

	// EN: 3. Mode is valid (not undefined) / ES: 3. Modo es valido
	const EPGXGCObserverMode Mode = Sub->GetMode();
	const bool bModeValid = (Mode >= EPGXGCObserverMode::Off && Mode <= EPGXGCObserverMode::DeepTrack);
	LogTestResult(FString::Printf(TEXT("Mode valid (%s)"), *UEnum::GetValueAsString(Mode)), bModeValid);
	bAllPassed &= bModeValid;

	// EN: 4. Baseline state is valid / ES: 4. Estado baseline es valido
	const EPGXGCBaselineState BaseState = Sub->GetBaselineState();
	const bool bBaseValid = (BaseState >= EPGXGCBaselineState::Uninitialized && BaseState <= EPGXGCBaselineState::Stale);
	LogTestResult(FString::Printf(TEXT("Baseline state valid (%s)"), *UEnum::GetValueAsString(BaseState)), bBaseValid);
	bAllPassed &= bBaseValid;

	// EN: 5. Force a GC in Passive mode and verify latest snapshot accessibility
	// ES: 5. Forzar GC en modo Passive y verificar accesibilidad del snapshot
	if (Sub->GetMode() == EPGXGCObserverMode::Off)
	{
		Sub->SetMode(EPGXGCObserverMode::Passive);
	}
	ForceGCCycle();
	FPGXGCSnapshot LatestSnapshot;
	const bool bHasLatest = Sub->GetLatestSnapshot(LatestSnapshot) && LatestSnapshot.TotalUObjectCount > 0;
	LogTestResult(TEXT("Latest snapshot populated after GC"), bHasLatest);
	bAllPassed &= bHasLatest;

	const FPGXGCProfile Profile = Sub->GetCurrentProfile();
	const bool bProfileValid = (Profile.CurrentState >= EPGXGCProfileState::Stable && Profile.CurrentState <= EPGXGCProfileState::RootExpansion);
	LogTestResult(TEXT("Profile state valid"), bProfileValid);
	bAllPassed &= bProfileValid;

	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== Quick Test %s ==="), bAllPassed ? TEXT("PASSED") : TEXT("FAILED"));
	return bAllPassed;
}

// ============================================================================
// Test 2: TestModeSwitch
// ============================================================================

bool UPGXMGOSTestUtility::TestModeSwitch()
{
	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Mode Switch Test ==="));

	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!IsValid(Sub))
	{
		LogTestResult(TEXT("Subsystem available"), false);
		return false;
	}

	FScopedMGOSStateGuard StateGuard(Sub);
	bool bAllPassed = true;

	const EPGXGCObserverMode Modes[] = {
		EPGXGCObserverMode::Off,
		EPGXGCObserverMode::Passive,
		EPGXGCObserverMode::Snapshot,
		EPGXGCObserverMode::DeepTrack,
		EPGXGCObserverMode::Off
	};

	for (EPGXGCObserverMode TestMode : Modes)
	{
		Sub->SetMode(TestMode);
		const bool bMatch = (Sub->GetMode() == TestMode);
		LogTestResult(FString::Printf(TEXT("Switch to %s"), *UEnum::GetValueAsString(TestMode)), bMatch);
		bAllPassed &= bMatch;
	}

	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== Mode Switch Test %s ==="), bAllPassed ? TEXT("PASSED") : TEXT("FAILED"));
	return bAllPassed;
}

// ============================================================================
// Test 3: TestSnapshotCapture
// ============================================================================

bool UPGXMGOSTestUtility::TestSnapshotCapture()
{
	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Snapshot Capture Test ==="));

	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!IsValid(Sub))
	{
		LogTestResult(TEXT("Subsystem available"), false);
		return false;
	}

	FScopedMGOSStateGuard StateGuard(Sub);
	bool bAllPassed = true;

	Sub->SetMode(EPGXGCObserverMode::Snapshot);
	const int64 CycleBefore = Sub->GetCycleCount();

	ForceGCCycle();

	const int64 CycleAfter = Sub->GetCycleCount();
	const bool bCycleIncremented = (CycleAfter > CycleBefore);
	LogTestResult(TEXT("Cycle count incremented after forced GC"), bCycleIncremented);
	bAllPassed &= bCycleIncremented;

	TArray<FPGXGCSnapshotDiff> History = Sub->GetHistorySummary(1);
	const bool bHasHistory = (History.Num() > 0);
	LogTestResult(TEXT("History has data after GC"), bHasHistory);
	bAllPassed &= bHasHistory;

	if (bHasHistory)
	{
		const bool bValidDuration = (History[0].DurationSeconds >= 0.0);
		LogTestResult(TEXT("Diff has valid duration"), bValidDuration);
		bAllPassed &= bValidDuration;
	}

	FPGXGCSnapshot Latest;
	const bool bHasLatest = Sub->GetLatestSnapshot(Latest) && Latest.TotalUObjectCount > 0;
	LogTestResult(TEXT("Latest snapshot has live UObject count"), bHasLatest);
	bAllPassed &= bHasLatest;

	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== Snapshot Capture Test %s ==="), bAllPassed ? TEXT("PASSED") : TEXT("FAILED"));
	return bAllPassed;
}

// ============================================================================
// Test 4: TestBaselineManagement
// ============================================================================

bool UPGXMGOSTestUtility::TestBaselineManagement()
{
	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Baseline Management Test ==="));

	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!IsValid(Sub))
	{
		LogTestResult(TEXT("Subsystem available"), false);
		return false;
	}

	FScopedMGOSStateGuard StateGuard(Sub);
	bool bAllPassed = true;

	Sub->ResetBaseline();
	const bool bResetOk = (Sub->GetBaselineState() == EPGXGCBaselineState::Uninitialized);
	LogTestResult(TEXT("Baseline reset to Uninitialized"), bResetOk);
	bAllPassed &= bResetOk;

	Sub->SetMode(EPGXGCObserverMode::Passive);
	for (int32 i = 0; i < 4; ++i)
	{
		ForceGCCycle();
	}

	Sub->RequestBaselineCapture();
	const bool bCaptured = (Sub->GetBaselineState() == EPGXGCBaselineState::Valid);
	LogTestResult(TEXT("Baseline captured (Valid)"), bCaptured);
	bAllPassed &= bCaptured;

	if (bCaptured)
	{
		const FPGXGCBaseline Baseline = Sub->GetCurrentBaseline();
		const bool bHasUObj = (Baseline.TotalUObjectCount > 0);
		LogTestResult(TEXT("Baseline has UObjects > 0"), bHasUObj);
		bAllPassed &= bHasUObj;

		const bool bHasMem = (Baseline.BaselineProcessMemoryMB > 0.0f);
		LogTestResult(TEXT("Baseline has ProcessMemory > 0"), bHasMem);
		bAllPassed &= bHasMem;
	}

	Sub->ResetBaseline();
	const bool bResetAgain = (Sub->GetBaselineState() == EPGXGCBaselineState::Uninitialized);
	LogTestResult(TEXT("Baseline reset again to Uninitialized"), bResetAgain);
	bAllPassed &= bResetAgain;

	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== Baseline Management Test %s ==="), bAllPassed ? TEXT("PASSED") : TEXT("FAILED"));
	return bAllPassed;
}

// ============================================================================
// Test 5: TestHistoryStore
// ============================================================================

bool UPGXMGOSTestUtility::TestHistoryStore()
{
	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS History Store Test ==="));

	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!IsValid(Sub))
	{
		LogTestResult(TEXT("Subsystem available"), false);
		return false;
	}

	FScopedMGOSStateGuard StateGuard(Sub);
	bool bAllPassed = true;

	// EN: Force Snapshot mode explicitly so TestHistoryStore is order-independent
	// ES: Forzar modo Snapshot explicitamente para no depender del orden de ejecucion
	Sub->SetMode(EPGXGCObserverMode::Snapshot);

	const int64 CycleBefore = Sub->GetCycleCount();
	const int32 CyclesToForce = 10;

	for (int32 i = 0; i < CyclesToForce; ++i)
	{
		ForceGCCycle();
	}

	const int64 CycleAfter = Sub->GetCycleCount();
	const bool bCyclesAdded = (CycleAfter >= CycleBefore + CyclesToForce);
	LogTestResult(FString::Printf(TEXT("Forced %d GC cycles (%lld -> %lld)"), CyclesToForce, CycleBefore, CycleAfter), bCyclesAdded);
	bAllPassed &= bCyclesAdded;

	const int32 ExpectedMinEntries = FMath::Min(CyclesToForce, FMath::Max(1, Sub->GetEffectiveHistoryWindowSize()));
	TArray<FPGXGCSnapshotDiff> History = Sub->GetHistorySummary(CyclesToForce);
	const bool bHasEntries = (History.Num() >= ExpectedMinEntries);
	LogTestResult(FString::Printf(TEXT("History has >= %d entries (%d)"), ExpectedMinEntries, History.Num()), bHasEntries);
	bAllPassed &= bHasEntries;

	const TArray<FPGXGCSnapshotDiff> NegativeHistory = Sub->GetHistorySummary(-5);
	const bool bNegativeSafe = (NegativeHistory.Num() == 0);
	LogTestResult(TEXT("Negative history request safely returns empty"), bNegativeSafe);
	bAllPassed &= bNegativeSafe;

	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== History Store Test %s ==="), bAllPassed ? TEXT("PASSED") : TEXT("FAILED"));
	return bAllPassed;
}

// ============================================================================
// Test 6: RunStressTest
// ============================================================================

bool UPGXMGOSTestUtility::RunStressTest()
{
	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Stress Test ==="));

	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!IsValid(Sub))
	{
		LogTestResult(TEXT("Subsystem available"), false);
		return false;
	}

	FScopedMGOSStateGuard StateGuard(Sub);
	bool bAllPassed = true;

	Sub->SetMode(EPGXGCObserverMode::DeepTrack);

	const double StartTime = FPlatformTime::Seconds();
	const int32 StressCycles = 50;

	for (int32 i = 0; i < StressCycles; ++i)
	{
		ForceGCCycle();
	}

	const double Duration = FPlatformTime::Seconds() - StartTime;
	PGX_LOG_INFO(LogPGXMGOS, TEXT("Stress: %d forced GC cycles in %.3f seconds"), StressCycles, Duration);

	const bool bStillValid = Sub->IsInitialized();
	LogTestResult(TEXT("Subsystem still initialized after stress"), bStillValid);
	bAllPassed &= bStillValid;

	const bool bModeOk = (Sub->GetMode() == EPGXGCObserverMode::DeepTrack);
	LogTestResult(TEXT("Mode still DeepTrack after stress"), bModeOk);
	bAllPassed &= bModeOk;

	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== Stress Test %s ==="), bAllPassed ? TEXT("PASSED") : TEXT("FAILED"));
	return bAllPassed;
}

// ============================================================================
// Test 7: SimulateLeakDetection
// ============================================================================

bool UPGXMGOSTestUtility::SimulateLeakDetection()
{
	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== MGOS Leak Detection Simulation ==="));

	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	if (!IsValid(Sub))
	{
		LogTestResult(TEXT("Subsystem available"), false);
		return false;
	}

	FScopedMGOSStateGuard StateGuard(Sub);
	bool bAllPassed = true;

	Sub->SetMode(EPGXGCObserverMode::DeepTrack);
	Sub->SetSuppressed(false);

	Sub->ResetBaseline();
	for (int32 i = 0; i < 4; ++i)
	{
		ForceGCCycle();
	}
	Sub->RequestBaselineCapture();

	const bool bBaselineCaptured = (Sub->GetBaselineState() == EPGXGCBaselineState::Valid);
	LogTestResult(TEXT("Baseline captured for leak test"), bBaselineCaptured);
	bAllPassed &= bBaselineCaptured;

	if (!bBaselineCaptured)
	{
		return false;
	}

	const FPGXGCBaseline Baseline = Sub->GetCurrentBaseline();
	FPGXGCSnapshot PreAllocSnapshot;
	Sub->GetLatestSnapshot(PreAllocSnapshot);

	// EN: Spawn temporary rooted objects to verify RootSet and UObject growth detection, then clean up deterministically
	// ES: Crear objetos temporales en root set para verificar deteccion de crecimiento, y limpiar deterministicamente
	TArray<TObjectPtr<UPGXGCObserverConfig>> SimulatedLeaks;
	SimulatedLeaks.Reserve(64);
	for (int32 i = 0; i < 64; ++i)
	{
		UPGXGCObserverConfig* TempObj = NewObject<UPGXGCObserverConfig>(GetTransientPackage(), UPGXGCObserverConfig::StaticClass(), NAME_None, RF_Transient);
		if (IsValid(TempObj))
		{
			TempObj->AddToRoot();
			SimulatedLeaks.Add(TempObj);
		}
	}

	for (int32 i = 0; i < 3; ++i)
	{
		ForceGCCycle();
	}

	FPGXGCSnapshot PostAllocSnapshot;
	const bool bHasPostAlloc = Sub->GetLatestSnapshot(PostAllocSnapshot);
	const bool bRootSetIncreased = bHasPostAlloc && (PostAllocSnapshot.RootSetEstimate > PreAllocSnapshot.RootSetEstimate);
	const bool bUObjectsIncreased = bHasPostAlloc && (PostAllocSnapshot.TotalUObjectCount >= Baseline.TotalUObjectCount + SimulatedLeaks.Num());
	LogTestResult(TEXT("RootSetEstimate increased after rooted allocations"), bRootSetIncreased);
	LogTestResult(TEXT("TotalUObjectCount retained >= 64 rooted allocations across GC"), bUObjectsIncreased);
	bAllPassed &= bRootSetIncreased;
	bAllPassed &= bUObjectsIncreased;

	// Clean up rooted objects cleanly before returning
	for (UPGXGCObserverConfig* TempObj : SimulatedLeaks)
	{
		if (IsValid(TempObj))
		{
			TempObj->RemoveFromRoot();
		}
	}
	SimulatedLeaks.Reset();
	ForceGCCycle();

	const FPGXGCProfile Profile = Sub->GetCurrentProfile();
	const bool bProfileValid = (Profile.CurrentState >= EPGXGCProfileState::Stable && Profile.CurrentState <= EPGXGCProfileState::RootExpansion);
	LogTestResult(TEXT("Profile state remains valid after simulation"), bProfileValid);
	bAllPassed &= bProfileValid;

	const TArray<FPGXGCIncident> Incidents = Sub->GetCurrentIncidents();
	PGX_LOG_INFO(LogPGXMGOS, TEXT("Incidents captured during simulation: %d"), Incidents.Num());

	PGX_LOG_INFO(LogPGXMGOS, TEXT("=== Leak Detection Simulation %s ==="), bAllPassed ? TEXT("PASSED") : TEXT("FAILED"));
	return bAllPassed;
}

// ============================================================================
// EN: RunAllTests — aggregate validation for Test Dashboard (order-independent, state-preserving)
// ES: RunAllTests — validacion agregada para Test Dashboard
// ============================================================================

bool UPGXMGOSTestUtility::RunAllTests(TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	UPGXGCObserverSubsystem* Sub = UPGXGCObserverSubsystem::GetCachedInstance();
	FScopedMGOSStateGuard TopLevelGuard(Sub);

	bool bAllPassed = true;
	OutIssues.Add(TEXT("=== PGX MGOS Test Suite ==="));

	struct FNamedTest
	{
		const TCHAR* Name;
		bool (*Fn)();
	};
	const FNamedTest Tests[] = {
		{ TEXT("Quick Test"), &UPGXMGOSTestUtility::RunQuickTest },
		{ TEXT("Mode Switch"), &UPGXMGOSTestUtility::TestModeSwitch },
		{ TEXT("Snapshot Capture"), &UPGXMGOSTestUtility::TestSnapshotCapture },
		{ TEXT("Baseline Management"), &UPGXMGOSTestUtility::TestBaselineManagement },
		{ TEXT("History Store"), &UPGXMGOSTestUtility::TestHistoryStore },
		{ TEXT("Leak Detection Simulation"), &UPGXMGOSTestUtility::SimulateLeakDetection }
	};

	for (const FNamedTest& T : Tests)
	{
		if (T.Fn())
		{
			OutIssues.Add(FString::Printf(TEXT("[PASS] %s"), T.Name));
		}
		else
		{
			OutIssues.Add(FString::Printf(TEXT("[FAIL] %s"), T.Name));
			bAllPassed = false;
		}
	}

	OutIssues.Add(FString::Printf(TEXT("=== Result: %s ==="), bAllPassed ? TEXT("ALL PASSED") : TEXT("SOME FAILED")));
	PGX_LOG_INFO(LogPGXMGOS, TEXT("[MGOS TestUtility] RunAllTests — %s"), bAllPassed ? TEXT("ALL PASSED") : TEXT("SOME FAILED"));
	return bAllPassed;
}

#endif // UE_BUILD_SHIPPING

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "FPGXHarnessSimulation.h"

#include "Editor.h"
#include "Engine/World.h"
#include "FPGXVisualHarness.h"
#include "Logging/PGXLogMacros.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "PGXSimHarnessEditorModule.h"
#include "UObject/UObjectGlobals.h"

const TCHAR* LexToString(EPGXHarnessSimulationPhase Phase)
{
	switch (Phase)
	{
	case EPGXHarnessSimulationPhase::Setup: return TEXT("Setup");
	case EPGXHarnessSimulationPhase::Warmup: return TEXT("Warmup");
	case EPGXHarnessSimulationPhase::LevelA_Steady: return TEXT("LevelA_Steady");
	case EPGXHarnessSimulationPhase::LevelTransition: return TEXT("LevelTransition");
	case EPGXHarnessSimulationPhase::LevelB_Stress: return TEXT("LevelB_Stress");
	case EPGXHarnessSimulationPhase::Cooldown: return TEXT("Cooldown");
	case EPGXHarnessSimulationPhase::Teardown: return TEXT("Teardown");
	case EPGXHarnessSimulationPhase::Complete: return TEXT("Complete");
	default: return TEXT("Unknown");
	}
}

float FPGXSimulationConfig::GetTotalDuration() const
{
	return FMath::Max(0.0f, WarmupDuration)
		+ FMath::Max(0.0f, LevelASteadyDuration)
		+ FMath::Max(0.0f, LevelTransitionDuration)
		+ FMath::Max(0.0f, LevelBStressDuration)
		+ FMath::Max(0.0f, CooldownDuration)
		+ FMath::Max(0.0f, TeardownDuration);
}

FPGXHarnessSimulation::FPGXHarnessSimulation() = default;

FPGXHarnessSimulation::~FPGXHarnessSimulation()
{
	Stop(false);
}

bool FPGXHarnessSimulation::Start(UWorld* World, const FPGXSimulationConfig& InConfig)
{
	if (bRunning)
	{
		return false;
	}
	if (!IsValid(World))
	{
		PGX_LOG_ERROR(LogPGXSimHarness, TEXT("HarnessSimulation — cannot start without a valid world"));
		return false;
	}

	Config = InConfig;
	CachedWorld = World;
	VisualHarness = MakeUnique<FPGXVisualHarness>();
	StartTimeSeconds = FPlatformTime::Seconds();
	LastMetricTimeSeconds = -Config.MetricsInterval;
	LastRecordedElapsedSeconds = 0.0;
	LastGCStressElapsedSeconds = 0.0;
	bRunning = true;
	CurrentPhase = EPGXHarnessSimulationPhase::Setup;
	LastReportJson.Empty();
	LastReportMarkdown.Empty();

	PrePIEEndedHandle = FEditorDelegates::PrePIEEnded.AddRaw(this, &FPGXHarnessSimulation::OnPrePIEEnded);

	const FString SimulationId = FString::Printf(TEXT("PGX_Harness_%s"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	Report.Reset(SimulationId);
	EnterPhase(EPGXHarnessSimulationPhase::Setup);

	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateRaw(this, &FPGXHarnessSimulation::Tick),
		FMath::Max(0.1f, Config.MetricsInterval));

	PGX_LOG_INFO(LogPGXSimHarness, TEXT("HarnessSimulation — started %s"), *SimulationId);
	return true;
}

void FPGXHarnessSimulation::Stop(bool bExportPartialReport)
{
	if (PrePIEEndedHandle.IsValid())
	{
		FEditorDelegates::PrePIEEnded.Remove(PrePIEEndedHandle);
		PrePIEEndedHandle.Reset();
	}

	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	if (bExportPartialReport && Report.GetSamples().Num() > 0)
	{
		UpdateExportedReportPaths();
	}

	if (UObjectInitialized() && !GExitPurge)
	{
		ScenarioFixtures.TeardownAll();
		if (VisualHarness.IsValid())
		{
			if (VisualHarness->IsSimulating())
			{
				VisualHarness->StopSimulation();
			}
			if (VisualHarness->IsActive())
			{
				VisualHarness->Teardown();
			}
		}
	}
	VisualHarness.Reset();

	bRunning = false;
	CurrentPhase = EPGXHarnessSimulationPhase::Complete;
	CachedWorld.Reset();
}

void FPGXHarnessSimulation::OnPrePIEEnded(bool /*bIsSimulating*/)
{
	if (bRunning)
	{
		Stop(true);
	}
}

FPGXHarnessSimulationStatus FPGXHarnessSimulation::GetStatus() const
{
	FPGXHarnessSimulationStatus Status;
	Status.bRunning = bRunning;
	Status.Phase = CurrentPhase;
	Status.ElapsedSeconds = bRunning
		? FMath::Max(0.0, FPlatformTime::Seconds() - StartTimeSeconds)
		: FMath::Max(0.0, LastRecordedElapsedSeconds);
	Status.PhaseElapsedSeconds = (CurrentPhase == EPGXHarnessSimulationPhase::Complete || !bRunning)
		? 0.0f
		: FMath::Max(0.0f, static_cast<float>(Status.ElapsedSeconds) - GetPhaseStartSeconds(CurrentPhase));
	Status.LastReportJson = LastReportJson;
	Status.LastReportMarkdown = LastReportMarkdown;
	return Status;
}

TArray<FString> FPGXHarnessSimulation::ExportReport() const
{
	return ExportReportToDirectory(FPaths::ProjectSavedDir() / TEXT("PGX"));
}

TArray<FString> FPGXHarnessSimulation::ExportReportToDirectory(const FString& Directory) const
{
	TArray<FString> Paths;
	if (Config.bExportJSON)
	{
		const FString JsonPath = Report.ExportJson(Directory);
		if (!JsonPath.IsEmpty())
		{
			Paths.Add(JsonPath);
		}
	}
	if (Config.bExportMD)
	{
		const FString MdPath = Report.ExportMarkdown(Directory);
		if (!MdPath.IsEmpty())
		{
			Paths.Add(MdPath);
		}
	}
	return Paths;
}

void FPGXHarnessSimulation::UpdateExportedReportPaths()
{
	LastReportJson.Empty();
	LastReportMarkdown.Empty();

	const TArray<FString> Paths = ExportReport();
	for (const FString& Path : Paths)
	{
		if (Path.EndsWith(TEXT(".json")))
		{
			LastReportJson = Path;
		}
		else if (Path.EndsWith(TEXT(".md")))
		{
			LastReportMarkdown = Path;
		}
	}
}

FString FPGXHarnessSimulation::GetStatusText() const
{
	const FPGXHarnessSimulationStatus Status = GetStatus();
	return FString::Printf(TEXT("Running=%s Phase=%s Elapsed=%.1fs PhaseElapsed=%.1fs Samples=%d Json=%s Md=%s"),
		Status.bRunning ? TEXT("true") : TEXT("false"),
		LexToString(Status.Phase),
		Status.ElapsedSeconds,
		Status.PhaseElapsedSeconds,
		Report.GetSamples().Num(),
		*Status.LastReportJson,
		*Status.LastReportMarkdown);
}

bool FPGXHarnessSimulation::Tick(float /*DeltaTime*/)
{
	if (!bRunning)
	{
		return false;
	}

	const double Elapsed = FMath::Max(0.0, FPlatformTime::Seconds() - StartTimeSeconds);
	AdvanceToElapsed(Elapsed);
	return bRunning;
}

#if WITH_DEV_AUTOMATION_TESTS
void FPGXHarnessSimulation::StepForTesting(double SimulatedElapsedSeconds)
{
	if (!bRunning)
	{
		return;
	}
	AdvanceToElapsed(FMath::Max(0.0, SimulatedElapsedSeconds));
}
#endif

void FPGXHarnessSimulation::AdvanceToElapsed(double ElapsedSeconds)
{
	LastRecordedElapsedSeconds = ElapsedSeconds;

	const EPGXHarnessSimulationPhase TargetPhase = ResolvePhase(ElapsedSeconds);
	while (CurrentPhase != TargetPhase && CurrentPhase != EPGXHarnessSimulationPhase::Complete)
	{
		EnterPhase(GetNextPhase(CurrentPhase));
	}

	if (CurrentPhase == EPGXHarnessSimulationPhase::LevelB_Stress && VisualHarness.IsValid())
	{
		const double GCInterval = static_cast<double>(FMath::Max(1, Config.GCStressInterval));
		if ((ElapsedSeconds - LastGCStressElapsedSeconds) >= GCInterval)
		{
			LastGCStressElapsedSeconds = ElapsedSeconds;
			VisualHarness->ForceGarbageCollection();
		}
	}

	CaptureMetricsIfDue(ElapsedSeconds, false);

	if (CurrentPhase == EPGXHarnessSimulationPhase::Complete)
	{
		FinishSimulation(ElapsedSeconds);
	}
}

void FPGXHarnessSimulation::EnterPhase(EPGXHarnessSimulationPhase NewPhase)
{
	CurrentPhase = NewPhase;
	const double Elapsed = FMath::Max(0.0, LastRecordedElapsedSeconds);
	const FString PhaseName = LexToString(NewPhase);
	Report.AddPhaseEvent(Elapsed, PhaseName, TEXT("EnterPhase"), true, TEXT("phase transition"));
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("HarnessSimulation — Enter %s at %.1fs"), *PhaseName, Elapsed);

	UWorld* World = CachedWorld.Get();
	const bool bHasVisual = VisualHarness.IsValid();

	switch (NewPhase)
	{
	case EPGXHarnessSimulationPhase::Setup:
		if (bHasVisual)
		{
			VisualHarness->Setup(World);
		}
		break;

	case EPGXHarnessSimulationPhase::Warmup:
		if (bHasVisual)
		{
			VisualHarness->VerifyAllAPIs();
			VisualHarness->StartSimulation();
		}
		break;

	case EPGXHarnessSimulationPhase::LevelA_Steady:
	{
		const int32 SpawnedA = ScenarioFixtures.SpawnLevelA(World, Config.MaxSpawnedNPCs, Config.MaxSpawnedItems);
		Report.AddPhaseEvent(Elapsed, PhaseName, TEXT("SpawnLevelA"), IsValid(World) ? (SpawnedA > 0) : false,
			FString::Printf(TEXT("spawned=%d"), SpawnedA));
		if (bHasVisual)
		{
			VisualHarness->BroadcastTestMessage();
			VisualHarness->CycleSaveSlot();
			VisualHarness->VerifyAllAPIs();
		}
		break;
	}

	case EPGXHarnessSimulationPhase::LevelTransition:
	{
		const int32 SpawnedB = ScenarioFixtures.SpawnLevelB(World, Config.MaxSpawnedNPCs, Config.MaxSpawnedItems);
		Report.AddPhaseEvent(Elapsed, PhaseName, TEXT("SpawnLevelB"), IsValid(World) ? (SpawnedB > 0) : false,
			FString::Printf(TEXT("spawned=%d, levelFlowResponded=%s"), SpawnedB, ScenarioFixtures.DidLevelFlowRespond() ? TEXT("true") : TEXT("false")));
		if (bHasVisual)
		{
			VisualHarness->CycleGameFlowState();
			VisualHarness->VerifyAllAPIs();
		}
		break;
	}

	case EPGXHarnessSimulationPhase::LevelB_Stress:
		LastGCStressElapsedSeconds = Elapsed;
		if (bHasVisual)
		{
			VisualHarness->ForceGarbageCollection();
			VisualHarness->GenerateLogEntries();
			VisualHarness->VerifyAllAPIs();
		}
		break;

	case EPGXHarnessSimulationPhase::Cooldown:
		if (bHasVisual)
		{
			VisualHarness->StopSimulation();
			VisualHarness->ForceGarbageCollection();
			VisualHarness->VerifyAllAPIs();
		}
		break;

	case EPGXHarnessSimulationPhase::Teardown:
		ScenarioFixtures.TeardownAll();
		CaptureMetricsIfDue(Elapsed, true);
		break;

	case EPGXHarnessSimulationPhase::Complete:
		ScenarioFixtures.TeardownAll();
		break;
	}
}

EPGXHarnessSimulationPhase FPGXHarnessSimulation::GetNextPhase(EPGXHarnessSimulationPhase Phase)
{
	switch (Phase)
	{
	case EPGXHarnessSimulationPhase::Setup: return EPGXHarnessSimulationPhase::Warmup;
	case EPGXHarnessSimulationPhase::Warmup: return EPGXHarnessSimulationPhase::LevelA_Steady;
	case EPGXHarnessSimulationPhase::LevelA_Steady: return EPGXHarnessSimulationPhase::LevelTransition;
	case EPGXHarnessSimulationPhase::LevelTransition: return EPGXHarnessSimulationPhase::LevelB_Stress;
	case EPGXHarnessSimulationPhase::LevelB_Stress: return EPGXHarnessSimulationPhase::Cooldown;
	case EPGXHarnessSimulationPhase::Cooldown: return EPGXHarnessSimulationPhase::Teardown;
	case EPGXHarnessSimulationPhase::Teardown: return EPGXHarnessSimulationPhase::Complete;
	default: return EPGXHarnessSimulationPhase::Complete;
	}
}

EPGXHarnessSimulationPhase FPGXHarnessSimulation::ResolvePhase(double ElapsedSeconds) const
{
	const float W = FMath::Max(0.0f, Config.WarmupDuration);
	const float A = FMath::Max(0.0f, Config.LevelASteadyDuration);
	const float T = FMath::Max(0.0f, Config.LevelTransitionDuration);
	const float B = FMath::Max(0.0f, Config.LevelBStressDuration);
	const float C = FMath::Max(0.0f, Config.CooldownDuration);
	const float D = FMath::Max(0.0f, Config.TeardownDuration);

	if (ElapsedSeconds < W) return EPGXHarnessSimulationPhase::Warmup;
	if (ElapsedSeconds < W + A) return EPGXHarnessSimulationPhase::LevelA_Steady;
	if (ElapsedSeconds < W + A + T) return EPGXHarnessSimulationPhase::LevelTransition;
	if (ElapsedSeconds < W + A + T + B) return EPGXHarnessSimulationPhase::LevelB_Stress;
	if (ElapsedSeconds < W + A + T + B + C) return EPGXHarnessSimulationPhase::Cooldown;
	if (ElapsedSeconds < W + A + T + B + C + D) return EPGXHarnessSimulationPhase::Teardown;
	return EPGXHarnessSimulationPhase::Complete;
}

float FPGXHarnessSimulation::GetPhaseStartSeconds(EPGXHarnessSimulationPhase Phase) const
{
	const float W = FMath::Max(0.0f, Config.WarmupDuration);
	const float A = FMath::Max(0.0f, Config.LevelASteadyDuration);
	const float T = FMath::Max(0.0f, Config.LevelTransitionDuration);
	const float B = FMath::Max(0.0f, Config.LevelBStressDuration);
	const float C = FMath::Max(0.0f, Config.CooldownDuration);

	switch (Phase)
	{
	case EPGXHarnessSimulationPhase::Setup:
	case EPGXHarnessSimulationPhase::Warmup: return 0.0f;
	case EPGXHarnessSimulationPhase::LevelA_Steady: return W;
	case EPGXHarnessSimulationPhase::LevelTransition: return W + A;
	case EPGXHarnessSimulationPhase::LevelB_Stress: return W + A + T;
	case EPGXHarnessSimulationPhase::Cooldown: return W + A + T + B;
	case EPGXHarnessSimulationPhase::Teardown: return W + A + T + B + C;
	case EPGXHarnessSimulationPhase::Complete: return Config.GetTotalDuration();
	default: return 0.0f;
	}
}

void FPGXHarnessSimulation::CaptureMetricsIfDue(double ElapsedSeconds, bool bForce)
{
	if (!Config.bCaptureMetrics && !bForce)
	{
		return;
	}
	if (!bForce && (ElapsedSeconds - LastMetricTimeSeconds) < Config.MetricsInterval)
	{
		return;
	}
	LastMetricTimeSeconds = ElapsedSeconds;
	Report.CaptureSample(ElapsedSeconds, LexToString(CurrentPhase), VisualHarness.Get());
}

void FPGXHarnessSimulation::FinishSimulation(double ElapsedSeconds)
{
	if (PrePIEEndedHandle.IsValid())
	{
		FEditorDelegates::PrePIEEnded.Remove(PrePIEEndedHandle);
		PrePIEEndedHandle.Reset();
	}

	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	CaptureMetricsIfDue(ElapsedSeconds, true);
	UpdateExportedReportPaths();

	const bool bExpectedExportOk =
		(!Config.bExportJSON || !LastReportJson.IsEmpty()) &&
		(!Config.bExportMD || !LastReportMarkdown.IsEmpty());
	const FString ExportSummary = FString::Printf(TEXT("json=%s, md=%s"),
		LastReportJson.IsEmpty() ? TEXT("none") : *LastReportJson,
		LastReportMarkdown.IsEmpty() ? TEXT("none") : *LastReportMarkdown);
	Report.AddPhaseEvent(ElapsedSeconds, LexToString(CurrentPhase), TEXT("ExportReport"), bExpectedExportOk, ExportSummary);

	ScenarioFixtures.TeardownAll();
	if (VisualHarness.IsValid())
	{
		if (VisualHarness->IsSimulating())
		{
			VisualHarness->StopSimulation();
		}
		if (VisualHarness->IsActive())
		{
			VisualHarness->Teardown();
		}
		VisualHarness.Reset();
	}

	bRunning = false;
	CurrentPhase = EPGXHarnessSimulationPhase::Complete;
	CachedWorld.Reset();
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("HarnessSimulation — complete. %s"), *GetStatusText());
}

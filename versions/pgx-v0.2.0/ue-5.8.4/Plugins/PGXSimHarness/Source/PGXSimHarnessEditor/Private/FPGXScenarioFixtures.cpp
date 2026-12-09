// Copyright PGX Framework. All Rights Reserved.

#include "FPGXScenarioFixtures.h"

#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Actor.h"

#include "Logging/PGXLogMacros.h"
#include "PGXSimHarnessEditorModule.h"   // LogPGXSimHarness
#include "Utils/FPGXSubsystemResolver.h"

// PGXLoadingRuntime — LevelFlow subsystem (GameInstanceSubsystem, NOT WorldSubsystem;
// resolve via GameInstance.)
#include "PGXLevelFlowSubsystem.h"
#include "PGXLevelFlowTypes.h"

namespace
{
	// EN: Scenario layout constants (cm). Loose grid so the actors are distinct.
	// ES: Constantes de layout del escenario (cm).
	constexpr float kGridStep = 250.0f;
}

// ============================================================================
// Marker spawn / destroy helpers
// ============================================================================

AActor* FPGXScenarioFixtures::SpawnMarker(UWorld* World, const FVector& Location,
	const TCHAR* Label, TArray<TWeakObjectPtr<AActor>>& OutList)
{
	if (!IsValid(World))
	{
		return nullptr;
	}

	// EN: Same lightweight pattern the VisualHarness uses for smoke actors — a bare
	//     AActor with AlwaysSpawn so editor collision never blocks the spawn.
	// ES: Mismo patrón lightweight del VisualHarness — AActor simple con AlwaysSpawn.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(),
		FTransform(FRotator::ZeroRotator, Location), Params);
	if (!Actor)
	{
		PGX_LOG_WARNING(LogPGXSimHarness,
			TEXT("ScenarioFixtures — failed to spawn marker '%s' at %s"),
			Label, *Location.ToString());
		return nullptr;
	}

#if WITH_EDITOR
	Actor->SetActorLabel(FString::Printf(TEXT("PGXFixture_%s"), Label));
#endif

	OutList.Add(Actor);
	return Actor;
}

void FPGXScenarioFixtures::DestroyTracked(TArray<TWeakObjectPtr<AActor>>& List)
{
	for (TWeakObjectPtr<AActor>& WeakActor : List)
	{
		if (AActor* Actor = WeakActor.Get())
		{
			Actor->Destroy();
		}
	}
	List.Empty();
}

int32 FPGXScenarioFixtures::CountValid(const TArray<TWeakObjectPtr<AActor>>& List)
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AActor>& WeakActor : List)
	{
		if (WeakActor.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

// ============================================================================
// Level A — light scenario
// ============================================================================

int32 FPGXScenarioFixtures::SpawnLevelA(UWorld* World, int32 MaxNPCs, int32 MaxItems)
{
	if (!IsValid(World))
	{
		PGX_LOG_ERROR(LogPGXSimHarness, TEXT("ScenarioFixtures::SpawnLevelA — no valid world"));
		return 0;
	}

	// EN: Spawn is idempotent-safe: tear down any prior Level A first.
	// ES: Idempotente: teardown de un Level A previo antes de re-spawn.
	TeardownLevelA();

	// 1 ground marker at origin.
	SpawnMarker(World, FVector::ZeroVector, TEXT("A_Ground"), LevelAActors);

	// Bounded wave/item markers around origin (default 4, capped to avoid runaway spawns).
	const int32 SpawnPointCount = FMath::Clamp(MaxItems, 0, 50);
	for (int32 i = 0; i < SpawnPointCount; ++i)
	{
		const float Angle = SpawnPointCount > 0 ? (i * 2.0f * PI / static_cast<float>(SpawnPointCount)) : 0.0f;
		const FVector Loc(FMath::Cos(Angle) * kGridStep * 3.0f,
			FMath::Sin(Angle) * kGridStep * 3.0f, 0.0f);
		SpawnMarker(World, Loc, *FString::Printf(TEXT("A_SpawnPoint%d"), i), LevelAActors);
	}

	// 4 camera rail points (a line offset above the scene).
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector Loc(i * kGridStep * 2.0f, -kGridStep * 4.0f, kGridStep);
		SpawnMarker(World, Loc, *FString::Printf(TEXT("A_CameraRail%d"), i), LevelAActors);
	}

	// Bounded NPC waypoints (default 6, capped cleanly).
	const int32 WaypointCount = FMath::Clamp(MaxNPCs, 0, 50);
	for (int32 i = 0; i < WaypointCount; ++i)
	{
		const FVector Loc(i * kGridStep, kGridStep * 2.0f, 0.0f);
		SpawnMarker(World, Loc, *FString::Printf(TEXT("A_Waypoint%d"), i), LevelAActors);
	}

	const int32 Spawned = LevelAActors.Num();
	PGX_LOG_INFO(LogPGXSimHarness,
		TEXT("ScenarioFixtures::SpawnLevelA — %d actors (ground + %d spawn + 4 camera + %d waypoint)"),
		Spawned, SpawnPointCount, WaypointCount);
	return Spawned;
}

void FPGXScenarioFixtures::TeardownLevelA()
{
	const int32 Before = LevelAActors.Num();
	DestroyTracked(LevelAActors);
	if (Before > 0)
	{
		PGX_LOG_INFO(LogPGXSimHarness, TEXT("ScenarioFixtures::TeardownLevelA — destroyed %d actors"), Before);
	}
}

// ============================================================================
// Level B — stress scenario (A->B transition)
// ============================================================================

int32 FPGXScenarioFixtures::SpawnLevelB(UWorld* World, int32 MaxNPCs, int32 MaxItems)
{
	if (!IsValid(World))
	{
		PGX_LOG_ERROR(LogPGXSimHarness, TEXT("ScenarioFixtures::SpawnLevelB — no valid world"));
		return 0;
	}

	// EN: The A->B transition = tear down Level A, verify the LevelFlow bridge responds,
	//     then spawn the denser Level B. No real .umap OpenLevel.
	// ES: Transición A->B = teardown A + smoke-check LevelFlow + spawn Level B denso.
	TeardownLevelA();
	SmokeCheckLevelFlow(World);

	// Idempotent-safe on Level B too.
	TeardownLevelB();

	// Bounded dense geometry/NPC stress markers (default 12 in 4x3 grid).
	const int32 GeoCount = FMath::Clamp(MaxNPCs, 0, 50);
	for (int32 Index = 0; Index < GeoCount; ++Index)
	{
		const int32 X = Index % 4;
		const int32 Y = Index / 4;
		const FVector Loc(X * kGridStep, Y * kGridStep, 0.0f);
		SpawnMarker(World, Loc, *FString::Printf(TEXT("B_Geo_%d_%d"), X, Y), LevelBActors);
	}

	// Simulated streaming-zone / item-stress markers (default 4 corners, bounded by MaxItems).
	const int32 ZoneCount = FMath::Clamp(MaxItems, 0, 16);
	const FVector Corners[4] = {
		FVector(-kGridStep * 4.0f, -kGridStep * 4.0f, 0.0f),
		FVector(kGridStep * 4.0f, -kGridStep * 4.0f, 0.0f),
		FVector(-kGridStep * 4.0f, kGridStep * 4.0f, 0.0f),
		FVector(kGridStep * 4.0f, kGridStep * 4.0f, 0.0f)
	};
	for (int32 i = 0; i < ZoneCount; ++i)
	{
		const FVector Loc = (i < 4)
			? Corners[i]
			: FVector((i - 4) * kGridStep, kGridStep * 5.0f, 0.0f);
		SpawnMarker(World, Loc, *FString::Printf(TEXT("B_StreamZone%d"), i), LevelBActors);
	}

	const int32 Spawned = LevelBActors.Num();
	PGX_LOG_INFO(LogPGXSimHarness,
		TEXT("ScenarioFixtures::SpawnLevelB — %d actors (%d geo + %d stream-zone), LevelFlow responded=%s"),
		Spawned, GeoCount, ZoneCount, bLevelFlowResponded ? TEXT("true") : TEXT("false"));
	return Spawned;
}

void FPGXScenarioFixtures::TeardownLevelB()
{
	const int32 Before = LevelBActors.Num();
	DestroyTracked(LevelBActors);
	if (Before > 0)
	{
		PGX_LOG_INFO(LogPGXSimHarness, TEXT("ScenarioFixtures::TeardownLevelB — destroyed %d actors"), Before);
	}
}

// ============================================================================
// Full teardown + LevelFlow smoke check
// ============================================================================

void FPGXScenarioFixtures::TeardownAll()
{
	TeardownLevelA();
	TeardownLevelB();
}

void FPGXScenarioFixtures::SmokeCheckLevelFlow(UWorld* World)
{
	bLevelFlowResponded = false;

	// EN: LevelFlow is a GameInstanceSubsystem — resolve it via the GameInstance, not
	//     World->GetSubsystem (which is for WorldSubsystems). In an editor world without
	//     PIE the GameInstance may be null; that is a degraded-but-valid state, not a crash.
	// ES: LevelFlow es GameInstanceSubsystem — se resuelve por el GameInstance.
	UGameInstance* GI = IsValid(World) ? World->GetGameInstance() : nullptr;
	if (!GI)
	{
		PGX_LOG_WARNING(LogPGXSimHarness,
			TEXT("ScenarioFixtures::SmokeCheckLevelFlow — no GameInstance (editor world without PIE?); skipping bridge check"));
		return;
	}

	UPGXLevelFlowSubsystem* LevelFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXLevelFlowSubsystem>(GI);
	if (!LevelFlow)
	{
		PGX_LOG_WARNING(LogPGXSimHarness,
			TEXT("ScenarioFixtures::SmokeCheckLevelFlow — UPGXLevelFlowSubsystem not available"));
		return;
	}

	// EN: Query-only smoke check — the subsystem answering these const queries without
	//     crashing is the "bridge responds" signal the Live plan asks for.
	// ES: Smoke check solo de queries — que el subsistema responda es la señal pedida.
	const bool bInitialized = LevelFlow->IsInitialized();
	const EPGXLevelFlowState State = LevelFlow->GetTransitionState();
	const int32 RegisteredLevels = LevelFlow->GetRegisteredLevelCount();

	bLevelFlowResponded = true;
	PGX_LOG_INFO(LogPGXSimHarness,
		TEXT("ScenarioFixtures::SmokeCheckLevelFlow — bridge responded: initialized=%s state=%d registeredLevels=%d"),
		bInitialized ? TEXT("true") : TEXT("false"), static_cast<int32>(State), RegisteredLevels);
}

// ============================================================================
// Query
// ============================================================================

int32 FPGXScenarioFixtures::GetLevelAActorCount() const
{
	return CountValid(LevelAActors);
}

int32 FPGXScenarioFixtures::GetLevelBActorCount() const
{
	return CountValid(LevelBActors);
}

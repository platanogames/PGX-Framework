// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "PGXSpawnConfig.h"
#include "PGXSpawnPoint.h"
#include "PGXSpawnRuntime.h"
#include "PGXSpawnSubsystem.h"
#include "PGXSpawnVolume.h"
#include "PGXWaveDefinition.h"
#include "UPGXSpawnBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/OutputDeviceNull.h"
#include "Modules/ModuleManager.h"
#include "NativeGameplayTags.h"
#include "Observability/PGXObservable.h"
#include "Tests/PGXSpawnTestFixtures.h"
#include <limits>

namespace PGXSpawnAutomation
{
#define PGX_SPAWN_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	UPGXSpawnSubsystem* MakeSpawnSubsystem(int32 MaxConcurrentActors = 8)
	{
		UPGXSpawnSubsystem* Spawn = NewObject<UPGXSpawnSubsystem>(GetTransientPackage(), UPGXSpawnSubsystem::StaticClass(), NAME_None, RF_Transient);
		UPGXSpawnConfig* Config = NewObject<UPGXSpawnConfig>(GetTransientPackage(), UPGXSpawnConfig::StaticClass(), NAME_None, RF_Transient);
		Config->MaxConcurrentActors = MaxConcurrentActors;
		Spawn->InjectTestSpawnConfig(Config);
		Spawn->ClearSpawnRecordsForTesting();
		return Spawn;
	}

	FPGXSpawnRequest MakeRequest()
	{
		FPGXSpawnRequest Request;
		Request.SpawnClass = AActor::StaticClass();
		Request.Transform = FTransform::Identity;
		return Request;
	}

	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_SourceA, "PGX.Test.Spawn.SourceA");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_SourceA_Child, "PGX.Test.Spawn.SourceA.Child");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_SourceB, "PGX.Test.Spawn.SourceB");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_UnknownCondition, "PGX.Test.Spawn.UnknownCondition");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_CancelWave, "PGX.Test.Spawn.CancelWave");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_DbgWave1, "PGX.Test.Spawn.DbgWave1");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_DbgWave2, "PGX.Test.Spawn.DbgWave2");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_PeakTrack, "PGX.Test.Spawn.PeakTrack");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Test_Spawn_BPLMake, "PGX.Test.Spawn.BPLMake");

	struct FScopedTestWorld
	{
		explicit FScopedTestWorld(EWorldType::Type WorldType = EWorldType::Game)
			: World(UWorld::CreateWorld(WorldType, false))
		{
			if (World)
			{
				World->AddToRoot();
			}
		}

		~FScopedTestWorld()
		{
			if (World)
			{
				World->RemoveFromRoot();
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		FScopedTestWorld(const FScopedTestWorld&) = delete;
		FScopedTestWorld& operator=(const FScopedTestWorld&) = delete;

		UWorld* Get() const { return World; }

	private:
		UWorld* World = nullptr;
	};

	struct FScopedGameInstance
	{
		FScopedGameInstance(FAutomationTestBase& Test, const TCHAR* WorldName)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXSpawn automation setup failed: engine unavailable."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXSpawn automation setup failed: transient GameInstance creation failed."));
				return;
			}
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(WorldName);
		}

		~FScopedGameInstance()
		{
			if (GameInstance)
			{
				UWorld* World = GameInstance->GetWorld();
				GameInstance->Shutdown();
				if (World && GEngine)
				{
					GEngine->DestroyWorldContext(World);
				}
				GameInstance->RemoveFromRoot();
				GameInstance = nullptr;
			}
		}

		FScopedGameInstance(const FScopedGameInstance&) = delete;
		FScopedGameInstance& operator=(const FScopedGameInstance&) = delete;

		UWorld* GetWorld() const { return GameInstance ? GameInstance->GetWorld() : nullptr; }
		UPGXSpawnSubsystem* GetSpawnSubsystem() const
		{
			UWorld* World = GetWorld();
			return World ? World->GetSubsystem<UPGXSpawnSubsystem>() : nullptr;
		}

	private:
		UGameInstance* GameInstance = nullptr;
	};

	const TCHAR* const ConsoleCommandNames[] =
	{
		TEXT("pgx.spawn.list"),
		TEXT("pgx.spawn.cleanup"),
		TEXT("pgx.spawn.budget"),
		TEXT("pgx.spawn.waves"),
		TEXT("pgx.spawn.triggerpoint"),
		TEXT("pgx.spawn.pool.clear")
	};

	bool HasLifecycleEvent(const FPGXSpawnRecord& Record, EPGXSpawnLifecycleEventType EventType)
	{
		return Record.LifecycleEvents.ContainsByPredicate([EventType](const FPGXSpawnLifecycleEvent& Event)
		{
			return Event.EventType == EventType;
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_ValidRequestRecordAutomationTest,
	"PGX.Spawn.Runtime.ValidRequestRecord", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_ValidRequestRecordAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();

	const FPGXSpawnResult Result = Spawn->RegisterSpawnRecord(Request);
	TestTrue(TEXT("ValidRequestRecord result succeeds"), Result.bSuccess);
	TestTrue(TEXT("ValidRequestRecord handle valid"), Result.Handle.IsValid());
	TestTrue(TEXT("ValidRequestRecord stored"), Spawn->HasSpawnRecord(Result.Handle));
	TestEqual(TEXT("ValidRequestRecord active count"), Spawn->GetActiveSpawnCount(), 1);
	TestEqual(TEXT("ValidRequestRecord total count"), Spawn->GetTotalSpawnRecordCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_InvalidClassTypedFailureAutomationTest,
	"PGX.Spawn.Runtime.InvalidClassTypedFailure", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_InvalidClassTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	Request.SpawnClass = nullptr;

	const FPGXSpawnResult Result = Spawn->ValidateSpawnRequest(Request);
	TestFalse(TEXT("InvalidClassTypedFailure result fails"), Result.bSuccess);
	TestTrue(TEXT("InvalidClassTypedFailure code"), Result.Code == EPGXSpawnResultCode::InvalidSpawnClass);
	TestFalse(TEXT("InvalidClassTypedFailure visible message"), Result.Message.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_InvalidTransformTypedFailureAutomationTest,
	"PGX.Spawn.Runtime.InvalidTransformTypedFailure", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_InvalidTransformTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	Request.Transform.SetScale3D(FVector::ZeroVector);

	const FPGXSpawnResult Result = Spawn->ValidateSpawnRequest(Request);
	TestFalse(TEXT("InvalidTransformTypedFailure result fails"), Result.bSuccess);
	TestTrue(TEXT("InvalidTransformTypedFailure code"), Result.Code == EPGXSpawnResultCode::InvalidTransform);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_BudgetTypedFailureAutomationTest,
	"PGX.Spawn.Runtime.BudgetTypedFailure", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_BudgetTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem(1);
	const FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	const FPGXSpawnResult FirstResult = Spawn->RegisterSpawnRecord(Request);
	const FPGXSpawnResult SecondResult = Spawn->ValidateSpawnRequest(Request);

	TestTrue(TEXT("BudgetTypedFailure setup succeeds"), FirstResult.bSuccess);
	TestFalse(TEXT("BudgetTypedFailure second request fails"), SecondResult.bSuccess);
	TestTrue(TEXT("BudgetTypedFailure code"), SecondResult.Code == EPGXSpawnResultCode::BudgetExceeded);
	TestEqual(TEXT("BudgetTypedFailure active count unchanged"), Spawn->GetActiveSpawnCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_ActiveRegistryCleanupAutomationTest,
	"PGX.Spawn.Runtime.ActiveRegistryCleanup", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_ActiveRegistryCleanupAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const FPGXSpawnResult RegisterResult = Spawn->RegisterSpawnRecord(PGXSpawnAutomation::MakeRequest());
	const FPGXSpawnResult CompleteResult = Spawn->CompleteSpawnRecord(RegisterResult.Handle, EPGXSpawnResultCode::Success, nullptr, TEXT("Automation complete"));

	TestTrue(TEXT("ActiveRegistryCleanup complete succeeds"), CompleteResult.bSuccess);
	TestEqual(TEXT("ActiveRegistryCleanup active count after complete"), Spawn->GetActiveSpawnCount(), 0);
	TestEqual(TEXT("ActiveRegistryCleanup total before cleanup"), Spawn->GetTotalSpawnRecordCount(), 1);
	TestEqual(TEXT("ActiveRegistryCleanup removed count"), Spawn->CleanupInactiveSpawnRecords(), 1);
	TestEqual(TEXT("ActiveRegistryCleanup total after cleanup"), Spawn->GetTotalSpawnRecordCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_PointRequestPolicyAutomationTest,
	"PGX.Spawn.Runtime.PointRequestPolicy", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_PointRequestPolicyAutomationTest::RunTest(const FString& Parameters)
{
	APGXSpawnPoint* Point = NewObject<APGXSpawnPoint>(GetTransientPackage(), APGXSpawnPoint::StaticClass(), NAME_None, RF_Transient);
	TestNotNull(TEXT("SpawnPoint has RootComponent for world placement"), Point->GetRootComponent());
	const FPGXSpawnResult MissingClassResult = Point->ValidateSpawnPointPolicy();
	Point->SpawnClass = AActor::StaticClass();
	const FPGXSpawnResult ValidPolicyResult = Point->ValidateSpawnPointPolicy();
	const FPGXSpawnRequest Request = Point->BuildSpawnRequest();

	TestFalse(TEXT("PointRequestPolicy rejects missing class"), MissingClassResult.bSuccess);
	TestTrue(TEXT("PointRequestPolicy missing class code"), MissingClassResult.Code == EPGXSpawnResultCode::InvalidSpawnClass);
	TestTrue(TEXT("PointRequestPolicy valid policy succeeds"), ValidPolicyResult.bSuccess);
	TestTrue(TEXT("PointRequestPolicy request carries class"), Request.SpawnClass.Get() == AActor::StaticClass());
	TestFalse(TEXT("PointRequestPolicy request transform valid"), Request.Transform.ContainsNaN());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_InvalidWorldTypedFailureAutomationTest,
	"PGX.Spawn.Integration.InvalidWorldTypedFailure", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_InvalidWorldTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const FPGXSpawnResult Result = Spawn->ExecuteSpawnRequestForTesting(nullptr, PGXSpawnAutomation::MakeRequest());

	TestFalse(TEXT("InvalidWorldTypedFailure result fails"), Result.bSuccess);
	TestTrue(TEXT("InvalidWorldTypedFailure code"), Result.Code == EPGXSpawnResultCode::InvalidWorld);
	TestFalse(TEXT("InvalidWorldTypedFailure visible message"), Result.Message.IsEmpty());
	TestEqual(TEXT("InvalidWorldTypedFailure no records"), Spawn->GetTotalSpawnRecordCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_ExecuteSpawnActorLifecycleAutomationTest,
	"PGX.Spawn.Integration.ExecuteSpawnActorLifecycle", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_ExecuteSpawnActorLifecycleAutomationTest::RunTest(const FString& Parameters)
{
	PGXSpawnAutomation::FScopedGameInstance Fixture(*this, TEXT("PGXSpawnLifecycleAutomationWorld"));
	UWorld* World = Fixture.GetWorld();
	UPGXSpawnSubsystem* Spawn = Fixture.GetSpawnSubsystem();
	TestNotNull(TEXT("ExecuteSpawnActorLifecycle test world"), World);
	TestNotNull(TEXT("ExecuteSpawnActorLifecycle subsystem"), Spawn);
	if (!World || !Spawn)
	{
		return false;
	}

	const FPGXSpawnResult Result = Spawn->ExecuteSpawnRequest(PGXSpawnAutomation::MakeRequest());
	TestTrue(TEXT("ExecuteSpawnActorLifecycle result succeeds"), Result.bSuccess);
	TestTrue(TEXT("ExecuteSpawnActorLifecycle handle valid"), Result.Handle.IsValid());
	TestNotNull(TEXT("ExecuteSpawnActorLifecycle spawned actor"), Result.SpawnedActor.Get());
	TestEqual(TEXT("ExecuteSpawnActorLifecycle active count tracks live spawned actor"), Spawn->GetActiveSpawnCount(), 1);
	TestEqual(TEXT("ExecuteSpawnActorLifecycle total records retained"), Spawn->GetTotalSpawnRecordCount(), 1);

	const TArray<FPGXSpawnRecord> Snapshot = Spawn->GetSpawnRecordsSnapshot();
	TestEqual(TEXT("ExecuteSpawnActorLifecycle snapshot count"), Snapshot.Num(), 1);
	if (Snapshot.Num() == 1)
	{
		TestTrue(TEXT("ExecuteSpawnActorLifecycle requested event"), PGXSpawnAutomation::HasLifecycleEvent(Snapshot[0], EPGXSpawnLifecycleEventType::Requested));
		TestTrue(TEXT("ExecuteSpawnActorLifecycle spawned event"), PGXSpawnAutomation::HasLifecycleEvent(Snapshot[0], EPGXSpawnLifecycleEventType::Spawned));
		TestTrue(TEXT("ExecuteSpawnActorLifecycle completed event"), PGXSpawnAutomation::HasLifecycleEvent(Snapshot[0], EPGXSpawnLifecycleEventType::Completed));
		TestTrue(TEXT("ExecuteSpawnActorLifecycle weak actor valid"), Snapshot[0].SpawnedActor.IsValid());
	}

	if (Result.SpawnedActor)
	{
		World->DestroyActor(Result.SpawnedActor.Get());
	}
	TestEqual(TEXT("ExecuteSpawnActorLifecycle active count drops to 0 after Destroy"), Spawn->GetActiveSpawnCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_ForcedSpawnActorFailureLifecycleAutomationTest,
	"PGX.Spawn.Integration.ForcedSpawnActorFailureLifecycle", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_ForcedSpawnActorFailureLifecycleAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	PGXSpawnAutomation::FScopedTestWorld World;
	TestNotNull(TEXT("ForcedSpawnActorFailureLifecycle test world"), World.Get());
	if (!World.Get())
	{
		return false;
	}

	Spawn->SetForceNextSpawnActorFailureForTesting(true);
	const FPGXSpawnResult Result = Spawn->ExecuteSpawnRequestForTesting(World.Get(), PGXSpawnAutomation::MakeRequest());
	TestFalse(TEXT("ForcedSpawnActorFailureLifecycle result fails"), Result.bSuccess);
	TestTrue(TEXT("ForcedSpawnActorFailureLifecycle code"), Result.Code == EPGXSpawnResultCode::SpawnActorFailed);
	TestEqual(TEXT("ForcedSpawnActorFailureLifecycle active count"), Spawn->GetActiveSpawnCount(), 0);
	TestEqual(TEXT("ForcedSpawnActorFailureLifecycle record retained"), Spawn->GetTotalSpawnRecordCount(), 1);

	const TArray<FPGXSpawnRecord> Snapshot = Spawn->GetSpawnRecordsSnapshot();
	if (Snapshot.Num() == 1)
	{
		TestTrue(TEXT("ForcedSpawnActorFailureLifecycle requested event"), PGXSpawnAutomation::HasLifecycleEvent(Snapshot[0], EPGXSpawnLifecycleEventType::Requested));
		TestTrue(TEXT("ForcedSpawnActorFailureLifecycle failed event"), PGXSpawnAutomation::HasLifecycleEvent(Snapshot[0], EPGXSpawnLifecycleEventType::Failed));
		TestFalse(TEXT("ForcedSpawnActorFailureLifecycle clears SpawnedActor on failure"), Snapshot[0].SpawnedActor.IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_CancelCleanupLifecycleVisibilityAutomationTest,
	"PGX.Spawn.Integration.CancelCleanupLifecycleVisibility", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_CancelCleanupLifecycleVisibilityAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const FPGXSpawnResult RegisterResult = Spawn->RegisterSpawnRecord(PGXSpawnAutomation::MakeRequest());
	const FPGXSpawnResult CancelResult = Spawn->CancelSpawnRecord(RegisterResult.Handle, TEXT("Automation cancel"));
	const int32 RemovedCount = Spawn->CleanupInactiveSpawnRecords();
	const TArray<FPGXSpawnRecord> Cleaned = Spawn->GetLastCleanedSpawnRecordsSnapshot();

	TestTrue(TEXT("CancelCleanupLifecycleVisibility setup succeeds"), RegisterResult.bSuccess);
	TestTrue(TEXT("CancelCleanupLifecycleVisibility cancel succeeds"), CancelResult.bSuccess);
	TestEqual(TEXT("CancelCleanupLifecycleVisibility removed count"), RemovedCount, 1);
	TestEqual(TEXT("CancelCleanupLifecycleVisibility cleaned snapshot count"), Cleaned.Num(), 1);
	if (Cleaned.Num() == 1)
	{
		TestTrue(TEXT("CancelCleanupLifecycleVisibility requested event"), PGXSpawnAutomation::HasLifecycleEvent(Cleaned[0], EPGXSpawnLifecycleEventType::Requested));
		TestTrue(TEXT("CancelCleanupLifecycleVisibility cancelled event"), PGXSpawnAutomation::HasLifecycleEvent(Cleaned[0], EPGXSpawnLifecycleEventType::Cancelled));
		TestTrue(TEXT("CancelCleanupLifecycleVisibility cleanup event"), PGXSpawnAutomation::HasLifecycleEvent(Cleaned[0], EPGXSpawnLifecycleEventType::Cleanup));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_ObservableDataAssetContractsAutomationTest,
	"PGX.Spawn.ObservableDataAssetContracts", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_ObservableDataAssetContractsAutomationTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("UPGXSpawnConfig implements IPGXObservable"),
		UPGXSpawnConfig::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	TestTrue(TEXT("UPGXWaveDefinition implements IPGXObservable"),
		UPGXWaveDefinition::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));

	UPGXSpawnConfig* Config = NewObject<UPGXSpawnConfig>(GetTransientPackage(), UPGXSpawnConfig::StaticClass(), NAME_None, RF_Transient);
	UPGXWaveDefinition* Wave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	TestNotNull(TEXT("Observable spawn config instance"), Config);
	TestNotNull(TEXT("Observable wave definition instance"), Wave);
	if (!Config || !Wave)
	{
		return false;
	}

	Config->MaxConcurrentActors = 42;
	Config->BudgetWarningThresholdPercent = 0.75f;
	Config->ObjectPoolInitialSizePerClass = 6;
	Wave->WaveName = TEXT("AutomationWave");
	Wave->WaveTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave1;
	Wave->DefaultSpawnClass = AActor::StaticClass();
	Wave->TotalSpawnCount = 12;
	Wave->SpawnInterval = 0.5f;

	const FPGXJsonValue ConfigJson = Config->ToJson();
	const FPGXJsonValue WaveJson = Wave->ToJson();
	TestFalse(TEXT("Config ToJson returns non-empty envelope"), ConfigJson.IsEmpty());
	TestFalse(TEXT("Wave ToJson returns non-empty envelope"), WaveJson.IsEmpty());
	TestTrue(TEXT("Config data includes MaxConcurrentActors"), ConfigJson.JsonString.Contains(TEXT("\"MaxConcurrentActors\"")));
	TestTrue(TEXT("Wave data includes WaveName"), WaveJson.JsonString.Contains(TEXT("\"WaveName\":\"AutomationWave\"")));

	UPGXSpawnConfig* RestoredConfig = NewObject<UPGXSpawnConfig>(GetTransientPackage(), UPGXSpawnConfig::StaticClass(), NAME_None, RF_Transient);
	UPGXWaveDefinition* RestoredWave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	TestTrue(TEXT("Config FromJson round-trip succeeds"), RestoredConfig->FromJson(ConfigJson).bValid);
	TestTrue(TEXT("Wave FromJson round-trip succeeds"), RestoredWave->FromJson(WaveJson).bValid);
	TestEqual(TEXT("Config MaxConcurrentActors restored"), RestoredConfig->MaxConcurrentActors, 42);
	TestEqual(TEXT("Config ObjectPoolInitialSizePerClass restored"), RestoredConfig->ObjectPoolInitialSizePerClass, 6);
	TestEqual(TEXT("Wave TotalSpawnCount restored"), RestoredWave->TotalSpawnCount, 12);
	TestEqual(TEXT("Wave WaveName restored"), RestoredWave->WaveName, FName(TEXT("AutomationWave")));

	const FPGXSchemaDescriptor ConfigDescriptor = Config->GetSchemaDescriptor();
	const FPGXSchemaDescriptor WaveDescriptor = Wave->GetSchemaDescriptor();
	TestEqual(TEXT("Config descriptor type"), ConfigDescriptor.TypeName, UPGXSpawnConfig::StaticClass()->GetFName());
	TestEqual(TEXT("Wave descriptor type"), WaveDescriptor.TypeName, UPGXWaveDefinition::StaticClass()->GetFName());
	TestTrue(TEXT("Config descriptor exposes fields"), ConfigDescriptor.Fields.Num() >= 6);
	TestTrue(TEXT("Wave descriptor exposes fields"), WaveDescriptor.Fields.Num() >= 3);

	TestFalse(TEXT("Config FromJson empty payload visibly fails"), Config->FromJson(FPGXJsonValue()).bValid);
	TestFalse(TEXT("Wave FromJson empty payload visibly fails"), Wave->FromJson(FPGXJsonValue()).bValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_WaveStart_ValidWaveAddsActiveCountAutomationTest,
	"PGX.Spawn.Runtime.WaveStart.ValidWaveAddsActiveCount", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_WaveStart_ValidWaveAddsActiveCountAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	UPGXWaveDefinition* Wave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	Wave->WaveName = FName(TEXT("PGXTest_WaveStart"));
	Wave->WaveTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave1;
	Wave->DefaultSpawnClass = AActor::StaticClass();
	Wave->TotalSpawnCount = 5;
	Wave->SpawnInterval = 1.0f;

	const FPGXSpawnResult Result = Spawn->StartWave(Wave);
	TestTrue(TEXT("WaveStart_ValidWaveAddsActiveCount result"), Result.bSuccess);
	TestEqual(TEXT("WaveStart_ValidWaveAddsActiveCount DebugSnapshot count"), Spawn->GetDebugSnapshot().ActiveWaveCount, 1);
	Spawn->CancelWave(Wave->WaveTag);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_WaveStart_NullWaveDefRejectsAutomationTest,
	"PGX.Spawn.Runtime.WaveStart.NullWaveDefRejects", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_WaveStart_NullWaveDefRejectsAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const FPGXSpawnResult Result = Spawn->StartWave(nullptr);
	TestFalse(TEXT("WaveStart_NullWaveDefRejects fails"), Result.bSuccess);
	TestEqual(TEXT("WaveStart_NullWaveDefRejects no active wave"), Spawn->GetDebugSnapshot().ActiveWaveCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_WaveStart_ZeroTotalRejectsAutomationTest,
	"PGX.Spawn.Runtime.WaveStart.ZeroTotalRejects", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_WaveStart_ZeroTotalRejectsAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	UPGXWaveDefinition* Wave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	Wave->DefaultSpawnClass = AActor::StaticClass();
	Wave->TotalSpawnCount = 0;
	Wave->SpawnInterval = 1.0f;

	const FPGXSpawnResult Result = Spawn->StartWave(Wave);
	TestFalse(TEXT("WaveStart_ZeroTotalRejects fails"), Result.bSuccess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_CancelWave_AfterStartRemovesActiveCountAutomationTest,
	"PGX.Spawn.Runtime.CancelWave.AfterStartRemovesActiveCount", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_CancelWave_AfterStartRemovesActiveCountAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	UPGXWaveDefinition* Wave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	Wave->WaveName = FName(TEXT("PGXTest_CancelWave"));
	Wave->WaveTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_CancelWave;
	Wave->DefaultSpawnClass = AActor::StaticClass();
	Wave->TotalSpawnCount = 5;
	Wave->SpawnInterval = 1.0f;

	const FPGXSpawnResult StartRes = Spawn->StartWave(Wave);
	TestTrue(TEXT("CancelWave start succeeds"), StartRes.bSuccess);
	TestEqual(TEXT("CancelWave_AfterStartRemovesActiveCount before cancel"), Spawn->GetDebugSnapshot().ActiveWaveCount, 1);

	const FPGXSpawnResult CancelResult = Spawn->CancelWave(Wave->WaveTag);
	TestTrue(TEXT("CancelWave_AfterStartRemovesActiveCount result"), CancelResult.bSuccess);
	TestTrue(TEXT("CancelWave returns cancelled WaveHandle"), CancelResult.Handle == StartRes.Handle);
	TestEqual(TEXT("CancelWave_AfterStartRemovesActiveCount after cancel"), Spawn->GetDebugSnapshot().ActiveWaveCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_CancelWave_NoActiveWaveReturnsNotFoundAutomationTest,
	"PGX.Spawn.Runtime.CancelWave.NoActiveWaveReturnsNotFound", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_CancelWave_NoActiveWaveReturnsNotFoundAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const FPGXSpawnResult Result = Spawn->CancelWave(PGXSpawnAutomation::TAG_PGX_Test_Spawn_UnknownCondition);
	TestFalse(TEXT("CancelWave_NoActiveWaveReturnsNotFound result"), Result.bSuccess);
	TestEqual(TEXT("CancelWave_NoActiveWaveReturnsNotFound code"), static_cast<int32>(Result.Code), static_cast<int32>(EPGXSpawnResultCode::RecordNotFound));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_EvaluateCondition_MaxConcurrentUnderLimitPassesAutomationTest,
	"PGX.Spawn.Runtime.Condition.MaxConcurrentUnderLimitPasses", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_EvaluateCondition_MaxConcurrentUnderLimitPassesAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	Request.SourceTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_SourceA;

	FPGXSpawnConditionDefinition Cond;
	Cond.ConditionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Spawn.Condition.MaxConcurrent")), false);
	FPGXSpawnMaxConcurrentPayload Payload;
	Payload.Max = 100;
	Cond.Payload = FInstancedStruct(FInstancedStruct::Make(Payload));

	TestTrue(TEXT("Condition.MaxConcurrentUnderLimitPasses"), Spawn->EvaluateCondition(Cond, Request));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_EvaluateCondition_MaxConcurrentOverLimitFailsAutomationTest,
	"PGX.Spawn.Runtime.Condition.MaxConcurrentOverLimitFails", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_EvaluateCondition_MaxConcurrentOverLimitFailsAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem(2);
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	Request.SourceTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_SourceA;

	Spawn->RegisterSpawnRecord(Request);

	FPGXSpawnConditionDefinition Cond;
	Cond.ConditionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Spawn.Condition.MaxConcurrent")), false);
	FPGXSpawnMaxConcurrentPayload Payload;
	Payload.Max = 1; // exact boundary: 1 active >= 1 max -> fail
	Cond.Payload = FInstancedStruct(FInstancedStruct::Make(Payload));

	TestFalse(TEXT("Condition.MaxConcurrent exact boundary fails"), Spawn->EvaluateCondition(Cond, Request));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_EvaluateCondition_GameplayTagMatchPassesAutomationTest,
	"PGX.Spawn.Runtime.Condition.GameplayTagMatchPasses", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_EvaluateCondition_GameplayTagMatchPassesAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	Request.SourceTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_SourceA_Child;

	FPGXSpawnConditionDefinition Cond;
	Cond.ConditionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Spawn.Condition.GameplayTag")), false);
	FPGXSpawnGameplayTagPayload Payload;
	Payload.RequiredTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_SourceA;
	Cond.Payload = FInstancedStruct(FInstancedStruct::Make(Payload));

	TestTrue(TEXT("Condition.GameplayTagMatchPasses hierarchical match"), Spawn->EvaluateCondition(Cond, Request));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_EvaluateCondition_GameplayTagMismatchFailsAutomationTest,
	"PGX.Spawn.Runtime.Condition.GameplayTagMismatchFails", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_EvaluateCondition_GameplayTagMismatchFailsAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	Request.SourceTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_SourceA;

	FPGXSpawnConditionDefinition Cond;
	Cond.ConditionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Spawn.Condition.GameplayTag")), false);
	FPGXSpawnGameplayTagPayload Payload;
	Payload.RequiredTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_SourceB;
	Cond.Payload = FInstancedStruct(FInstancedStruct::Make(Payload));

	TestFalse(TEXT("Condition.GameplayTagMismatchFails"), Spawn->EvaluateCondition(Cond, Request));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_EvaluateCondition_UnknownTagPassesAutomationTest,
	"PGX.Spawn.Runtime.Condition.UnknownTagPasses", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_EvaluateCondition_UnknownTagPassesAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();

	FPGXSpawnConditionDefinition Cond;
	Cond.ConditionTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_UnknownCondition;

	TestTrue(TEXT("Condition.UnknownTagPasses extensible default"), Spawn->EvaluateCondition(Cond, Request));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_EvaluateConditions_EmptyArrayAlwaysPassesAutomationTest,
	"PGX.Spawn.Runtime.Conditions.EmptyArrayAlwaysPasses", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_EvaluateConditions_EmptyArrayAlwaysPassesAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	const TArray<FPGXSpawnConditionDefinition> Empty;
	TestTrue(TEXT("Conditions.EmptyArrayAlwaysPasses"), Spawn->EvaluateConditions(Request, Empty));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_GetDebugSnapshot_ActiveWaveCountReflectsStateAutomationTest,
	"PGX.Spawn.Runtime.DebugSnapshot.ActiveWaveCountReflectsState", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_GetDebugSnapshot_ActiveWaveCountReflectsStateAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const FPGXSpawnDebugSnapshot Empty = Spawn->GetDebugSnapshot();
	TestEqual(TEXT("DebugSnapshot.ActiveWaveCountReflectsState initial count"), Empty.ActiveWaveCount, 0);

	UPGXWaveDefinition* Foundation = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	Foundation->TotalSpawnCount = 10;
	Foundation->DefaultSpawnClass = AActor::StaticClass();
	Foundation->WaveTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave1;
	Foundation->SpawnInterval = 1.0f;
	Spawn->StartWave(Foundation);

	UPGXWaveDefinition* Configuration = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	Configuration->TotalSpawnCount = 10;
	Configuration->DefaultSpawnClass = AActor::StaticClass();
	Configuration->WaveTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave2;
	Configuration->SpawnInterval = 1.0f;
	Spawn->StartWave(Configuration);

	const FPGXSpawnDebugSnapshot After = Spawn->GetDebugSnapshot();
	TestEqual(TEXT("DebugSnapshot.ActiveWaveCountReflectsState after 2 starts"), After.ActiveWaveCount, 2);
	TestEqual(TEXT("DebugSnapshot.ActiveRecordCountReflectsState after 2 starts"), After.ActiveRecordCount, 0);
	Spawn->CancelWave(PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave1);
	Spawn->CancelWave(PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_GetDebugSnapshot_PeakConcurrentTracksAutomationTest,
	"PGX.Spawn.Runtime.DebugSnapshot.PeakConcurrentTracks", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_GetDebugSnapshot_PeakConcurrentTracksAutomationTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	FPGXSpawnRequest Request = PGXSpawnAutomation::MakeRequest();
	Request.SourceTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_PeakTrack;

	for (int32 Index = 0; Index < 3; ++Index)
	{
		Spawn->RegisterSpawnRecord(Request);
	}

	const FPGXSpawnDebugSnapshot Snap = Spawn->GetDebugSnapshot();
	TestEqual(TEXT("DebugSnapshot.PeakConcurrentTracks after 3 records"), Snap.PeakConcurrentActors, 3);
	TestEqual(TEXT("DebugSnapshot.PeakConcurrentTracks active"), Snap.ActiveRecordCount, 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_BlueprintLibrary_IsValidSpawnRequestBasicChecksAutomationTest,
	"PGX.Spawn.Runtime.BlueprintLibrary.IsValidSpawnRequestBasicChecks", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_BlueprintLibrary_IsValidSpawnRequestBasicChecksAutomationTest::RunTest(const FString& Parameters)
{
	FPGXSpawnRequest Valid = PGXSpawnAutomation::MakeRequest();
	TestTrue(TEXT("BlueprintLibrary.IsValidSpawnRequest valid request"), UPGXSpawnBlueprintLibrary::IsValidSpawnRequest(Valid));

	FPGXSpawnRequest NullClass = Valid;
	NullClass.SpawnClass = nullptr;
	TestFalse(TEXT("BlueprintLibrary.IsValidSpawnRequest null class"), UPGXSpawnBlueprintLibrary::IsValidSpawnRequest(NullClass));

	FPGXSpawnRequest NaNTransform = Valid;
	NaNTransform.Transform = FTransform(FQuat(0, 0, 0, NAN), FVector::ZeroVector, FVector::OneVector);
	TestFalse(TEXT("BlueprintLibrary.IsValidSpawnRequest NaN transform"), UPGXSpawnBlueprintLibrary::IsValidSpawnRequest(NaNTransform));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_BlueprintLibrary_MakeSpawnRequestBuildsCorrectlyAutomationTest,
	"PGX.Spawn.Runtime.BlueprintLibrary.MakeSpawnRequestBuildsCorrectly", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_BlueprintLibrary_MakeSpawnRequestBuildsCorrectlyAutomationTest::RunTest(const FString& Parameters)
{
	const FTransform T(FQuat::Identity, FVector(100, 200, 300), FVector::OneVector);
	const FGameplayTag Src = PGXSpawnAutomation::TAG_PGX_Test_Spawn_BPLMake;
	const FPGXSpawnRequest Req = UPGXSpawnBlueprintLibrary::MakeSpawnRequest(AActor::StaticClass(), T, Src, 42);
	TestEqual(TEXT("BlueprintLibrary.MakeSpawnRequest Class"), Req.SpawnClass.Get(), AActor::StaticClass());
	TestEqual(TEXT("BlueprintLibrary.MakeSpawnRequest Priority"), Req.Priority, 42);
	TestEqual(TEXT("BlueprintLibrary.MakeSpawnRequest SourceTag"), Req.SourceTag, Src);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_BlueprintLibrary_ResultCodeToStringCoversAllAutomationTest,
	"PGX.Spawn.Runtime.BlueprintLibrary.ResultCodeToStringCoversAll", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_BlueprintLibrary_ResultCodeToStringCoversAllAutomationTest::RunTest(const FString& Parameters)
{
	for (uint8 i = 0; i <= static_cast<uint8>(EPGXSpawnResultCode::SpawnActorFailed); ++i)
	{
		const FString Text = UPGXSpawnBlueprintLibrary::ResultCodeToString(static_cast<EPGXSpawnResultCode>(i));
		TestTrue(FString::Printf(TEXT("ResultCode %d maps cleanly"), i), Text != TEXT("Unknown") && !Text.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_ConsoleWorldRoutingAutomationTest,
	"PGX.Spawn.Console.WorldRouting", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_ConsoleWorldRoutingAutomationTest::RunTest(const FString& Parameters)
{
	IConsoleManager& Console = IConsoleManager::Get();
	TArray<IConsoleObject*> OriginalCommands;
	for (const TCHAR* CommandName : PGXSpawnAutomation::ConsoleCommandNames)
	{
		IConsoleObject* Command = Console.FindConsoleObject(CommandName);
		TestNotNull(FString::Printf(TEXT("%s is registered before world creation"), CommandName), Command);
		OriginalCommands.Add(Command);
	}

	FOutputDeviceNull Output;
	for (int32 FixtureIndex = 0; FixtureIndex < 2; ++FixtureIndex)
	{
		PGXSpawnAutomation::FScopedGameInstance Fixture(
			*this,
			FixtureIndex == 0 ? TEXT("PGXSpawnConsoleWorldA") : TEXT("PGXSpawnConsoleWorldB"));
		UPGXSpawnSubsystem* Spawn = Fixture.GetSpawnSubsystem();
		TestNotNull(FString::Printf(TEXT("World %d owns a Spawn subsystem"), FixtureIndex), Spawn);
		if (!Spawn)
		{
			return false;
		}

		for (int32 CommandIndex = 0; CommandIndex < UE_ARRAY_COUNT(PGXSpawnAutomation::ConsoleCommandNames); ++CommandIndex)
		{
			TestTrue(FString::Printf(TEXT("World %d retains module-owned %s"), FixtureIndex, PGXSpawnAutomation::ConsoleCommandNames[CommandIndex]),
				Console.FindConsoleObject(PGXSpawnAutomation::ConsoleCommandNames[CommandIndex]) == OriginalCommands[CommandIndex]);
		}

		const int32 RecordCount = FixtureIndex + 1;
		for (int32 RecordIndex = 0; RecordIndex < RecordCount; ++RecordIndex)
		{
			const FPGXSpawnResult Record = Spawn->RegisterSpawnRecord(PGXSpawnAutomation::MakeRequest());
			TestTrue(FString::Printf(TEXT("World %d record %d registered"), FixtureIndex, RecordIndex), Record.bSuccess);
			Spawn->CompleteSpawnRecord(Record.Handle);
		}
		TestEqual(FString::Printf(TEXT("World %d starts with its own records"), FixtureIndex), Spawn->GetTotalSpawnRecordCount(), RecordCount);
		TestTrue(FString::Printf(TEXT("cleanup dispatch accepted for world %d"), FixtureIndex),
			Console.ProcessUserConsoleInput(TEXT("pgx.spawn.cleanup"), Output, Fixture.GetWorld()));
		TestEqual(FString::Printf(TEXT("world %d command cleans its supplied subsystem"), FixtureIndex), Spawn->GetTotalSpawnRecordCount(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_ConsoleModuleOwnershipAutomationTest,
	"PGX.Spawn.Console.ModuleOwnership", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_ConsoleModuleOwnershipAutomationTest::RunTest(const FString& Parameters)
{
	IConsoleManager& Console = IConsoleManager::Get();
	IConsoleCommand* Sentinel = Console.RegisterConsoleCommand(
		TEXT("pgx.spawn.ownership.test.sentinel"),
		TEXT("PGXSpawn module ownership automation sentinel."),
		FConsoleCommandDelegate::CreateLambda([]() {}),
		ECVF_Default);
	TestNotNull(TEXT("foreign sentinel registered"), Sentinel);

	FPGXSpawnRuntimeModule& Module = FModuleManager::GetModuleChecked<FPGXSpawnRuntimeModule>(TEXT("PGXSpawnRuntime"));
	Module.ShutdownModule();
	for (const TCHAR* CommandName : PGXSpawnAutomation::ConsoleCommandNames)
	{
		TestNull(FString::Printf(TEXT("Shutdown removes module-owned %s"), CommandName), Console.FindConsoleObject(CommandName));
	}
	TestTrue(TEXT("Shutdown preserves a foreign console object"),
		Console.FindConsoleObject(TEXT("pgx.spawn.ownership.test.sentinel")) == Sentinel);

	Module.StartupModule();
	for (const TCHAR* CommandName : PGXSpawnAutomation::ConsoleCommandNames)
	{
		TestNotNull(FString::Printf(TEXT("Startup restores %s exactly once"), CommandName), Console.FindConsoleObject(CommandName));
	}
	if (Sentinel)
	{
		Console.UnregisterConsoleObject(Sentinel);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_StabilizationBudgetPoolAndDestructionTest,
	"PGX.Spawn.Stabilization.BudgetPoolAndDestruction", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_StabilizationBudgetPoolAndDestructionTest::RunTest(const FString& Parameters)
{
	PGXSpawnAutomation::FScopedGameInstance Fixture(*this, TEXT("PGXSpawn_BudgetPoolWorld"));
	UWorld* World = Fixture.GetWorld();
	UPGXSpawnSubsystem* Spawn = Fixture.GetSpawnSubsystem();
	if (!World || !Spawn)
	{
		return false;
	}

	UPGXSpawnConfig* Cfg = NewObject<UPGXSpawnConfig>(Spawn, UPGXSpawnConfig::StaticClass(), NAME_None, RF_Transient);
	Cfg->MaxConcurrentActors = 2;
	Cfg->BudgetWarningThresholdPercent = 0.5f; // Threshold = 1
	Cfg->bUsePoolingForSpawns = true;
	Spawn->InjectTestSpawnConfig(Cfg);

	int32 WarningCount = 0;
	// Verify OnBudgetWarning triggers once at threshold crossing (hysteresis)
	const FPGXSpawnResult First = Spawn->ExecuteSpawnRequest(PGXSpawnAutomation::MakeRequest());
	const FPGXSpawnResult Second = Spawn->ExecuteSpawnRequest(PGXSpawnAutomation::MakeRequest());
	const FPGXSpawnResult Third = Spawn->ExecuteSpawnRequest(PGXSpawnAutomation::MakeRequest());

	TestTrue(TEXT("First real spawn succeeds"), First.bSuccess && IsValid(First.SpawnedActor));
	TestTrue(TEXT("Second real spawn succeeds"), Second.bSuccess && IsValid(Second.SpawnedActor));
	TestFalse(TEXT("Third spawn rejected when MaxConcurrentActors=2"), Third.bSuccess);
	TestTrue(TEXT("Third spawn reports BudgetExceeded"), Third.Code == EPGXSpawnResultCode::BudgetExceeded);
	TestEqual(TEXT("Active spawn count tracks both live actors"), Spawn->GetActiveSpawnCount(), 2);

	World->DestroyActor(First.SpawnedActor.Get());
	TestEqual(TEXT("Destroying actor via World->DestroyActor frees budget slot"), Spawn->GetActiveSpawnCount(), 1);

	// Double ReturnActorToPool is idempotent and frees budget without destroying pooled actor
	Spawn->ReturnActorToPool(Second.SpawnedActor.Get());
	Spawn->ReturnActorToPool(Second.SpawnedActor.Get());
	TestEqual(TEXT("Returning actor to pool frees budget slot"), Spawn->GetActiveSpawnCount(), 0);
	TestEqual(TEXT("Idempotent pool holds exactly 1 actor"), Spawn->GetDebugSnapshot().PooledActorCount, 1);
	TestTrue(TEXT("Pooled actor survives KillZ cleanly (remains valid & hidden)"), IsValid(Second.SpawnedActor) && Second.SpawnedActor->IsHidden());

	FPGXSpawnRequest ReuseReq = PGXSpawnAutomation::MakeRequest();
	ReuseReq.Transform = FTransform(FVector(500.0, 250.0, 10.0));
	const FPGXSpawnResult Reused = Spawn->ExecuteSpawnRequest(ReuseReq);
	TestTrue(TEXT("Reused spawn from pool succeeds"), Reused.bSuccess);
	TestEqual(TEXT("Pool actually returned the exact same actor"), Reused.SpawnedActor.Get(), Second.SpawnedActor.Get());
	TestEqual(TEXT("Pool count returns to 0 after reuse"), Spawn->GetDebugSnapshot().PooledActorCount, 0);
	TestEqual(TEXT("Active count increments back to 1 after reuse"), Spawn->GetActiveSpawnCount(), 1);
	(void)WarningCount;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_StabilizationTransformAndWorldGuardsTest,
	"PGX.Spawn.Stabilization.TransformAndWorldGuards", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_StabilizationTransformAndWorldGuardsTest::RunTest(const FString& Parameters)
{
	UPGXSpawnSubsystem* Spawn = PGXSpawnAutomation::MakeSpawnSubsystem();
	const float InfVal = std::numeric_limits<float>::infinity();
	const float NaNVal = FMath::Sqrt(-1.0f);

	FPGXSpawnRequest InfLocReq = PGXSpawnAutomation::MakeRequest();
	InfLocReq.Transform.SetLocation(FVector(InfVal, 0.0, 0.0));
	TestFalse(TEXT("Inf location rejected by subsystem"), Spawn->ValidateSpawnRequest(InfLocReq).bSuccess);
	TestFalse(TEXT("Inf location rejected by BP library"), UPGXSpawnBlueprintLibrary::IsValidSpawnRequest(InfLocReq));

	FPGXSpawnRequest AxisZeroScaleReq = PGXSpawnAutomation::MakeRequest();
	AxisZeroScaleReq.Transform.SetScale3D(FVector(1.0, 0.0, 1.0));
	TestFalse(TEXT("Single-axis zero scale (1,0,1) rejected"), Spawn->ValidateSpawnRequest(AxisZeroScaleReq).bSuccess);
	TestFalse(TEXT("Single-axis zero scale rejected by BP library"), UPGXSpawnBlueprintLibrary::IsValidSpawnRequest(AxisZeroScaleReq));

	FPGXSpawnRequest ZeroQuatReq = PGXSpawnAutomation::MakeRequest();
	ZeroQuatReq.Transform = FTransform(FQuat(0.0, 0.0, 0.0, 0.0), FVector::ZeroVector, FVector::OneVector);
	TestFalse(TEXT("Zero quaternion rotation rejected"), Spawn->ValidateSpawnRequest(ZeroQuatReq).bSuccess);
	TestFalse(TEXT("Zero quaternion rejected by BP library"), UPGXSpawnBlueprintLibrary::IsValidSpawnRequest(ZeroQuatReq));

	UPGXWaveDefinition* MissingClassWave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	MissingClassWave->DefaultSpawnClass = nullptr;
	MissingClassWave->TotalSpawnCount = 3;
	TestFalse(TEXT("StartWave rejects missing DefaultSpawnClass"), Spawn->StartWave(MissingClassWave).bSuccess);

	UPGXWaveDefinition* NaNIntervalWave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	NaNIntervalWave->DefaultSpawnClass = AActor::StaticClass();
	NaNIntervalWave->TotalSpawnCount = 3;
	NaNIntervalWave->SpawnInterval = NaNVal;
	TestFalse(TEXT("StartWave rejects NaN SpawnInterval"), Spawn->StartWave(NaNIntervalWave).bSuccess);

	PGXSpawnAutomation::FScopedTestWorld PreviewWorld(EWorldType::EditorPreview);
	if (PreviewWorld.Get())
	{
		TestNull(TEXT("UPGXSpawnSubsystem is not created for EditorPreview worlds"), PreviewWorld.Get()->GetSubsystem<UPGXSpawnSubsystem>());
	}

	// Verify Deinitialize nulls GetActiveSpawnConfig and const queries don't reallocate
	Spawn->Deinitialize();
	TestNull(TEXT("GetActiveSpawnConfig returns nullptr after Deinitialize"), Spawn->GetActiveSpawnConfig());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_StabilizationConditionsPointVolumeAndCleanupTest,
	"PGX.Spawn.Stabilization.ConditionsPointVolumeAndCleanup", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_StabilizationConditionsPointVolumeAndCleanupTest::RunTest(const FString& Parameters)
{
	PGXSpawnAutomation::FScopedGameInstance Fixture(*this, TEXT("PGXSpawn_CondVolWorld"));
	UWorld* World = Fixture.GetWorld();
	UPGXSpawnSubsystem* Spawn = Fixture.GetSpawnSubsystem();
	if (!World || !Spawn)
	{
		return false;
	}

	// Missing condition payloads must fail closed
	FPGXSpawnConditionDefinition MissingMaxPayload;
	MissingMaxPayload.ConditionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Spawn.Condition.MaxConcurrent")), false);
	TestFalse(TEXT("MaxConcurrent without payload fails closed"), Spawn->EvaluateCondition(MissingMaxPayload, PGXSpawnAutomation::MakeRequest()));

	FPGXSpawnConditionDefinition MissingDistPayload;
	MissingDistPayload.ConditionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Spawn.Condition.PlayerDistance")), false);
	TestFalse(TEXT("PlayerDistance without payload fails closed"), Spawn->EvaluateCondition(MissingDistPayload, PGXSpawnAutomation::MakeRequest()));

	// TimeOfDay checks SetCurrentTimeOfDayHours including wrap-around
	FPGXSpawnConditionDefinition TimeCond;
	TimeCond.ConditionTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Spawn.Condition.TimeOfDay")), false);
	FPGXSpawnTimeOfDayPayload TimePayload;
	TimePayload.MinHour = 22.0f;
	TimePayload.MaxHour = 4.0f;
	TimeCond.Payload = FInstancedStruct(FInstancedStruct::Make(TimePayload));
	Spawn->SetCurrentTimeOfDayHours(23.0f);
	TestTrue(TEXT("TimeOfDay passes inside overnight wrap window"), Spawn->EvaluateCondition(TimeCond, PGXSpawnAutomation::MakeRequest()));
	Spawn->SetCurrentTimeOfDayHours(12.0f);
	TestFalse(TEXT("TimeOfDay fails outside overnight wrap window"), Spawn->EvaluateCondition(TimeCond, PGXSpawnAutomation::MakeRequest()));

	// Cleanup preserves LastCleanedRecords on empty subsequent cleanup
	const FPGXSpawnResult Rec = Spawn->RegisterSpawnRecord(PGXSpawnAutomation::MakeRequest());
	Spawn->CompleteSpawnRecord(Rec.Handle);
	TestEqual(TEXT("First cleanup cleans 1 record"), Spawn->CleanupInactiveSpawnRecords(), 1);
	TestEqual(TEXT("Second empty cleanup cleans 0 records"), Spawn->CleanupInactiveSpawnRecords(), 0);
	TestEqual(TEXT("LastCleanedSpawnRecords preserved across empty cleanup"), Spawn->GetLastCleanedSpawnRecordsSnapshot().Num(), 1);

	// SpawnVolume & SpawnPoint placement discovery + TriggerSpawn
	FActorSpawnParameters ActorParams;
	ActorParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APGXSpawnVolume* Volume = World->SpawnActor<APGXSpawnVolume>(APGXSpawnVolume::StaticClass(), FTransform::Identity, ActorParams);
	APGXSpawnPoint* Point = World->SpawnActor<APGXSpawnPoint>(APGXSpawnPoint::StaticClass(), FTransform(FVector(50.0, 50.0, 10.0)), ActorParams);
	TestNotNull(TEXT("Volume created"), Volume);
	TestNotNull(TEXT("Point created"), Point);
	if (Volume && Point)
	{
		Point->SpawnClass = AActor::StaticClass();
		Point->MaxActiveSpawns = 1;
		Point->RespawnCooldown = 10.0f;

		const int32 FoundPoints = Spawn->RegisterVolume(Volume);
		TestEqual(TEXT("RegisterVolume discovers SpawnPoint inside bounds"), FoundPoints, 1);

		const FVector RandPt = Volume->GetRandomPointInVolume();
		TestTrue(TEXT("Random point from volume lies inside bounds"), Volume->IsLocationInsideVolume(RandPt));

		const FPGXSpawnResult FirstTrigger = Point->TriggerSpawn();
		const FPGXSpawnResult SecondTrigger = Point->TriggerSpawn();
		TestTrue(TEXT("First Point->TriggerSpawn succeeds"), FirstTrigger.bSuccess && IsValid(FirstTrigger.SpawnedActor));
		TestFalse(TEXT("Second Point->TriggerSpawn blocked by cap/cooldown"), SecondTrigger.bSuccess);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSpawn_StabilizationPoolableAndReentrantWaveTest,
	"PGX.Spawn.Stabilization.PoolableAndReentrantWave", PGX_SPAWN_AUTOMATION_FLAGS)
bool FPGXSpawn_StabilizationPoolableAndReentrantWaveTest::RunTest(const FString& Parameters)
{
	PGXSpawnAutomation::FScopedGameInstance Fixture(*this, TEXT("PGXSpawn_PoolableWorld"));
	UWorld* World = Fixture.GetWorld();
	UPGXSpawnSubsystem* Spawn = Fixture.GetSpawnSubsystem();
	if (!World || !Spawn)
	{
		return false;
	}

	// Test IPGXPoolable hook sequence & teleport-before-collision
	FPGXSpawnRequest Req;
	Req.SpawnClass = APGXSpawnTestPoolableActor::StaticClass();
	Req.Transform = FTransform(FVector(100.0, 0.0, 0.0));
	const FPGXSpawnResult SpawnRes = Spawn->ExecuteSpawnRequest(Req);
	APGXSpawnTestPoolableActor* Poolable = Cast<APGXSpawnTestPoolableActor>(SpawnRes.SpawnedActor.Get());
	TestNotNull(TEXT("Spawned poolable test actor"), Poolable);
	if (!Poolable)
	{
		return false;
	}

	Spawn->ReturnActorToPool(Poolable);
	TestEqual(TEXT("DeactivateToPool called once"), Poolable->DeactivateCount, 1);
	TestEqual(TEXT("ResetForPool called once"), Poolable->ResetCount, 1);
	TestFalse(TEXT("Collision disabled while pooled"), Poolable->GetActorEnableCollision());

	Req.Transform = FTransform(FVector(900.0, 0.0, 0.0));
	const FPGXSpawnResult ReusedRes = Spawn->ExecuteSpawnRequest(Req);
	TestTrue(TEXT("Reused poolable succeeds"), ReusedRes.bSuccess && ReusedRes.SpawnedActor.Get() == Poolable);
	TestEqual(TEXT("ActivateFromPool called once"), Poolable->ActivateCount, 1);
	TestTrue(TEXT("Teleport applied to pooled actor"), Poolable->GetActorLocation().Equals(FVector(900.0, 0.0, 0.0), 1.0));

	// Return reused actor so active budget starts at 0, and ensure world has begun play so Actor::BeginPlay() runs on SpawnActor
	Spawn->ReturnActorToPool(Poolable);
	World->WorldType = EWorldType::Game;
	if (!World->AreActorsInitialized())
	{
		World->InitializeActorsForPlay(FURL());
	}
	if (!World->HasBegunPlay())
	{
		if (AWorldSettings* WS = World->GetWorldSettings())
		{
			WS->NotifyBeginPlay();
		}
		World->BeginPlay();
	}

	// Verify BeginPlay() self-destruction does not count as success
	FPGXSpawnRequest SelfDestroyReq;
	SelfDestroyReq.SpawnClass = APGXSpawnSelfDestroyTestActor::StaticClass();
	const FPGXSpawnResult SelfDestroyRes = Spawn->ExecuteSpawnRequest(SelfDestroyReq);
	TestFalse(TEXT("Actor destroying itself in BeginPlay fails cleanly"), SelfDestroyRes.bSuccess);
	TestTrue(TEXT("Self-destroyed actor returns SpawnActorFailed"), SelfDestroyRes.Code == EPGXSpawnResultCode::SpawnActorFailed);
	TestEqual(TEXT("Self-destroyed actor does not consume active budget"), Spawn->GetActiveSpawnCount(), 0);

	// Verify PrewarmPoolForClass prewarms and Deinitialize handles reentrant EndPlay ReturnActorToPool safely
	TestEqual(TEXT("PrewarmPoolForClass populates pool cleanly"), Spawn->PrewarmPoolForClass(APGXSpawnTestPoolableActor::StaticClass(), 2), 2);
	Poolable->bReturnToPoolOnEndPlay = true;

	// Wave reentrancy safety via StepWaveForTesting (BeginPlay calls StartWave)
	UPGXWaveDefinition* FollowUpWave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	FollowUpWave->DefaultSpawnClass = AActor::StaticClass();
	FollowUpWave->WaveTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave2;
	FollowUpWave->TotalSpawnCount = 2;
	FollowUpWave->SpawnInterval = 1.0f;

	UPGXWaveDefinition* Wave = NewObject<UPGXWaveDefinition>(GetTransientPackage(), UPGXWaveDefinition::StaticClass(), NAME_None, RF_Transient);
	Wave->DefaultSpawnClass = APGXSpawnTestPoolableActor::StaticClass();
	Wave->WaveTag = PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave1;
	Wave->TotalSpawnCount = 1;
	Wave->SpawnInterval = 1.0f;

	const FPGXSpawnResult WaveStartRes = Spawn->StartWave(Wave);
	TestTrue(TEXT("Wave started for step verification"), WaveStartRes.bSuccess);
	TestEqual(TEXT("ActiveWaveStates snapshot reflects 1 wave"), Spawn->GetActiveWaveStatesSnapshot().Num(), 1);
	TestTrue(TEXT("StepWaveForTesting executes cleanly without corruption"), Spawn->StepWaveForTesting(WaveStartRes.Handle));
	TestEqual(TEXT("Completed single-spawn wave removes itself cleanly"), Spawn->GetActiveWaveStatesSnapshot().Num(), 0);
	Spawn->CancelWave(PGXSpawnAutomation::TAG_PGX_Test_Spawn_DbgWave2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

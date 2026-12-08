// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
//
// EN: Automation tests covering UPGXColonyTestUtility helpers, lifecycle guards,
//     deterministic snapshot ordering, handle contracts, and JSON config round-trip.
// ES: Tests de automatizacion para UPGXColonyTestUtility, ciclo de vida, orden
//     determinista de snapshot, contratos de handle y round-trip JSON de configuracion.

#include "CoreMinimal.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Observability/PGXObservable.h"
#include "PGXColonyConfig.h"
#include "PGXColonySubsystem.h"
#include "PGXColonyTestUtility.h"
#include "PGXColonyTypes.h"
#include "Tags/PGXColonyTags.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PGXColonyAutomationTestsInternal
{
#define PGX_COLONY_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	struct FScopedColonyGameInstance
	{
		FScopedColonyGameInstance(FAutomationTestBase& Test, const TCHAR* WorldName)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXColony automation setup failed: GEngine unavailable."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXColony automation setup failed: UGameInstance creation failed."));
				return;
			}
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(WorldName);
		}

		~FScopedColonyGameInstance()
		{
			if (GameInstance)
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
				GameInstance->Shutdown();
				GameInstance->RemoveFromRoot();
				GameInstance = nullptr;
			}
		}

		FScopedColonyGameInstance(const FScopedColonyGameInstance&) = delete;
		FScopedColonyGameInstance& operator=(const FScopedColonyGameInstance&) = delete;

		UWorld* GetWorld() const { return GameInstance ? GameInstance->GetWorld() : nullptr; }
		UPGXColonySubsystem* GetSubsystem() const { return GameInstance ? GameInstance->GetSubsystem<UPGXColonySubsystem>() : nullptr; }

	private:
		UGameInstance* GameInstance = nullptr;
	};

	static void ForwardIssues(FAutomationTestBase& Test, const TArray<FString>& OutIssues)
	{
		for (const FString& Issue : OutIssues)
		{
			if (Issue.StartsWith(TEXT("[FAIL]")))
			{
				Test.AddError(Issue);
			}
			else
			{
				Test.AddInfo(Issue);
			}
		}
	}
}

// ============================================================
// Automation wrappers around UPGXColonyTestUtility BPL helpers
// ============================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXColony_SubsystemInitializeAutomationTest,
	"PGX.Colony.SubsystemInitialize",
	PGX_COLONY_AUTOMATION_FLAGS)

bool FPGXColony_SubsystemInitializeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXColonyAutomationTestsInternal::FScopedColonyGameInstance Fixture(*this, TEXT("PGXColony_InitTest"));
	UWorld* World = Fixture.GetWorld();
	if (!TestNotNull(TEXT("SubsystemInitialize world"), World))
	{
		return false;
	}
	TArray<FString> OutIssues;
	const bool bPassed = UPGXColonyTestUtility::SubsystemInitializeTest(World, OutIssues);
	PGXColonyAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXColony_SurvivorRegisterUnregisterAutomationTest,
	"PGX.Colony.SurvivorRegisterUnregister",
	PGX_COLONY_AUTOMATION_FLAGS)

bool FPGXColony_SurvivorRegisterUnregisterAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXColonyAutomationTestsInternal::FScopedColonyGameInstance Fixture(*this, TEXT("PGXColony_RegUnregTest"));
	UWorld* World = Fixture.GetWorld();
	if (!TestNotNull(TEXT("SurvivorRegisterUnregister world"), World))
	{
		return false;
	}
	TArray<FString> OutIssues;
	const bool bPassed = UPGXColonyTestUtility::SurvivorRegisterUnregisterTest(World, OutIssues);
	PGXColonyAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXColony_SurvivorRegistrySnapshotAutomationTest,
	"PGX.Colony.SurvivorRegistrySnapshot",
	PGX_COLONY_AUTOMATION_FLAGS)

bool FPGXColony_SurvivorRegistrySnapshotAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXColonyAutomationTestsInternal::FScopedColonyGameInstance Fixture(*this, TEXT("PGXColony_SnapshotTest"));
	UWorld* World = Fixture.GetWorld();
	if (!TestNotNull(TEXT("SurvivorRegistrySnapshot world"), World))
	{
		return false;
	}
	TArray<FString> OutIssues;
	const bool bPassed = UPGXColonyTestUtility::SurvivorRegistrySnapshotTest(World, OutIssues);
	PGXColonyAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXColony_ConfigResolutionAutomationTest,
	"PGX.Colony.ConfigResolution",
	PGX_COLONY_AUTOMATION_FLAGS)

bool FPGXColony_ConfigResolutionAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXColonyAutomationTestsInternal::FScopedColonyGameInstance Fixture(*this, TEXT("PGXColony_ConfigResTest"));
	UObject* Context = Fixture.GetWorld() ? static_cast<UObject*>(Fixture.GetWorld()) : static_cast<UObject*>(GEngine);
	TArray<FString> OutIssues;
	const bool bPassed = UPGXColonyTestUtility::ConfigResolutionTest(Context, OutIssues);
	PGXColonyAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXColony_NativeTagsRegisteredAutomationTest,
	"PGX.Colony.NativeTagsRegistered",
	PGX_COLONY_AUTOMATION_FLAGS)

bool FPGXColony_NativeTagsRegisteredAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXColonyAutomationTestsInternal::FScopedColonyGameInstance Fixture(*this, TEXT("PGXColony_TagsTest"));
	UObject* Context = Fixture.GetWorld() ? static_cast<UObject*>(Fixture.GetWorld()) : static_cast<UObject*>(GEngine);
	TArray<FString> OutIssues;
	const bool bPassed = UPGXColonyTestUtility::NativeTagsRegisteredTest(Context, OutIssues);
	PGXColonyAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXColony_ObservableConfigContractAutomationTest,
	"PGX.Colony.ObservableConfigContract",
	PGX_COLONY_AUTOMATION_FLAGS)

bool FPGXColony_ObservableConfigContractAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TestTrue(TEXT("UPGXColonyConfig implements IPGXObservable"),
		UPGXColonyConfig::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));

	UPGXColonyConfig* SourceConfig = NewObject<UPGXColonyConfig>(GetTransientPackage(), UPGXColonyConfig::StaticClass(), NAME_None, RF_Transient);
	UPGXColonyConfig* TargetConfig = NewObject<UPGXColonyConfig>(GetTransientPackage(), UPGXColonyConfig::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Observable source config"), SourceConfig) || !TestNotNull(TEXT("Observable target config"), TargetConfig))
	{
		return false;
	}

	SourceConfig->MaxSurvivorsPerSettlement = 64;
	SourceConfig->DefaultWorkerRoleWeight = 0.75f;
	SourceConfig->DefaultMoraleDecayRate = 0.12f;
	SourceConfig->ConflictMoraleThreshold = 0.35f;
	SourceConfig->DormancyThresholdSeconds = 120.0f;
	SourceConfig->bQueueDormantEventsForCatchUp = false;

	const FPGXJsonValue Json = SourceConfig->ToJson();
	const FString ExpectedType = FString::Printf(TEXT("\"type\":\"%s\""), *SourceConfig->GetClass()->GetName());
	TestFalse(TEXT("Observable ToJson returns non-empty envelope"), Json.IsEmpty());
	TestTrue(TEXT("Observable envelope includes class name"), Json.JsonString.Contains(ExpectedType));
	TestTrue(TEXT("Observable envelope includes concrete data"), Json.JsonString.Contains(TEXT("\"MaxSurvivorsPerSettlement\"")));
	TestEqual(TEXT("Observable schema version baseline"), SourceConfig->GetSchemaVersion(), UPGXColonyConfig::SchemaVersion);

	const FPGXSchemaDescriptor Descriptor = SourceConfig->GetSchemaDescriptor();
	TestEqual(TEXT("Observable descriptor type"), Descriptor.TypeName, UPGXColonyConfig::StaticClass()->GetFName());
	TestTrue(TEXT("Observable descriptor exposes fields"), Descriptor.Fields.Num() >= 6);

	// Round-trip deserialization preserves authored values.
	const FPGXValidationResult ValidResult = TargetConfig->FromJson(Json);
	TestTrue(TEXT("FromJson accepts valid envelope"), ValidResult.bValid);
	TestEqual(TEXT("RoundTrip MaxSurvivorsPerSettlement"), TargetConfig->MaxSurvivorsPerSettlement, 64);
	TestEqual(TEXT("RoundTrip bQueueDormantEventsForCatchUp"), TargetConfig->bQueueDormantEventsForCatchUp, false);
	TestTrue(TEXT("RoundTrip DefaultWorkerRoleWeight"), FMath::IsNearlyEqual(TargetConfig->DefaultWorkerRoleWeight, 0.75f, 0.001f));

	// Reject invalid envelopes without mutating TargetConfig.
	const FPGXValidationResult EmptyResult = TargetConfig->FromJson(FPGXJsonValue());
	TestFalse(TEXT("FromJson rejects empty payload"), EmptyResult.bValid);

	FPGXJsonValue MalformedJson;
	MalformedJson.JsonString = TEXT("{{{not_json");
	TestFalse(TEXT("FromJson rejects malformed JSON"), TargetConfig->FromJson(MalformedJson).bValid);

	FPGXJsonValue WrongTypeJson;
	WrongTypeJson.JsonString = TEXT("{\"schema\":{\"type\":\"OtherConfig\",\"version\":\"1.0\",\"plugin\":\"PGXColonyRuntime\"},\"data\":{}}");
	TestFalse(TEXT("FromJson rejects schema.type mismatch"), TargetConfig->FromJson(WrongTypeJson).bValid);

	FPGXJsonValue OutOfRangeJson;
	OutOfRangeJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXColonyConfig\",\"version\":\"1.0\",\"plugin\":\"PGXColonyRuntime\"},\"data\":{\"MaxSurvivorsPerSettlement\":999,\"DormancyThresholdSeconds\":1.0}}");
	TestFalse(TEXT("FromJson rejects out-of-range values"), TargetConfig->FromJson(OutOfRangeJson).bValid);
	TestEqual(TEXT("TargetConfig MaxSurvivorsPerSettlement unchanged after failed FromJson"), TargetConfig->MaxSurvivorsPerSettlement, 64);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXColony_LifecycleAndHandleContractsAutomationTest,
	"PGX.Colony.LifecycleAndHandleContracts",
	PGX_COLONY_AUTOMATION_FLAGS)

bool FPGXColony_LifecycleAndHandleContractsAutomationTest::RunTest(const FString& /*Parameters*/)
{
	// Uninitialized subsystem must fail gracefully with SubsystemUnavailable.
	UGameInstance* UninitGI = GEngine
		? NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient)
		: nullptr;
	UPGXColonySubsystem* UninitSub = UninitGI
		? NewObject<UPGXColonySubsystem>(UninitGI, UPGXColonySubsystem::StaticClass(), NAME_None, RF_Transient)
		: nullptr;
	if (!TestNotNull(TEXT("Uninitialized subsystem created"), UninitSub))
	{
		return false;
	}

	FPGXColonyResult PreInitRegResult;
	const FPGXColonySurvivorHandle PreInitHandle = UninitSub->RegisterSurvivor(TAG_PGX_Colony_Role_Worker.GetTag(), PreInitRegResult);
	TestFalse(TEXT("Pre-init RegisterSurvivor fails"), PreInitRegResult.bSucceeded);
	TestTrue(TEXT("Pre-init code is SubsystemUnavailable"), PreInitRegResult.Code == EPGXColonyResultCode::SubsystemUnavailable);
	TestFalse(TEXT("Pre-init handle invalid"), PreInitHandle.IsValid());

	// Negative SurvivorId handle must be treated as invalid.
	FPGXColonySurvivorHandle NegativeHandle;
	NegativeHandle.SurvivorId = -5;
	TestFalse(TEXT("Negative SurvivorId IsValid false"), NegativeHandle.IsValid());

	// DefinitionTag mismatch counts in equality.
	FPGXColonySurvivorHandle TagA;
	TagA.SurvivorId = 1;
	TagA.DefinitionTag = TAG_PGX_Colony_Role_Worker.GetTag();
	FPGXColonySurvivorHandle TagB;
	TagB.SurvivorId = 1;
	TagB.DefinitionTag = TAG_PGX_Colony_Role_Scout.GetTag();
	TestTrue(TEXT("Same SurvivorId with distinct DefinitionTag not equal"), TagA != TagB);

	// Initialized GameInstance subsystem sorts snapshot deterministically.
	PGXColonyAutomationTestsInternal::FScopedColonyGameInstance Fixture(*this, TEXT("PGXColony_LifecycleTest"));
	UPGXColonySubsystem* Sub = Fixture.GetSubsystem();
	if (!TestNotNull(TEXT("Initialized ColonySubsystem"), Sub))
	{
		return false;
	}

	FPGXColonyResult R1, R2, R3;
	const FPGXColonySurvivorHandle H1 = Sub->RegisterSurvivor(TAG_PGX_Colony_Role_Worker.GetTag(), R1);
	const FPGXColonySurvivorHandle H2 = Sub->RegisterSurvivor(TAG_PGX_Colony_Role_Scout.GetTag(), R2);
	const FPGXColonySurvivorHandle H3 = Sub->RegisterSurvivor(TAG_PGX_Colony_Role_Leader.GetTag(), R3);
	TestTrue(TEXT("All 3 registered"), R1.bSucceeded && R2.bSucceeded && R3.bSucceeded);

	const TArray<FPGXColonySurvivorHandle> Snapshot = Sub->GetSurvivorSnapshot();
	TestEqual(TEXT("Snapshot count is 3"), Snapshot.Num(), 3);
	if (Snapshot.Num() == 3)
	{
		TestTrue(TEXT("Snapshot sorted ascending by SurvivorId"),
			Snapshot[0].SurvivorId < Snapshot[1].SurvivorId && Snapshot[1].SurvivorId < Snapshot[2].SurvivorId);
	}

	Sub->ClearAllSurvivors();
	TestEqual(TEXT("ClearAllSurvivors empties registry"), Sub->GetRegisteredSurvivorCount(), 0);
	return true;
}

#undef PGX_COLONY_AUTOMATION_FLAGS

#endif // WITH_DEV_AUTOMATION_TESTS

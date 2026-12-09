// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
//
// EN: IMPLEMENT_SIMPLE_AUTOMATION_TEST wrappers around UPGXAITestUtility BPL helpers
//     plus lifecycle, cross-world isolation, and pooling regression tests under `PGX.AI.*`.
// ES: Wrappers IMPLEMENT_SIMPLE_AUTOMATION_TEST y tests de regresion de ciclo de vida,
//     aislamiento cross-world y pooling bajo `PGX.AI.*`.

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Interfaces/PGXPoolable.h"
#include "Misc/AutomationTest.h"
#include "PGXAIConfig.h"
#include "PGXAIController_Base.h"
#include "PGXAITestUtility.h"
#include "PGXAISubsystem.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Observability/PGXObservable.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PGXAIAutomationTestsInternal
{
#define PGX_AI_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	struct FScopedAITestWorld
	{
		explicit FScopedAITestWorld(EWorldType::Type InWorldType = EWorldType::Game)
			: World(UWorld::CreateWorld(InWorldType, false))
		{
		}

		~FScopedAITestWorld()
		{
			if (World)
			{
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		FScopedAITestWorld(const FScopedAITestWorld&) = delete;
		FScopedAITestWorld& operator=(const FScopedAITestWorld&) = delete;

		UWorld* Get() const { return World; }

	private:
		UWorld* World = nullptr;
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
// Automation tests around UPGXAITestUtility BPL helpers + runtime contracts
// ============================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_SubsystemInitializeAutomationTest,
	"PGX.AI.SubsystemInitialize",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_SubsystemInitializeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UWorld* World = ScopedWorld.Get();
	if (!TestNotNull(TEXT("SubsystemInitialize created game world"), World))
	{
		return false;
	}
	TArray<FString> OutIssues;
	const bool bPassed = UPGXAITestUtility::SubsystemInitializeTest(World, OutIssues);
	PGXAIAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_AgentRegisterUnregisterAutomationTest,
	"PGX.AI.AgentRegisterUnregister",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_AgentRegisterUnregisterAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UWorld* World = ScopedWorld.Get();
	if (!TestNotNull(TEXT("AgentRegisterUnregister created game world"), World))
	{
		return false;
	}
	TArray<FString> OutIssues;
	const bool bPassed = UPGXAITestUtility::AgentRegisterUnregisterTest(World, OutIssues);
	PGXAIAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_AgentRegistrySnapshotAutomationTest,
	"PGX.AI.AgentRegistrySnapshot",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_AgentRegistrySnapshotAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UWorld* World = ScopedWorld.Get();
	if (!TestNotNull(TEXT("AgentRegistrySnapshot created game world"), World))
	{
		return false;
	}
	TArray<FString> OutIssues;
	const bool bPassed = UPGXAITestUtility::AgentRegistrySnapshotTest(World, OutIssues);
	PGXAIAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_ConfigResolutionAutomationTest,
	"PGX.AI.ConfigResolution",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_ConfigResolutionAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UObject* Context = ScopedWorld.Get() ? static_cast<UObject*>(ScopedWorld.Get()) : static_cast<UObject*>(GEngine);
	TArray<FString> OutIssues;
	const bool bPassed = UPGXAITestUtility::ConfigResolutionTest(Context, OutIssues);
	PGXAIAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_NativeTagsRegisteredAutomationTest,
	"PGX.AI.NativeTagsRegistered",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_NativeTagsRegisteredAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UObject* Context = ScopedWorld.Get() ? static_cast<UObject*>(ScopedWorld.Get()) : static_cast<UObject*>(GEngine);
	TArray<FString> OutIssues;
	const bool bPassed = UPGXAITestUtility::NativeTagsRegisteredTest(Context, OutIssues);
	PGXAIAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_ControllerValidationSeamAutomationTest,
	"PGX.AI.Integration.ControllerValidationSeam",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_ControllerValidationSeamAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UWorld* World = ScopedWorld.Get();
	if (!TestNotNull(TEXT("ControllerValidationSeam world"), World))
	{
		return false;
	}

	UPGXAISubsystem* Sub = World->GetSubsystem<UPGXAISubsystem>();
	TestNotNull(TEXT("ControllerValidationSeam subsystem"), Sub);
	if (!Sub)
	{
		return false;
	}

	const FPGXAIResult NullValidation = Sub->ValidateControllerForRegistration(nullptr);
	TestFalse(TEXT("ControllerValidationSeam null controller rejected"), NullValidation.bSucceeded);
	TestTrue(TEXT("ControllerValidationSeam null code"), NullValidation.Code == EPGXAIResultCode::InvalidInput);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), Params);
	TestNotNull(TEXT("ControllerValidationSeam spawned controller"), Controller);
	if (!Controller)
	{
		return false;
	}

	const FPGXAIResult ValidValidation = Sub->ValidateControllerForRegistration(Controller);
	TestTrue(TEXT("ControllerValidationSeam valid controller accepted"), ValidValidation.bSucceeded);

	FPGXAIResult FirstResult;
	const FPGXAIAgentHandle First = Sub->RegisterAgent(Controller, FirstResult);
	FPGXAIResult SecondResult;
	const FPGXAIAgentHandle Second = Sub->RegisterAgent(Controller, SecondResult);
	TestTrue(TEXT("ControllerValidationSeam first register succeeds"), FirstResult.bSucceeded && First.IsValid());
	TestTrue(TEXT("ControllerValidationSeam duplicate idempotent succeeds"), SecondResult.bSucceeded && Second == First);

	Sub->UnregisterAgent(First);
	Controller->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_BehaviorTreeRunSeamAutomationTest,
	"PGX.AI.Integration.BehaviorTreeRunSeam",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_BehaviorTreeRunSeamAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UWorld* World = ScopedWorld.Get();
	if (!TestNotNull(TEXT("BehaviorTreeRunSeam world"), World))
	{
		return false;
	}

	UPGXAISubsystem* Sub = World->GetSubsystem<UPGXAISubsystem>();
	TestNotNull(TEXT("BehaviorTreeRunSeam subsystem"), Sub);
	if (!Sub)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), Params);
	TestNotNull(TEXT("BehaviorTreeRunSeam spawned controller"), Controller);
	if (!Controller)
	{
		return false;
	}

	FPGXAIResult RegisterResult;
	const FPGXAIAgentHandle Handle = Sub->RegisterAgent(Controller, RegisterResult);
	TestTrue(TEXT("BehaviorTreeRunSeam register succeeds"), RegisterResult.bSucceeded && Handle.IsValid());

	const FPGXAIResult InvalidHandleResult = Sub->TryRunBehaviorTreeForAgent(FPGXAIAgentHandle(), nullptr);
	TestFalse(TEXT("BehaviorTreeRunSeam invalid handle rejected"), InvalidHandleResult.bSucceeded);
	TestTrue(TEXT("BehaviorTreeRunSeam invalid handle code"), InvalidHandleResult.Code == EPGXAIResultCode::InvalidInput);

	const FPGXAIResult NullTreeResult = Sub->TryRunBehaviorTreeForAgent(Handle, nullptr);
	TestFalse(TEXT("BehaviorTreeRunSeam null BT rejected"), NullTreeResult.bSucceeded);
	TestTrue(TEXT("BehaviorTreeRunSeam null BT code"), NullTreeResult.Code == EPGXAIResultCode::BehaviorTreeUnavailable);

	UBehaviorTree* BehaviorTree = NewObject<UBehaviorTree>(GetTransientPackage(), UBehaviorTree::StaticClass(), NAME_None, RF_Transient);
	TestNotNull(TEXT("BehaviorTreeRunSeam transient BT"), BehaviorTree);
	if (!BehaviorTree)
	{
		Sub->UnregisterAgent(Handle);
		Controller->Destroy();
		return false;
	}

	Sub->SetForceNextBehaviorTreeRunResultForTesting(true, false);
	const FPGXAIResult ForcedFailure = Sub->TryRunBehaviorTreeForAgent(Handle, BehaviorTree);
	FPGXAIBehaviorTreeRunStatus FailureStatus;
	const bool bFailureStatusFound = Sub->GetBehaviorTreeRunStatus(Handle, FailureStatus);
	TestFalse(TEXT("BehaviorTreeRunSeam forced failure fails"), ForcedFailure.bSucceeded);
	TestTrue(TEXT("BehaviorTreeRunSeam forced failure code"), ForcedFailure.Code == EPGXAIResultCode::BehaviorTreeRunFailed);
	TestTrue(TEXT("BehaviorTreeRunSeam failure status found"), bFailureStatusFound);
	TestTrue(TEXT("BehaviorTreeRunSeam failure status attempted"), FailureStatus.bRunAttempted && !FailureStatus.bRunSucceeded);

	Sub->SetForceNextBehaviorTreeRunResultForTesting(true, true);
	const FPGXAIResult ForcedSuccess = Sub->TryRunBehaviorTreeForAgent(Handle, BehaviorTree);
	FPGXAIBehaviorTreeRunStatus SuccessStatus;
	const bool bSuccessStatusFound = Sub->GetBehaviorTreeRunStatus(Handle, SuccessStatus);
	TestTrue(TEXT("BehaviorTreeRunSeam forced success succeeds"), ForcedSuccess.bSucceeded);
	TestTrue(TEXT("BehaviorTreeRunSeam success status found"), bSuccessStatusFound);
	TestTrue(TEXT("BehaviorTreeRunSeam success status attempted"), SuccessStatus.bRunAttempted && SuccessStatus.bRunSucceeded);

	// Null BT attempt after an active success must fail without overwriting the active run status.
	const FPGXAIResult NullAfterSuccess = Sub->TryRunBehaviorTreeForAgent(Handle, nullptr);
	FPGXAIBehaviorTreeRunStatus PreservedStatus;
	TestFalse(TEXT("Null BT fails after prior success"), NullAfterSuccess.bSucceeded);
	TestTrue(TEXT("Prior status still available"), Sub->GetBehaviorTreeRunStatus(Handle, PreservedStatus));
	TestTrue(TEXT("Prior run status preserved on null BT"), PreservedStatus.bRunSucceeded);

	Sub->UnregisterAgent(Handle);
	Controller->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_StaleAgentCleanupSeamAutomationTest,
	"PGX.AI.Integration.StaleAgentCleanupSeam",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_StaleAgentCleanupSeamAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld ScopedWorld;
	UWorld* World = ScopedWorld.Get();
	if (!TestNotNull(TEXT("StaleAgentCleanupSeam world"), World))
	{
		return false;
	}

	UPGXAISubsystem* Sub = World->GetSubsystem<UPGXAISubsystem>();
	TestNotNull(TEXT("StaleAgentCleanupSeam subsystem"), Sub);
	if (!Sub)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAIController* DestroyedCtrl = World->SpawnActor<AAIController>(AAIController::StaticClass(), Params);
	AAIController* GarbageCtrl = World->SpawnActor<AAIController>(AAIController::StaticClass(), Params);
	if (!TestNotNull(TEXT("DestroyedCtrl spawned"), DestroyedCtrl) || !TestNotNull(TEXT("GarbageCtrl spawned"), GarbageCtrl))
	{
		return false;
	}

	FPGXAIResult R1, R2;
	const FPGXAIAgentHandle DestroyedHandle = Sub->RegisterAgent(DestroyedCtrl, R1);
	const FPGXAIAgentHandle GarbageHandle = Sub->RegisterAgent(GarbageCtrl, R2);
	TestTrue(TEXT("DestroyedCtrl registered"), R1.bSucceeded && DestroyedHandle.IsValid());
	TestTrue(TEXT("GarbageCtrl registered"), R2.bSucceeded && GarbageHandle.IsValid());

	// Destroy triggers OnDestroyed auto-cleanup immediately.
	DestroyedCtrl->Destroy();
	FPGXAIAgentHandle Lookup;
	TestFalse(TEXT("Destroyed controller auto-cleaned via OnDestroyed"), Sub->FindAgent(DestroyedHandle.AgentId, Lookup));

	// MarkAsGarbage without Destroy simulates stale UObject reference pruned by CleanupStaleAgents.
	GarbageCtrl->MarkAsGarbage();
	const int32 Removed = Sub->CleanupStaleAgents();
	TestTrue(TEXT("CleanupStaleAgents removed garbage controller"), Removed >= 1);
	TestFalse(TEXT("Garbage handle gone after CleanupStaleAgents"), Sub->FindAgent(GarbageHandle.AgentId, Lookup));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAI_CrossWorldAndLifecycleRegressionAutomationTest,
	"PGX.AI.Integration.CrossWorldAndLifecycle",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAI_CrossWorldAndLifecycleRegressionAutomationTest::RunTest(const FString& /*Parameters*/)
{
	PGXAIAutomationTestsInternal::FScopedAITestWorld WorldA(EWorldType::Game);
	PGXAIAutomationTestsInternal::FScopedAITestWorld WorldB(EWorldType::Game);
	PGXAIAutomationTestsInternal::FScopedAITestWorld PreviewWorld(EWorldType::EditorPreview);

	if (!TestNotNull(TEXT("WorldA"), WorldA.Get())
		|| !TestNotNull(TEXT("WorldB"), WorldB.Get())
		|| !TestNotNull(TEXT("PreviewWorld"), PreviewWorld.Get()))
	{
		return false;
	}

	UPGXAISubsystem* SubA = WorldA.Get()->GetSubsystem<UPGXAISubsystem>();
	UPGXAISubsystem* SubB = WorldB.Get()->GetSubsystem<UPGXAISubsystem>();
	UPGXAISubsystem* SubPreview = PreviewWorld.Get()->GetSubsystem<UPGXAISubsystem>();
	TestNotNull(TEXT("SubA active in Game world"), SubA);
	TestNotNull(TEXT("SubB active in Game world"), SubB);
	TestNull(TEXT("AISubsystem suppressed in EditorPreview world"), SubPreview);
	if (!SubA || !SubB)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAIController* CtrlA = WorldA.Get()->SpawnActor<AAIController>(AAIController::StaticClass(), Params);
	AAIController* CtrlB = WorldB.Get()->SpawnActor<AAIController>(AAIController::StaticClass(), Params);
	if (!TestNotNull(TEXT("CtrlA"), CtrlA) || !TestNotNull(TEXT("CtrlB"), CtrlB))
	{
		return false;
	}

	FPGXAIResult RA, RB;
	const FPGXAIAgentHandle HandleA = SubA->RegisterAgent(CtrlA, RA);
	const FPGXAIAgentHandle HandleB = SubB->RegisterAgent(CtrlB, RB);
	TestTrue(TEXT("Both agents assigned positive id 1 independently"), HandleA.AgentId == 1 && HandleB.AgentId == 1);
	TestTrue(TEXT("Cross-world handles are not equal despite matching numeric AgentId"), HandleA != HandleB);

	const FPGXAIResult CrossWorldUnreg = SubB->UnregisterAgent(HandleA);
	TestFalse(TEXT("WorldB rejects unregister of WorldA handle"), CrossWorldUnreg.bSucceeded);
	FPGXAIAgentHandle StillB;
	TestTrue(TEXT("CtrlB remains registered after cross-world reject"), SubB->FindAgent(HandleB.AgentId, StillB));

	FPGXAIBehaviorTreeRunStatus CrossStatus;
	TestFalse(TEXT("WorldB rejects status query for WorldA handle"), SubB->GetBehaviorTreeRunStatus(HandleA, CrossStatus));

	// Verify base AI controller exposes pooling contract for re-pooled cleanup.
	TestTrue(TEXT("APGXAIController_Base implements IPGXPoolable"),
		APGXAIController_Base::StaticClass()->ImplementsInterface(UPGXPoolable::StaticClass()));

	SubA->UnregisterAgent(HandleA);
	SubB->UnregisterAgent(HandleB);
	CtrlA->Destroy();
	CtrlB->Destroy();
	return true;
}


// ============================================================================
// EN: IPGXObservable adoption schema validation tests for UPGXAIConfig.
// ES: Tests de validacion de schema IPGXObservable para UPGXAIConfig.
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAIConfigObservableSchema,
	"PGX.AI.ConfigObservableSchema",
	PGX_AI_AUTOMATION_FLAGS)

bool FPGXAIConfigObservableSchema::RunTest(const FString& /*Parameters*/)
{
	UPGXAIConfig* Config = NewObject<UPGXAIConfig>(
		GetTransientPackage(), UPGXAIConfig::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("UPGXAIConfig instance"), Config))
	{
		return false;
	}

	const FName SchemaVersion = Config->GetSchemaVersion();
	TestEqual(TEXT("UPGXAIConfig::GetSchemaVersion is 1.0"), SchemaVersion, FName(TEXT("1.0")));

	const FPGXSchemaDescriptor Descriptor = Config->GetSchemaDescriptor();
	TestEqual(TEXT("Schema TypeName matches class"), Descriptor.TypeName, UPGXAIConfig::StaticClass()->GetFName());
	TestEqual(TEXT("Schema SchemaVersion matches"), Descriptor.SchemaVersion, SchemaVersion);
	TestTrue(TEXT("Schema Fields enumerated (>0)"), Descriptor.Fields.Num() > 0);

	const FPGXJsonValue Envelope = Config->ToJson();
	TestFalse(TEXT("ToJson envelope non-empty"), Envelope.IsEmpty());
	TestTrue(
		TEXT("ToJson envelope contains type field"),
		Envelope.JsonString.Contains(TEXT("\"type\":\"PGXAIConfig\"")));
	TestTrue(
		TEXT("ToJson envelope contains 1.0 version"),
		Envelope.JsonString.Contains(TEXT("\"version\":\"1.0\"")));

	const FPGXJsonValue EmptyJson;
	const FPGXValidationResult EmptyResult = Config->FromJson(EmptyJson);
	TestFalse(TEXT("FromJson rejects empty payload"), EmptyResult.bValid);

	const FPGXValidationResult OkResult = Config->FromJson(Envelope);
	TestTrue(TEXT("FromJson accepts canonical envelope"), OkResult.bValid);

	return true;
}

#undef PGX_AI_AUTOMATION_FLAGS

#endif // WITH_DEV_AUTOMATION_TESTS

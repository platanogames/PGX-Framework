// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "PGXInteractionComponent.h"
#include "PGXInteractionSpatialChecks.h"
#include "PGXInteractionPrompt.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Tags/PGXInteractionTags.h"
#include "Tests/PGXInteractionTestFixtures.h"
#include <limits>

namespace PGXInteractionAutomation
{
#define PGX_INTERACTION_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	UPGXInteractionComponent* MakeInteractionComponent()
	{
		return NewObject<UPGXInteractionComponent>(GetTransientPackage(), UPGXInteractionComponent::StaticClass(), NAME_None, RF_Transient);
	}

	AActor* MakeActor()
	{
		return NewObject<AActor>(GetTransientPackage(), AActor::StaticClass(), NAME_None, RF_Transient);
	}

	AActor* MakeActorAtLocation(const FVector& Location)
	{
		AActor* Actor = MakeActor();
		USceneComponent* Root = NewObject<USceneComponent>(Actor, USceneComponent::StaticClass(), NAME_None, RF_Transient);
		Actor->SetRootComponent(Root);
		Root->SetWorldLocation(Location);
		return Actor;
	}

	struct FScopedInteractionWorld
	{
		FScopedInteractionWorld()
			: World(UWorld::CreateWorld(EWorldType::Game, false))
		{
			if (World)
			{
				World->AddToRoot();
			}
		}

		~FScopedInteractionWorld()
		{
			if (World)
			{
				World->RemoveFromRoot();
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		FScopedInteractionWorld(const FScopedInteractionWorld&) = delete;
		FScopedInteractionWorld& operator=(const FScopedInteractionWorld&) = delete;

		UWorld* Get() const { return World; }

	private:
		UWorld* World = nullptr;
	};

	struct FScopedInteractionGameInstance
	{
		FScopedInteractionGameInstance(FAutomationTestBase& Test, const TCHAR* WorldName)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXInteraction automation setup failed: GEngine unavailable."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXInteraction automation setup failed: GameInstance allocation failed."));
				return;
			}
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(WorldName);
			if (UWorld* InitWorld = GameInstance->GetWorld())
			{
				InitWorld->WorldType = EWorldType::Game;
				if (!InitWorld->AreActorsInitialized())
				{
					InitWorld->InitializeActorsForPlay(FURL());
				}
				if (!InitWorld->HasBegunPlay())
				{
					if (AWorldSettings* WS = InitWorld->GetWorldSettings())
					{
						WS->NotifyBeginPlay();
					}
					InitWorld->BeginPlay();
				}
			}
		}

		~FScopedInteractionGameInstance()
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

		FScopedInteractionGameInstance(const FScopedInteractionGameInstance&) = delete;
		FScopedInteractionGameInstance& operator=(const FScopedInteractionGameInstance&) = delete;

		UWorld* GetWorld() const { return GameInstance ? GameInstance->GetWorld() : nullptr; }
		UGameInstance* GetGameInstance() const { return GameInstance; }

	private:
		UGameInstance* GameInstance = nullptr;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_ValidRegistrationAutomationTest,
	"PGX.Interaction.preview.ValidRegistration", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_ValidRegistrationAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Target = PGXInteractionAutomation::MakeActor();

	const FPGXInteractionResult Result = Interaction->RegisterTarget(Target, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Interact")), 10);

	TestTrue(TEXT("ValidRegistration succeeds"), Result.bSuccess);
	TestTrue(TEXT("ValidRegistration target handle valid"), Result.TargetHandle.IsValid());
	TestTrue(TEXT("ValidRegistration target stored"), Interaction->HasTarget(Result.TargetHandle));
	TestEqual(TEXT("ValidRegistration target count"), Interaction->GetRegisteredTargetCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_InvalidTargetTypedFailureAutomationTest,
	"PGX.Interaction.preview.InvalidTargetTypedFailure", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_InvalidTargetTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();

	const FPGXInteractionResult RegisterResult = Interaction->RegisterTarget(nullptr, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty());
	const FPGXInteractionResult ValidateResult = Interaction->ValidateTarget(FPGXInteractionHandle());

	TestFalse(TEXT("Invalid target registration fails"), RegisterResult.bSuccess);
	TestTrue(TEXT("Invalid target registration code"), RegisterResult.Code == EPGXInteractionResultCode::InvalidTarget);
	TestFalse(TEXT("Invalid target validate fails"), ValidateResult.bSuccess);
	TestTrue(TEXT("Invalid target validate code"), ValidateResult.Code == EPGXInteractionResultCode::TargetNotRegistered);
	TestFalse(TEXT("Invalid target messages visible"), RegisterResult.Message.IsEmpty() || ValidateResult.Message.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_InvalidActionTypedFailureAutomationTest,
	"PGX.Interaction.preview.InvalidActionTypedFailure", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_InvalidActionTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Target = PGXInteractionAutomation::MakeActor();
	const FPGXInteractionResult RegisterResult = Interaction->RegisterTarget(Target, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty());

	const FPGXInteractionResult BeginResult = Interaction->BeginInteraction(RegisterResult.TargetHandle, FGameplayTag::EmptyTag);

	TestFalse(TEXT("Invalid action begin fails"), BeginResult.bSuccess);
	TestTrue(TEXT("Invalid action code"), BeginResult.Code == EPGXInteractionResultCode::InvalidAction);
	TestEqual(TEXT("Invalid action no active records"), Interaction->GetActiveInteractionCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_BeginCompleteCancelAutomationTest,
	"PGX.Interaction.preview.BeginCompleteCancel", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_BeginCompleteCancelAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* FirstTarget = PGXInteractionAutomation::MakeActor();
	AActor* SecondTarget = PGXInteractionAutomation::MakeActor();
	const FPGXInteractionResult FirstRegister = Interaction->RegisterTarget(FirstTarget, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty());
	const FPGXInteractionResult SecondRegister = Interaction->RegisterTarget(SecondTarget, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty());

	const FPGXInteractionResult BeginResult = Interaction->BeginInteraction(FirstRegister.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	const FPGXInteractionResult CompleteResult = Interaction->CompleteInteraction(BeginResult.ActionHandle);
	const FPGXInteractionResult RepeatCompleteResult = Interaction->CompleteInteraction(BeginResult.ActionHandle);
	const FPGXInteractionResult SecondBeginResult = Interaction->BeginInteraction(SecondRegister.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	const FPGXInteractionResult CancelResult = Interaction->CancelInteraction(SecondBeginResult.ActionHandle);

	TestTrue(TEXT("BeginCompleteCancel begin succeeds"), BeginResult.bSuccess && BeginResult.State == EPGXInteractionActionState::Started);
	TestTrue(TEXT("BeginCompleteCancel complete succeeds"), CompleteResult.bSuccess && CompleteResult.State == EPGXInteractionActionState::Completed);
	TestFalse(TEXT("BeginCompleteCancel repeat complete fails"), RepeatCompleteResult.bSuccess);
	TestTrue(TEXT("BeginCompleteCancel repeat complete code"), RepeatCompleteResult.Code == EPGXInteractionResultCode::AlreadyResolved);
	TestTrue(TEXT("BeginCompleteCancel cancel succeeds"), CancelResult.bSuccess && CancelResult.State == EPGXInteractionActionState::Cancelled);
	TestEqual(TEXT("BeginCompleteCancel no active interactions"), Interaction->GetActiveInteractionCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_CleanupQueryAutomationTest,
	"PGX.Interaction.preview.CleanupQuery", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_CleanupQueryAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Target = PGXInteractionAutomation::MakeActor();
	const FPGXInteractionResult RegisterResult = Interaction->RegisterTarget(Target, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty(), 5);
	const FPGXInteractionResult BeginResult = Interaction->BeginInteraction(RegisterResult.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	Interaction->CompleteInteraction(BeginResult.ActionHandle);

	const TArray<FPGXInteractableTarget> Targets = Interaction->GetTargetsSnapshot();
	const int32 RemovedCount = Interaction->CleanupResolvedInteractions();

	TestEqual(TEXT("CleanupQuery target snapshot count"), Targets.Num(), 1);
	TestEqual(TEXT("CleanupQuery removed resolved interaction"), RemovedCount, 1);
	TestEqual(TEXT("CleanupQuery no records after cleanup"), Interaction->GetInteractionRecordCount(), 0);
	TestEqual(TEXT("CleanupQuery target remains registered"), Interaction->GetRegisteredTargetCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_ConditionWrapperAutomationTest,
	"PGX.Interaction.preview.ConditionWrapper", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_ConditionWrapperAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Interactor = PGXInteractionAutomation::MakeActor();

	const FPGXInteractionResult NullInteractorResult = Interaction->EvaluateConditionTyped(nullptr, nullptr);
	const FPGXInteractionResult NoConditionResult = Interaction->EvaluateConditionTyped(nullptr, Interactor);

	TestFalse(TEXT("Null interactor fails validation"), NullInteractorResult.bSuccess);
	TestTrue(TEXT("Null interactor returns InvalidInteractor"), NullInteractorResult.Code == EPGXInteractionResultCode::InvalidInteractor);
	TestTrue(TEXT("ConditionWrapper explicit no-condition success with valid interactor"), NoConditionResult.bSuccess);
	TestTrue(TEXT("ConditionWrapper state none"), NoConditionResult.State == EPGXInteractionActionState::None);
	TestFalse(TEXT("ConditionWrapper message visible"), NoConditionResult.Message.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_QueryOwnerMissingTypedFailureAutomationTest,
	"PGX.Interaction.preview.QueryOwnerMissingTypedFailure", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_QueryOwnerMissingTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();

	const FPGXInteractionQueryResult Result = Interaction->QueryBestTargetFromOwner();

	TestFalse(TEXT("Owner-missing query does not silently succeed"), Result.bSuccess);
	TestTrue(TEXT("Owner-missing query returns typed code"), Result.Code == EPGXInteractionResultCode::OwnerMissing);
	TestFalse(TEXT("Owner-missing query has visible message"), Result.Message.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_QueryOutOfRangeTypedFailureAutomationTest,
	"PGX.Interaction.preview.QueryOutOfRangeTypedFailure", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_QueryOutOfRangeTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Interactor = PGXInteractionAutomation::MakeActorAtLocation(FVector::ZeroVector);
	AActor* Target = PGXInteractionAutomation::MakeActorAtLocation(FVector(1000.0, 0.0, 0.0));
	Interaction->RegisterTarget(Target, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Far Target")), 0);

	const FPGXInteractionQueryResult Result = Interaction->QueryBestTargetFromLocation(Interactor, FVector::ZeroVector, 10.0f, false);

	TestFalse(TEXT("Out-of-range query does not silently succeed"), Result.bSuccess);
	TestTrue(TEXT("Out-of-range query returns typed code"), Result.Code == EPGXInteractionResultCode::TargetOutOfRange);
	TestEqual(TEXT("Out-of-range query does not mutate active interactions"), Interaction->GetActiveInteractionCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_QueryInvalidInterfaceTypedFailureAutomationTest,
	"PGX.Interaction.preview.QueryInvalidInterfaceTypedFailure", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_QueryInvalidInterfaceTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Interactor = PGXInteractionAutomation::MakeActorAtLocation(FVector::ZeroVector);
	AActor* Target = PGXInteractionAutomation::MakeActorAtLocation(FVector::ZeroVector);
	Interaction->RegisterTarget(Target, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Plain Actor")), 0);

	const FPGXInteractionQueryResult Result = Interaction->QueryBestTargetFromLocation(Interactor, FVector::ZeroVector, 100.0f, true);

	TestFalse(TEXT("Invalid-interface query does not silently succeed"), Result.bSuccess);
	TestTrue(TEXT("Invalid-interface query returns typed code"), Result.Code == EPGXInteractionResultCode::InvalidInterface);
	TestEqual(TEXT("Invalid-interface query does not mutate active interactions"), Interaction->GetActiveInteractionCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_QueryBuildsPromptSnapshotNoMutationAutomationTest,
	"PGX.Interaction.preview.QueryBuildsPromptSnapshotNoMutation", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_QueryBuildsPromptSnapshotNoMutationAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Interactor = PGXInteractionAutomation::MakeActorAtLocation(FVector::ZeroVector);
	AActor* LowPriorityTarget = PGXInteractionAutomation::MakeActorAtLocation(FVector(20.0, 0.0, 0.0));
	AActor* HighPriorityTarget = PGXInteractionAutomation::MakeActorAtLocation(FVector(40.0, 0.0, 0.0));
	Interaction->RegisterTarget(LowPriorityTarget, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Low Priority")), 1);
	const FPGXInteractionResult HighRegister = Interaction->RegisterTarget(HighPriorityTarget, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("High Priority")), 5);

	const FPGXInteractionQueryResult QueryResult = Interaction->QueryBestTargetFromLocation(Interactor, FVector::ZeroVector, 100.0f, false);
	const FPGXInteractionQueryResult PromptResult = Interaction->BuildPromptSnapshot(HighRegister.TargetHandle, QueryResult.PromptSnapshot.ActionTag, QueryResult.PromptSnapshot.Distance);
	const FPGXInteractionResult ChainedBegin = Interaction->BeginInteraction(QueryResult.PromptSnapshot.TargetHandle, QueryResult.PromptSnapshot.ActionTag);

	TestTrue(TEXT("Query succeeds through seam without requiring interface"), QueryResult.bSuccess);
	TestTrue(TEXT("Query produces valid ActionTag for chaining"), QueryResult.PromptSnapshot.ActionTag.IsValid());
	TestTrue(TEXT("Query chooses higher priority target"), QueryResult.PromptSnapshot.TargetHandle.Id == HighRegister.TargetHandle.Id);
	TestTrue(TEXT("Prompt snapshot succeeds"), PromptResult.bSuccess);
	TestTrue(TEXT("Prompt snapshot is presentation-only"), PromptResult.PromptSnapshot.bPresentationOnly);
	TestTrue(TEXT("Prompt snapshot has prompt"), PromptResult.PromptSnapshot.bHasPrompt);
	TestEqual(TEXT("Prompt snapshot carries priority"), PromptResult.PromptSnapshot.Priority, 5);
	TestTrue(TEXT("Chained BeginInteraction from QueryResult succeeds"), ChainedBegin.bSuccess);
	TestEqual(TEXT("Chained Begin creates one active interaction"), Interaction->GetActiveInteractionCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_StabilizationHandleAndDuplicateSafetyTest,
	"PGX.Interaction.Stabilization.HandleAndDuplicateSafety", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_StabilizationHandleAndDuplicateSafetyTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* TargetA = PGXInteractionAutomation::MakeActor();
	AActor* TargetB = PGXInteractionAutomation::MakeActor();
	AActor* DefaultActor = AActor::StaticClass()->GetDefaultObject<AActor>();

	const FPGXInteractionResult CdoReject = Interaction->RegisterTarget(DefaultActor, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty());
	TestFalse(TEXT("CDO target actor rejected"), CdoReject.bSuccess);
	TestTrue(TEXT("CDO target returns InvalidTarget"), CdoReject.Code == EPGXInteractionResultCode::InvalidTarget);

	const FPGXInteractionResult RegA = Interaction->RegisterTarget(TargetA, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Target A")), 1);
	const FPGXInteractionResult DupA = Interaction->RegisterTarget(TargetA, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Dup A")), 2);
	TestTrue(TEXT("First registration succeeds"), RegA.bSuccess);
	TestFalse(TEXT("Duplicate registration for same actor fails"), DupA.bSuccess);
	TestTrue(TEXT("Duplicate registration returns AlreadyActive"), DupA.Code == EPGXInteractionResultCode::AlreadyActive);
	TestEqual(TEXT("Duplicate target returns existing handle"), DupA.TargetHandle, RegA.TargetHandle);

	const FPGXInteractionResult UnregIdle = Interaction->UnregisterTarget(RegA.TargetHandle);
	TestTrue(TEXT("Unregister idle target succeeds"), UnregIdle.bSuccess);
	TestTrue(TEXT("Unregister idle target reports State None"), UnregIdle.State == EPGXInteractionActionState::None);
	TestFalse(TEXT("Unregister idle target has empty ActionHandle"), UnregIdle.ActionHandle.IsValid());

	const FPGXInteractionResult RegB = Interaction->RegisterTarget(TargetB, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty(), 1);
	const FPGXInteractionResult BeginB = Interaction->BeginInteraction(RegB.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	TestTrue(TEXT("Begin on TargetB succeeds"), BeginB.bSuccess);

	const FPGXInteractionResult RepeatBeginB = Interaction->BeginInteraction(RegB.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	TestFalse(TEXT("Duplicate BeginInteraction rejected"), RepeatBeginB.bSuccess);
	TestTrue(TEXT("Duplicate Begin reports AlreadyActive"), RepeatBeginB.Code == EPGXInteractionResultCode::AlreadyActive);
	TestEqual(TEXT("Duplicate Begin returns existing ActionHandle"), RepeatBeginB.ActionHandle, BeginB.ActionHandle);

	const FPGXInteractionResult UnregActive = Interaction->UnregisterTarget(RegB.TargetHandle);
	TestTrue(TEXT("Unregister active target succeeds"), UnregActive.bSuccess);
	TestTrue(TEXT("Unregister active target reports Cancelled state"), UnregActive.State == EPGXInteractionActionState::Cancelled);
	TestEqual(TEXT("Unregister active target returns cancelled ActionHandle"), UnregActive.ActionHandle, BeginB.ActionHandle);
	TestEqual(TEXT("Active interaction count drops to zero"), Interaction->GetActiveInteractionCount(), 0);

	TestFalse(TEXT("Invalid handle ValidateTarget fails"), Interaction->ValidateTarget(FPGXInteractionHandle()).bSuccess);
	TestFalse(TEXT("Invalid handle CompleteInteraction fails"), Interaction->CompleteInteraction(FPGXInteractionHandle()).bSuccess);
	TestFalse(TEXT("Invalid handle CancelInteraction fails"), Interaction->CancelInteraction(FPGXInteractionHandle()).bSuccess);
	TestFalse(TEXT("Invalid handle HasTarget returns false"), Interaction->HasTarget(FPGXInteractionHandle()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_StabilizationWorldDestroyAndEndPlayTest,
	"PGX.Interaction.Stabilization.WorldDestroyAndEndPlay", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_StabilizationWorldDestroyAndEndPlayTest::RunTest(const FString& Parameters)
{
	PGXInteractionAutomation::FScopedInteractionWorld WorldA;
	PGXInteractionAutomation::FScopedInteractionWorld WorldB;
	if (!WorldA.Get() || !WorldB.Get())
	{
		AddError(TEXT("Failed to create test UWorlds"));
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* OwnerA = WorldA.Get()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
	AActor* TargetA = WorldA.Get()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
	AActor* TargetB = WorldB.Get()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);

	UPGXInteractionComponent* CompA = NewObject<UPGXInteractionComponent>(OwnerA, UPGXInteractionComponent::StaticClass(), NAME_None, RF_Transient);
	OwnerA->AddInstanceComponent(CompA);
	CompA->RegisterComponent();

	const FPGXInteractionResult CrossWorldReg = CompA->RegisterTarget(TargetB, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("World B")));
	TestFalse(TEXT("Cross-world registration rejected"), CrossWorldReg.bSuccess);
	TestTrue(TEXT("Cross-world registration returns WorldMismatch"), CrossWorldReg.Code == EPGXInteractionResultCode::WorldMismatch);

	const FPGXInteractionResult RegA = CompA->RegisterTarget(TargetA, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("World A")));
	const FPGXInteractionResult BeginA = CompA->BeginInteraction(RegA.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	TestTrue(TEXT("Same-world begin succeeds"), BeginA.bSuccess);

	TargetA->Destroy();
	TestFalse(TEXT("Destroyed target automatically unregistered"), CompA->HasTarget(RegA.TargetHandle));
	TestEqual(TEXT("Destroyed target cancelled active action"), CompA->GetActiveInteractionCount(), 0);
	const FPGXInteractionResult CompleteDead = CompA->CompleteInteraction(BeginA.ActionHandle);
	TestFalse(TEXT("CompleteInteraction cannot succeed on cancelled/destroyed target"), CompleteDead.bSuccess);

	AActor* SecondTargetA = WorldA.Get()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParams);
	const FPGXInteractionResult RegSecond = CompA->RegisterTarget(SecondTargetA, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Second")));
	const FPGXInteractionResult BeginSecond = CompA->BeginInteraction(RegSecond.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	TestTrue(TEXT("Second action active before EndPlay"), BeginSecond.bSuccess && CompA->GetActiveInteractionCount() == 1);

	OwnerA->Destroy();
	TestEqual(TEXT("EndPlay/Destroy clears registered targets"), CompA->GetRegisteredTargetCount(), 0);
	TestEqual(TEXT("EndPlay/Destroy cancels active interactions"), CompA->GetActiveInteractionCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_StabilizationSpatialNaNAndLWCTest,
	"PGX.Interaction.Stabilization.SpatialNaNAndLWC", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_StabilizationSpatialNaNAndLWCTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	AActor* Interactor = PGXInteractionAutomation::MakeActorAtLocation(FVector(100000000.0, 0.0, 0.0));
	AActor* Closer = PGXInteractionAutomation::MakeActorAtLocation(FVector(100000050.0, 0.0, 0.0));
	AActor* Farther = PGXInteractionAutomation::MakeActorAtLocation(FVector(100000100.0, 0.0, 0.0));

	// UE 5.8 correctly refuses invalid scene transforms. Test the PGX candidate
	// filter directly rather than corrupting an actor just to reach its guard.
	const float NaNValue = std::numeric_limits<float>::quiet_NaN();
	const FVector InvalidCandidate(static_cast<double>(NaNValue), 0.0, 0.0);
	double DistanceSq = 123.0;
	EPGXInteractionResultCode Rejection = EPGXInteractionResultCode::TargetOutOfRange;
	TestFalse(TEXT("Reject a non-finite target before ranking"),
		PGXInteractionInternal::TryMeasureCandidate(Interactor->GetActorLocation(), InvalidCandidate,
			200.0 * 200.0, DistanceSq, Rejection));
	TestEqual(TEXT("Non-finite target has a typed rejection"), Rejection, EPGXInteractionResultCode::InvalidTarget);
	TestEqual(TEXT("Rejected target does not produce a distance"), DistanceSq, 123.0);
	const FPGXInteractionResult RegFar = Interaction->RegisterTarget(Farther, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Far")), 5);
	const FPGXInteractionResult RegClose = Interaction->RegisterTarget(Closer, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::FromString(TEXT("Close")), 5);

	TestTrue(TEXT("Both finite LWC candidates are registered"), RegFar.bSuccess && RegClose.bSuccess);
	const FPGXInteractionQueryResult NaNOriginRes = Interaction->QueryBestTargetFromLocation(Interactor, FVector(static_cast<double>(NaNValue), 0.0, 0.0), 500.0f, false);
	const FPGXInteractionQueryResult NaNRangeRes = Interaction->QueryBestTargetFromLocation(Interactor, Interactor->GetActorLocation(), NaNValue, false);
	const FPGXInteractionQueryResult InfRangeRes = Interaction->QueryBestTargetFromLocation(Interactor, Interactor->GetActorLocation(), std::numeric_limits<float>::infinity(), false);
	const FPGXInteractionQueryResult NaNPromptRes = Interaction->BuildPromptSnapshot(RegClose.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag(), NaNValue);
	const FPGXInteractionQueryResult EmptyPromptRes = Interaction->BuildPromptSnapshot(PGXInteractionAutomation::MakeInteractionComponent()->RegisterTarget(PGXInteractionAutomation::MakeActor(), TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty()).TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag(), 10.0f);

	TestFalse(TEXT("NaN Origin rejected"), NaNOriginRes.bSuccess);
	TestFalse(TEXT("NaN MaxRange rejected"), NaNRangeRes.bSuccess);
	TestFalse(TEXT("Inf MaxRange rejected"), InfRangeRes.bSuccess);
	TestFalse(TEXT("NaN distance in BuildPromptSnapshot rejected"), NaNPromptRes.bSuccess);
	TestFalse(TEXT("BuildPromptSnapshot rejects foreign handle"), EmptyPromptRes.bSuccess);

	const FPGXInteractionQueryResult LwcBest = Interaction->QueryBestTargetFromLocation(Interactor, Interactor->GetActorLocation(), 200.0f, false);
	TestTrue(TEXT("LWC query finds a finite target"), LwcBest.bSuccess);
	TestEqual(TEXT("Closer LWC target wins tie at equal priority"), LwcBest.PromptSnapshot.TargetHandle, RegClose.TargetHandle);

	const FPGXInteractionResult RegEmptyPrompt = Interaction->RegisterTarget(PGXInteractionAutomation::MakeActor(), TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty(), 1);
	const FPGXInteractionQueryResult BuiltEmpty = Interaction->BuildPromptSnapshot(RegEmptyPrompt.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag(), 10.0f);
	TestTrue(TEXT("Empty PromptText succeeds with bHasPrompt == false"), BuiltEmpty.bSuccess && !BuiltEmpty.PromptSnapshot.bHasPrompt);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_StabilizationObservabilityAndHistoryTest,
	"PGX.Interaction.Stabilization.ObservabilityAndHistory", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_StabilizationObservabilityAndHistoryTest::RunTest(const FString& Parameters)
{
	UPGXInteractionComponent* Interaction = PGXInteractionAutomation::MakeInteractionComponent();
	Interaction->InteractionRange = 450.0f;
	Interaction->bCheckLineOfSight = true;
	Interaction->MaxFacingAngleDegrees = 60.0f;
	Interaction->MaxResolvedRecordHistory = 4;

	const FPGXJsonValue Json = Interaction->ToJson();
	UPGXInteractionComponent* Restored = PGXInteractionAutomation::MakeInteractionComponent();
	const FPGXValidationResult RestoreRes = Restored->FromJson(Json);
	TestTrue(TEXT("InteractionComponent observability round-trip succeeds"), RestoreRes.bValid);
	TestTrue(TEXT("InteractionRange preserved across JSON"), FMath::IsNearlyEqual(Restored->InteractionRange, 450.0f));
	TestTrue(TEXT("bCheckLineOfSight preserved across JSON"), Restored->bCheckLineOfSight);
	TestTrue(TEXT("MaxFacingAngleDegrees preserved across JSON"), FMath::IsNearlyEqual(Restored->MaxFacingAngleDegrees, 60.0f));
	TestEqual(TEXT("MaxResolvedRecordHistory preserved across JSON"), Restored->MaxResolvedRecordHistory, 4);

	FPGXJsonValue BadJson;
	BadJson.JsonString = TEXT("{\"schema\":{\"type\":\"WrongType\",\"version\":\"1.0.0\"},\"data\":{}}");
	TestFalse(TEXT("Mismatched schema type rejected"), Restored->FromJson(BadJson).bValid);

	const IPGXObservable* CondObs = Cast<IPGXObservable>(GetDefault<UPGXInteractionCondition>());
	const IPGXObservable* PromptObs = Cast<IPGXObservable>(GetDefault<UPGXInteractionPrompt>());
	TestNotNull(TEXT("UPGXInteractionCondition implements IPGXObservable"), CondObs);
	TestNotNull(TEXT("UPGXInteractionPrompt implements IPGXObservable"), PromptObs);
	if (CondObs && PromptObs)
	{
		TestTrue(TEXT("Condition ToJson non-empty"), !CondObs->ToJson().IsEmpty());
		TestTrue(TEXT("Prompt ToJson non-empty"), !PromptObs->ToJson().IsEmpty());
	}

	const UFunction* SetPromptFn = UPGXInteractionPrompt::StaticClass()->FindFunctionByName(TEXT("SetPromptText"));
	TestNotNull(TEXT("SetPromptText UFunction found"), SetPromptFn);
	if (SetPromptFn)
	{
		TestTrue(TEXT("SetPromptText is BlueprintCallable"), SetPromptFn->HasAnyFunctionFlags(FUNC_BlueprintCallable));
	}

	AActor* Target = PGXInteractionAutomation::MakeActor();
	const FPGXInteractionResult Reg = Interaction->RegisterTarget(Target, TAG_PGX_Interaction_Target_Generic.GetTag(), FText::GetEmpty());
	for (int32 i = 0; i < 8; ++i)
	{
		const FPGXInteractionResult Begin = Interaction->BeginInteraction(Reg.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
		Interaction->CompleteInteraction(Begin.ActionHandle);
	}
	TestTrue(TEXT("Resolved interaction history bounded to MaxResolvedRecordHistory"), Interaction->GetInteractionRecordCount() <= Interaction->MaxResolvedRecordHistory);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInteraction_StabilizationInteractableAndConditionWiringTest,
	"PGX.Interaction.Stabilization.InteractableAndConditionWiring", PGX_INTERACTION_AUTOMATION_FLAGS)
bool FPGXInteraction_StabilizationInteractableAndConditionWiringTest::RunTest(const FString& Parameters)
{
	PGXInteractionAutomation::FScopedInteractionGameInstance Fixture(*this, TEXT("PGXInteraction_WiringWorld"));
	UWorld* World = Fixture.GetWorld();
	UGameInstance* GI = Fixture.GetGameInstance();
	if (!World || !GI)
	{
		return false;
	}

	UPGXMessageSubsystem* MessageBus = GI->GetSubsystem<UPGXMessageSubsystem>();
	TestNotNull(TEXT("MessageSubsystem available"), MessageBus);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* InteractorOwner = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	APGXInteractionTestActor* InteractableTarget = World->SpawnActor<APGXInteractionTestActor>(APGXInteractionTestActor::StaticClass(), FTransform(FVector(50.0, 0.0, 0.0)), Params);
	InteractableTarget->InterfacePromptText = FText::FromString(TEXT("Open Door"));

	UPGXInteractionComponent* Comp = NewObject<UPGXInteractionComponent>(InteractorOwner, UPGXInteractionComponent::StaticClass(), NAME_None, RF_Transient);
	InteractorOwner->AddInstanceComponent(Comp);
	Comp->RegisterComponent();

	UPGXInteractionTestCondition* Cond = NewObject<UPGXInteractionTestCondition>(Comp, UPGXInteractionTestCondition::StaticClass(), NAME_None, RF_Transient);
	Cond->ExpectedActionTag = TAG_PGX_Interaction_Action_Default.GetTag();
	TestNotNull(TEXT("Condition inside InteractionComponent resolves GetWorld()"), Cond->GetWorld());

	UPGXInteractionTestCondition* DeadCond = NewObject<UPGXInteractionTestCondition>(GetTransientPackage(), UPGXInteractionTestCondition::StaticClass(), NAME_None, RF_Transient);
	DeadCond->MarkAsGarbage();
	const FPGXInteractionResult DeadCondRes = Comp->EvaluateConditionTyped(DeadCond, InteractorOwner);
	TestFalse(TEXT("Garbage condition rejected safely"), DeadCondRes.bSuccess);
	TestTrue(TEXT("Garbage condition returns ConditionFailed"), DeadCondRes.Code == EPGXInteractionResultCode::ConditionFailed);

	const FPGXInteractionResult Reg = Comp->RegisterTargetConfigured(
		InteractableTarget,
		TAG_PGX_Interaction_Target_Generic.GetTag(),
		FText::GetEmpty(),
		10,
		Cond,
		TAG_PGX_Interaction_Action_Default.GetTag(),
		0.0f);
	TestTrue(TEXT("Configured registration succeeds"), Reg.bSuccess);

	int32 FocusEvents = 0;
	int32 StartedEvents = 0;
	int32 CompletedEvents = 0;
	const FDelegateHandle FocusHandle = Comp->OnFocusChangedNative.AddLambda([&FocusEvents](const FPGXInteractionPromptSnapshot&) { ++FocusEvents; });
	const FDelegateHandle StartHandle = Comp->OnInteractionStartedNative.AddLambda([&StartedEvents](const FPGXInteractionRecord&) { ++StartedEvents; });
	const FDelegateHandle CompleteHandle = Comp->OnInteractionCompletedNative.AddLambda([&CompletedEvents](const FPGXInteractionRecord&) { ++CompletedEvents; });

	InteractableTarget->bAllowInteract = false;
	const FPGXInteractionQueryResult BlockedQuery = Comp->UpdateFocus(-1.0f, true);
	TestFalse(TEXT("CanInteract=false blocks query"), BlockedQuery.bSuccess);
	TestTrue(TEXT("CanInteract=false reports ConditionFailed"), BlockedQuery.Code == EPGXInteractionResultCode::ConditionFailed);

	InteractableTarget->bAllowInteract = true;
	Cond->bShouldPass = false;
	const FPGXInteractionResult BlockedBegin = Comp->BeginInteraction(Reg.TargetHandle, TAG_PGX_Interaction_Action_Default.GetTag());
	TestFalse(TEXT("Condition=false blocks BeginInteraction"), BlockedBegin.bSuccess);

	Cond->bShouldPass = true;
	const FPGXInteractionQueryResult ReadyQuery = Comp->UpdateFocus(-1.0f, true);
	TestTrue(TEXT("Eligible query succeeds"), ReadyQuery.bSuccess);
	TestTrue(TEXT("Prompt text falls back to IPGXInteractable::GetInteractionPromptText"), ReadyQuery.PromptSnapshot.PromptText.ToString() == TEXT("Open Door"));
	TestEqual(TEXT("UpdateFocus emitted OnFocusChanged"), FocusEvents, 1);

	InteractableTarget->bCompleteOnInteract = true;
	InteractableTarget->ReentrantComponent = Comp;
	const FPGXInteractionResult BeginRes = Comp->BeginInteraction(ReadyQuery.PromptSnapshot.TargetHandle, ReadyQuery.PromptSnapshot.ActionTag);
	TestTrue(TEXT("Reentrant OnInteract completion succeeds cleanly"), BeginRes.bSuccess);
	TestTrue(TEXT("Post-callback state reflects synchronous completion"), BeginRes.State == EPGXInteractionActionState::Completed);
	TestEqual(TEXT("Execute_OnInteract invoked once"), InteractableTarget->InteractCallCount, 1);
	TestEqual(TEXT("Started event emitted"), StartedEvents, 1);
	TestEqual(TEXT("Completed event emitted"), CompletedEvents, 1);

	Comp->OnFocusChangedNative.Remove(FocusHandle);
	Comp->OnInteractionStartedNative.Remove(StartHandle);
	Comp->OnInteractionCompletedNative.Remove(CompleteHandle);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

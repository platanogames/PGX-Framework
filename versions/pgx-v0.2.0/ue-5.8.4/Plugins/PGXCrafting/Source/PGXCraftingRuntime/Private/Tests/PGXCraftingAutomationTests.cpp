// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "CoreMinimal.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Observability/PGXObservable.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXCraftingBlueprintLibrary.h"
#include "PGXCraftingSubsystem.h"
#include "PGXCraftingTypes.h"
#include "Tags/PGXCraftingTags.h"

namespace PGXCraftingAutomation
{
#define PGX_CRAFTING_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	struct FScopedGameInstanceFixture
	{
		explicit FScopedGameInstanceFixture(FAutomationTestBase& InTest, const TCHAR* WorldName = TEXT("PGXCraftingAutomationWorld"))
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXCrafting automation setup failed: engine is unavailable."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXCrafting automation setup failed: could not create transient GameInstance."));
				return;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(WorldName);
			if (!GameInstance->GetWorld())
			{
				Test.AddError(TEXT("PGXCrafting automation setup failed: standalone GameInstance has no World."));
			}
		}

		~FScopedGameInstanceFixture()
		{
			Shutdown();
		}

		void Shutdown()
		{
			if (!GameInstance || bShutdown)
			{
				return;
			}

			const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
			GameInstance->Shutdown();
			bShutdown = true;
			if (GameInstance->IsRooted())
			{
				GameInstance->RemoveFromRoot();
			}
			GameInstance = nullptr;
		}

		FScopedGameInstanceFixture(const FScopedGameInstanceFixture&) = delete;
		FScopedGameInstanceFixture& operator=(const FScopedGameInstanceFixture&) = delete;

		UWorld* GetWorld() const { return GameInstance ? GameInstance->GetWorld() : nullptr; }

		UPGXCraftingSubsystem* GetCraftingSubsystem() const
		{
			UPGXCraftingSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UPGXCraftingSubsystem>() : nullptr;
			if (!Subsystem)
			{
				Test.AddError(TEXT("PGXCrafting automation setup failed: UPGXCraftingSubsystem was not created."));
				return nullptr;
			}
			return Subsystem;
		}

	private:
		FAutomationTestBase& Test;
		TObjectPtr<UGameInstance> GameInstance = nullptr;
		bool bShutdown = false;
	};

	FPGXCraftingResourceQuantity MakeResource(FGameplayTag ResourceTag, int32 Quantity = 1)
	{
		FPGXCraftingResourceQuantity Resource;
		Resource.ResourceTag = ResourceTag;
		Resource.Quantity = Quantity;
		return Resource;
	}

	FPGXCraftingRecipeDefinition MakeRecipe(bool bSupportedByBaseline = true, float DurationSeconds = 0.1f)
	{
		FPGXCraftingRecipeDefinition Recipe;
		Recipe.RecipeTag = TAG_PGX_Crafting_Recipe_Default.GetTag();
		Recipe.CategoryTag = TAG_PGX_Crafting_Category_Generic.GetTag();
		Recipe.DisplayName = FText::FromString(TEXT("Automation Recipe"));
		Recipe.Inputs.Add(MakeResource(TAG_PGX_Crafting_Resource_Input.GetTag(), 2));
		Recipe.Outputs.Add(MakeResource(TAG_PGX_Crafting_Resource_Output.GetTag(), 1));
		Recipe.CraftDurationSeconds = DurationSeconds;
		Recipe.bIsSupportedByBaseline = bSupportedByBaseline;
		return Recipe;
	}

	FPGXCraftRequest MakeRequest(bool bSimulateOnly = false, FName OwnerId = NAME_None, int32 Quantity = 1)
	{
		FPGXCraftRequest Request;
		Request.RecipeTag = TAG_PGX_Crafting_Recipe_Default.GetTag();
		Request.Quantity = Quantity;
		Request.SourceTag = TAG_PGX_Crafting_Source_Automation.GetTag();
		Request.OwnerId = OwnerId;
		Request.bSimulateOnly = bSimulateOnly;
		return Request;
	}

	bool ValidateBaselineUtility(UPGXCraftingSubsystem* Subsystem, TArray<FString>& OutIssues)
	{
		if (!IsValid(Subsystem))
		{
			OutIssues.Add(TEXT("Subsystem is invalid."));
			return false;
		}

		const FPGXCraftingResult RegisterResult = Subsystem->RegisterRecipe(MakeRecipe());
		if (!RegisterResult.bSuccess)
		{
			OutIssues.Add(TEXT("Baseline recipe registration failed."));
		}

		const FPGXCraftingResult SimulationResult = Subsystem->SimulateCraft(MakeRequest(true));
		if (!SimulationResult.bSuccess || SimulationResult.State != EPGXCraftJobState::Completed)
		{
			OutIssues.Add(TEXT("Baseline simulation did not complete."));
		}

		if (Subsystem->GetCraftJobCount() != 0)
		{
			OutIssues.Add(TEXT("Simulation mutated craft job state."));
		}

		return OutIssues.Num() == 0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_RecipeRegisterSuccessAutomationTest,
	"PGX.Crafting.Behavior.RecipeRegisterSuccess", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_RecipeRegisterSuccessAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	const FPGXCraftingResult Result = Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe());

	TestTrue(TEXT("RecipeRegisterSuccess succeeds"), Result.bSuccess);
	TestTrue(TEXT("RecipeRegisterSuccess tag stored"), Subsystem->HasRecipe(TAG_PGX_Crafting_Recipe_Default.GetTag()));
	TestEqual(TEXT("RecipeRegisterSuccess count"), Subsystem->GetRegisteredRecipeCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_DuplicateRecipeTypedFailureAutomationTest,
	"PGX.Crafting.Behavior.DuplicateRecipeTypedFailure", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_DuplicateRecipeTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	const FPGXCraftingResult FirstResult = Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe());
	const FPGXCraftingResult DuplicateResult = Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe());

	TestTrue(TEXT("DuplicateRecipe setup succeeds"), FirstResult.bSuccess);
	TestFalse(TEXT("DuplicateRecipe second registration fails"), DuplicateResult.bSuccess);
	TestTrue(TEXT("DuplicateRecipe typed code"), DuplicateResult.Code == EPGXCraftingResultCode::DuplicateRecipe);
	TestFalse(TEXT("DuplicateRecipe visible message"), DuplicateResult.Message.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_InvalidRecipeTypedFailureAutomationTest,
	"PGX.Crafting.Behavior.InvalidRecipeTypedFailure", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_InvalidRecipeTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	FPGXCraftingRecipeDefinition Recipe = PGXCraftingAutomation::MakeRecipe();
	Recipe.Outputs.Reset();

	const FPGXCraftingResult Result = Subsystem->RegisterRecipe(Recipe);

	TestFalse(TEXT("InvalidRecipe registration fails"), Result.bSuccess);
	TestTrue(TEXT("InvalidRecipe typed code"), Result.Code == EPGXCraftingResultCode::InvalidRecipe);
	TestEqual(TEXT("InvalidRecipe count unchanged"), Subsystem->GetRegisteredRecipeCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_RequestRecipeNotFoundAutomationTest,
	"PGX.Crafting.Behavior.RequestRecipeNotFound", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_RequestRecipeNotFoundAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	const FPGXCraftingResult Result = Subsystem->ValidateCraftRequest(PGXCraftingAutomation::MakeRequest());

	TestFalse(TEXT("RecipeNotFound request fails"), Result.bSuccess);
	TestTrue(TEXT("RecipeNotFound typed code"), Result.Code == EPGXCraftingResultCode::RecipeNotFound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_SimulationNoMutationAutomationTest,
	"PGX.Crafting.Behavior.SimulationNoMutation", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_SimulationNoMutationAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	TestTrue(TEXT("Setup recipe"), Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe()).bSuccess);
	const FPGXCraftingResult Result = Subsystem->SimulateCraft(PGXCraftingAutomation::MakeRequest(true));

	TestTrue(TEXT("SimulationNoMutation succeeds"), Result.bSuccess);
	TestTrue(TEXT("SimulationNoMutation completed state"), Result.State == EPGXCraftJobState::Completed);
	TestEqual(TEXT("SimulationNoMutation no jobs created"), Subsystem->GetCraftJobCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_StartCompleteJobAutomationTest,
	"PGX.Crafting.Behavior.StartCompleteJob", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_StartCompleteJobAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	TestTrue(TEXT("Setup recipe"), Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe()).bSuccess);
	const FPGXCraftingResult StartResult = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest());
	const FPGXCraftingResult CompleteResult = Subsystem->CompleteCraftForTesting(StartResult.Handle, TEXT("Automation complete"));

	TestTrue(TEXT("StartComplete start succeeds"), StartResult.bSuccess);
	TestTrue(TEXT("StartComplete handle valid"), StartResult.Handle.IsValid());
	TestTrue(TEXT("StartComplete complete succeeds"), CompleteResult.bSuccess);
	TestTrue(TEXT("StartComplete completed state"), CompleteResult.State == EPGXCraftJobState::Completed);
	TestEqual(TEXT("StartComplete active count"), Subsystem->GetActiveCraftJobCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_CancelCleanupJobAutomationTest,
	"PGX.Crafting.Behavior.CancelCleanupJob", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_CancelCleanupJobAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	TestTrue(TEXT("Setup recipe"), Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe()).bSuccess);
	const FPGXCraftingResult StartResult = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest());
	const FPGXCraftingResult CancelResult = Subsystem->CancelCraft(StartResult.Handle, TEXT("Automation cancel"));

	TestTrue(TEXT("CancelCleanup start succeeds"), StartResult.bSuccess);
	TestTrue(TEXT("CancelCleanup cancel succeeds"), CancelResult.bSuccess);
	TestTrue(TEXT("CancelCleanup cancelled state"), CancelResult.State == EPGXCraftJobState::Cancelled);
	TestEqual(TEXT("CancelCleanup removed count"), Subsystem->CleanupResolvedCraftJobs(), 1);
	TestEqual(TEXT("CancelCleanup job count"), Subsystem->GetCraftJobCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_BudgetTypedFailureAutomationTest,
	"PGX.Crafting.Behavior.BudgetTypedFailure", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_BudgetTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	TestTrue(TEXT("Setup recipe"), Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe()).bSuccess);
	Subsystem->SetMaxActiveCraftJobsForTesting(1);
	const FPGXCraftingResult FirstResult = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest());
	const FPGXCraftingResult BudgetResult = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest());

	TestTrue(TEXT("BudgetFailure setup succeeds"), FirstResult.bSuccess);
	TestFalse(TEXT("BudgetFailure second job fails"), BudgetResult.bSuccess);
	TestTrue(TEXT("BudgetFailure typed code is CapacityExhausted"), BudgetResult.Code == EPGXCraftingResultCode::CapacityExhausted);
	TestEqual(TEXT("BudgetFailure active count unchanged"), Subsystem->GetActiveCraftJobCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_BaselineUtilityNoIssuesAutomationTest,
	"PGX.Crafting.Behavior.BaselineUtilityNoIssues", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_BaselineUtilityNoIssuesAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	TArray<FString> Issues;
	const bool bPassed = PGXCraftingAutomation::ValidateBaselineUtility(Subsystem, Issues);

	TestTrue(TEXT("BaselineUtility passes"), bPassed);
	TestEqual(TEXT("BaselineUtility issue count"), Issues.Num(), 0);
	return true;
}

// ============================================================================
// EN: Observability contract tests
// ES: Pruebas de contrato de observabilidad
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_ObservableRecipeDefinitionAutomationTest,
	"PGX.Crafting.Serialization.ObservableRecipeDefinition", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_ObservableRecipeDefinitionAutomationTest::RunTest(const FString& Parameters)
{
	UPGXRecipeDefinition* Asset = NewObject<UPGXRecipeDefinition>(GetTransientPackage(), UPGXRecipeDefinition::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Recipe definition asset"), Asset))
	{
		return false;
	}
	Asset->Recipe = PGXCraftingAutomation::MakeRecipe();

	TestTrue(TEXT("Recipe asset implements IPGXObservable"), UPGXRecipeDefinition::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	const FPGXJsonValue Json = Asset->ToJson();
	const FString ExpectedType = FString::Printf(TEXT("\"type\":\"%s\""), *Asset->GetClass()->GetName());
	TestFalse(TEXT("Recipe observable ToJson non-empty"), Json.IsEmpty());
	TestTrue(TEXT("Recipe JSON contains type"), Json.JsonString.Contains(ExpectedType));
	TestTrue(TEXT("Recipe JSON contains concrete data"), Json.JsonString.Contains(TEXT("InputCount")));
	TestEqual(TEXT("Recipe schema version"), Asset->GetSchemaVersion(), UPGXRecipeDefinition::SchemaVersion);

	const FPGXSchemaDescriptor Descriptor = Asset->GetSchemaDescriptor();
	TestEqual(TEXT("Recipe descriptor type"), Descriptor.TypeName, UPGXRecipeDefinition::StaticClass()->GetFName());
	TestTrue(TEXT("Recipe descriptor fields"), Descriptor.Fields.Num() > 0);

	const FPGXValidationResult EmptyValidation = Asset->FromJson(FPGXJsonValue());
	TestFalse(TEXT("Recipe FromJson empty payload fails"), EmptyValidation.bValid);
	TestTrue(TEXT("Recipe FromJson reports errors"), EmptyValidation.Errors.Num() > 0);
	return true;
}

// ============================================================================
// EN: Stabilization regression tests
// ES: Pruebas de regresion de estabilizacion
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_StandaloneWorldReleasedTest,
    "PGX.Crafting.Fixture.StandaloneWorldReleased", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_StandaloneWorldReleasedTest::RunTest(const FString& Parameters)
{
    PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this, TEXT("PGXCraftingWorldCleanupRegression"));
    UWorld* const Original = Fixture.GetWorld();
    if (!TestNotNull(TEXT("Fixture owns a standalone world"), Original)) { return false; }
    TWeakObjectPtr<UWorld> Observed(Original);
    Fixture.Shutdown();
    Fixture.Shutdown(); // Explicit shutdown followed by teardown must remain harmless.
    TestFalse(TEXT("Stopped fixture must not root the old world"), Observed.IsValid() && Observed->IsRooted());
    bool bStillRegistered = false;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        bStillRegistered |= (Context.World() == Original);
    }
    TestFalse(TEXT("No engine context can retain the fixture world"), bStillRegistered);
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_StabilizationLifecycleAndTimersAutomationTest,
	"PGX.Crafting.Stabilization.LifecycleAndTimers", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_StabilizationLifecycleAndTimersAutomationTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Subsystem inherits UPGXGameInstanceSubsystem"), UPGXCraftingSubsystem::StaticClass()->IsChildOf(UPGXGameInstanceSubsystem::StaticClass()));

	// Uninitialized subsystem must fail cleanly rather than mutating uninitialized state.
	UGameInstance* UninitGI = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass(), NAME_None, RF_Transient);
	UPGXCraftingSubsystem* UninitializedSub = NewObject<UPGXCraftingSubsystem>(UninitGI, UPGXCraftingSubsystem::StaticClass(), NAME_None, RF_Transient);
	TestFalse(TEXT("Uninitialized subsystem reports false"), UninitializedSub->IsCraftingInitialized());
	const FPGXCraftingResult UninitRegister = UninitializedSub->RegisterRecipe(PGXCraftingAutomation::MakeRecipe());
	const FPGXCraftingResult UninitStart = UninitializedSub->StartCraft(PGXCraftingAutomation::MakeRequest());
	TestFalse(TEXT("Uninitialized RegisterRecipe rejected"), UninitRegister.bSuccess);
	TestTrue(TEXT("Uninitialized RegisterRecipe typed code"), UninitRegister.Code == EPGXCraftingResultCode::NotInitialized);
	TestFalse(TEXT("Uninitialized StartCraft rejected"), UninitStart.bSuccess);
	TestTrue(TEXT("Uninitialized StartCraft typed code"), UninitStart.Code == EPGXCraftingResultCode::NotInitialized);

	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}
	TestTrue(TEXT("Fixture subsystem initialized"), Subsystem->IsCraftingInitialized());

	int32 NativeStartedCount = 0;
	int32 NativeCompletedCount = 0;
	int32 NativeCancelledCount = 0;
	int32 NativeFailedCount = 0;
	const FDelegateHandle StartedHandle = Subsystem->OnCraftStartedNative.AddLambda([&NativeStartedCount](const FPGXCraftJobRecord&) { ++NativeStartedCount; });
	const FDelegateHandle CompletedHandle = Subsystem->OnCraftCompletedNative.AddLambda([&NativeCompletedCount](const FPGXCraftJobRecord&) { ++NativeCompletedCount; });
	const FDelegateHandle CancelledHandle = Subsystem->OnCraftCancelledNative.AddLambda([&NativeCancelledCount](const FPGXCraftJobRecord&) { ++NativeCancelledCount; });
	const FDelegateHandle FailedHandle = Subsystem->OnCraftFailedNative.AddLambda([&NativeFailedCount](const FPGXCraftJobRecord&) { ++NativeFailedCount; });

	// Register zero-duration recipe: completes immediately without leaking an active timer/slot.
	TestTrue(TEXT("Register zero-duration recipe"), Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe(true, 0.0f)).bSuccess);
	const FPGXCraftingResult InstantResult = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest());
	TestTrue(TEXT("Instant craft succeeds"), InstantResult.bSuccess);
	TestTrue(TEXT("Instant craft completes immediately"), InstantResult.State == EPGXCraftJobState::Completed);
	TestEqual(TEXT("Instant craft leaves zero active jobs"), Subsystem->GetActiveCraftJobCount(), 0);
	TestEqual(TEXT("Native started + completed fired once"), NativeStartedCount, 1);
	TestEqual(TEXT("Native completed fired once"), NativeCompletedCount, 1);

	// Double resolution rejected with AlreadyResolved.
	const FPGXCraftingResult DoubleComplete = Subsystem->CompleteCraft(InstantResult.Handle, TEXT("Repeat"));
	TestFalse(TEXT("Double complete rejected"), DoubleComplete.bSuccess);
	TestTrue(TEXT("Double complete typed code"), DoubleComplete.Code == EPGXCraftingResultCode::AlreadyResolved);

	// Unregister and replace with positive duration recipe for Active -> Cancelled / Failed lifecycle tests.
	TestTrue(TEXT("Unregister default recipe"), Subsystem->UnregisterRecipe(TAG_PGX_Crafting_Recipe_Default.GetTag()).bSuccess);
	TestFalse(TEXT("Recipe removed after UnregisterRecipe"), Subsystem->HasRecipe(TAG_PGX_Crafting_Recipe_Default.GetTag()));
	TestTrue(TEXT("Register timed recipe"), Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe(true, 5.0f)).bSuccess);

	const FPGXCraftingResult TimedActive = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, FName(TEXT("CrafterA"))));
	const FPGXCraftingResult TimedToCancel = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, FName(TEXT("CrafterB"))));
	const FPGXCraftingResult TimedToFail = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, FName(TEXT("CrafterC"))));
	TestTrue(TEXT("Timed active started"), TimedActive.bSuccess && TimedActive.State == EPGXCraftJobState::Active);
	TestEqual(TEXT("Three timed jobs active"), Subsystem->GetActiveCraftJobCount(), 3);

	const FPGXCraftingResult CancelDefaultMsg = Subsystem->CancelCraft(TimedToCancel.Handle);
	TestTrue(TEXT("Cancel with default empty message succeeds"), CancelDefaultMsg.bSuccess);
	TestFalse(TEXT("Cancel fallback message non-empty"), CancelDefaultMsg.Message.IsEmpty());

	const FPGXCraftingResult FailResult = Subsystem->FailCraft(TimedToFail.Handle, TEXT("Station interrupted"));
	TestTrue(TEXT("FailCraft succeeds"), FailResult.bSuccess);
	TestTrue(TEXT("FailCraft state is Failed"), FailResult.State == EPGXCraftJobState::Failed);

	// CleanupResolvedCraftJobs removes Instant + Cancelled + Failed (3), preserving TimedActive (1).
	TestEqual(TEXT("Cleanup removes 3 resolved jobs"), Subsystem->CleanupResolvedCraftJobs(), 3);
	TestEqual(TEXT("Active job preserved across cleanup"), Subsystem->GetActiveCraftJobCount(), 1);
	TestEqual(TEXT("Total job count matches active job"), Subsystem->GetCraftJobCount(), 1);

	FPGXCraftJobRecord ActiveRecord;
	TestTrue(TEXT("GetCraftJob finds active record"), Subsystem->GetCraftJob(TimedActive.Handle, ActiveRecord));
	TestEqual(TEXT("Active record owner preserved"), ActiveRecord.Request.OwnerId, FName(TEXT("CrafterA")));
	TestTrue(TEXT("RemainingDurationSeconds populated"), ActiveRecord.RemainingDurationSeconds > 0.0);

	// Snapshot capture + restore preserves active and registered state.
	const FPGXCraftingSaveSnapshot Snapshot = Subsystem->CaptureCraftingSnapshot();
	TestTrue(TEXT("RestoreCraftingSnapshot succeeds"), Subsystem->RestoreCraftingSnapshot(Snapshot));
	TestEqual(TEXT("Snapshot restores active count"), Subsystem->GetActiveCraftJobCount(), 1);
	TestTrue(TEXT("Snapshot restores recipe"), Subsystem->HasRecipe(TAG_PGX_Crafting_Recipe_Default.GetTag()));

	// Cleanup delegate handles cleanly.
	Subsystem->OnCraftStartedNative.Remove(StartedHandle);
	Subsystem->OnCraftCompletedNative.Remove(CompletedHandle);
	Subsystem->OnCraftCancelledNative.Remove(CancelledHandle);
	Subsystem->OnCraftFailedNative.Remove(FailedHandle);

	TestEqual(TEXT("Started broadcast count"), NativeStartedCount, 4);
	TestEqual(TEXT("Completed broadcast count"), NativeCompletedCount, 1);
	TestEqual(TEXT("Cancelled broadcast count"), NativeCancelledCount, 1);
	TestEqual(TEXT("Failed broadcast count"), NativeFailedCount, 1);

	// Post-shutdown subsystem must fail cleanly.
	TWeakObjectPtr<UPGXCraftingSubsystem> WeakSub(Subsystem);
	Fixture.Shutdown();
	if (WeakSub.IsValid())
	{
		TestFalse(TEXT("Subsystem marked uninitialized after shutdown"), WeakSub->IsCraftingInitialized());
		TestTrue(TEXT("StartCraft after shutdown returns NotInitialized"),
			WeakSub->StartCraft(PGXCraftingAutomation::MakeRequest()).Code == EPGXCraftingResultCode::NotInitialized);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_StabilizationOverflowDuplicatesAndOwnerQuotaAutomationTest,
	"PGX.Crafting.Stabilization.OverflowDuplicatesAndOwnerQuota", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_StabilizationOverflowDuplicatesAndOwnerQuotaAutomationTest::RunTest(const FString& Parameters)
{
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	// Reject duplicate resource tags inside Inputs / Outputs.
	FPGXCraftingRecipeDefinition DupInputRecipe = PGXCraftingAutomation::MakeRecipe();
	DupInputRecipe.Inputs.Add(PGXCraftingAutomation::MakeResource(TAG_PGX_Crafting_Resource_Input.GetTag(), 3));
	TestTrue(TEXT("Duplicate Input resource rejected"), Subsystem->RegisterRecipe(DupInputRecipe).Code == EPGXCraftingResultCode::InvalidRecipe);

	FPGXCraftingRecipeDefinition DupOutputRecipe = PGXCraftingAutomation::MakeRecipe();
	DupOutputRecipe.Outputs.Add(PGXCraftingAutomation::MakeResource(TAG_PGX_Crafting_Resource_Output.GetTag(), 2));
	TestTrue(TEXT("Duplicate Output resource rejected"), Subsystem->RegisterRecipe(DupOutputRecipe).Code == EPGXCraftingResultCode::InvalidRecipe);

	// Reject negative or non-finite CraftDurationSeconds.
	FPGXCraftingRecipeDefinition NegDurationRecipe = PGXCraftingAutomation::MakeRecipe(true, -0.5f);
	TestTrue(TEXT("Negative duration rejected"), Subsystem->RegisterRecipe(NegDurationRecipe).Code == EPGXCraftingResultCode::InvalidRecipe);

	FPGXCraftingRecipeDefinition NaNDurationRecipe = PGXCraftingAutomation::MakeRecipe(true, NAN);
	TestTrue(TEXT("NaN duration rejected"), Subsystem->RegisterRecipe(NaNDurationRecipe).Code == EPGXCraftingResultCode::InvalidRecipe);

	// Register large-quantity recipe to exercise int32 batch overflow prevention.
	FPGXCraftingRecipeDefinition HighQtyRecipe = PGXCraftingAutomation::MakeRecipe(true, 1.0f);
	HighQtyRecipe.Inputs[0].Quantity = 100000;
	HighQtyRecipe.Outputs[0].Quantity = 50000;
	TestTrue(TEXT("High-quantity valid recipe registers"), Subsystem->RegisterRecipe(HighQtyRecipe).bSuccess);

	const FPGXCraftRequest OverflowRequest = PGXCraftingAutomation::MakeRequest(false, FName(TEXT("OwnerA")), 100000);
	TestFalse(TEXT("Overflow ValidateCraftRequest fails"), Subsystem->ValidateCraftRequest(OverflowRequest).bSuccess);
	TestTrue(TEXT("Overflow ValidateCraftRequest InvalidRequest"), Subsystem->ValidateCraftRequest(OverflowRequest).Code == EPGXCraftingResultCode::InvalidRequest);
	TestFalse(TEXT("Overflow SimulateCraft fails"), Subsystem->SimulateCraft(OverflowRequest).bSuccess);
	TestFalse(TEXT("Overflow StartCraft fails without creating jobs"), Subsystem->StartCraft(OverflowRequest).bSuccess);
	TestEqual(TEXT("No jobs leaked after overflow rejection"), Subsystem->GetCraftJobCount(), 0);

	// Per-owner quota and cross-owner cancellation isolation.
	Subsystem->SetMaxActiveCraftJobs(8, 2);
	const FName OwnerA(TEXT("OwnerA"));
	const FName OwnerB(TEXT("OwnerB"));
	const FPGXCraftingResult A1 = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, OwnerA, 1));
	const FPGXCraftingResult A2 = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, OwnerA, 1));
	const FPGXCraftingResult A3 = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, OwnerA, 1));
	const FPGXCraftingResult B1 = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, OwnerB, 1));

	TestTrue(TEXT("OwnerA job 1 starts"), A1.bSuccess);
	TestTrue(TEXT("OwnerA job 2 starts"), A2.bSuccess);
	TestFalse(TEXT("OwnerA job 3 rejected by per-owner quota"), A3.bSuccess);
	TestTrue(TEXT("OwnerA quota failure typed code"), A3.Code == EPGXCraftingResultCode::CapacityExhausted);
	TestTrue(TEXT("OwnerB still able to craft within global budget"), B1.bSuccess);
	TestEqual(TEXT("OwnerA active count is 2"), Subsystem->GetActiveCraftJobCountForOwner(OwnerA), 2);
	TestEqual(TEXT("OwnerB active count is 1"), Subsystem->GetActiveCraftJobCountForOwner(OwnerB), 1);

	const FPGXCraftingResult CrossOwnerCancel = Subsystem->CancelCraftForOwner(A1.Handle, OwnerB, TEXT("Hijack attempt"));
	TestFalse(TEXT("OwnerB cannot cancel OwnerA job"), CrossOwnerCancel.bSuccess);
	TestTrue(TEXT("Cross-owner cancel returns Unauthorized"), CrossOwnerCancel.Code == EPGXCraftingResultCode::Unauthorized);
	TestTrue(TEXT("OwnerA can cancel own job"), Subsystem->CancelCraftForOwner(A1.Handle, OwnerA, TEXT("Owner cancelled")).bSuccess);

	// Bounded resolved job history: exceed MaxResolvedJobHistory (256) with instant crafts.
	TestTrue(TEXT("Unregister timed recipe"), Subsystem->UnregisterRecipe(TAG_PGX_Crafting_Recipe_Default.GetTag()).bSuccess);
	TestTrue(TEXT("Register instant recipe for history cap"), Subsystem->RegisterRecipe(PGXCraftingAutomation::MakeRecipe(true, 0.0f)).bSuccess);
	for (int32 Index = 0; Index < 265; ++Index)
	{
		const FPGXCraftingResult InstantRes = Subsystem->StartCraft(PGXCraftingAutomation::MakeRequest(false, NAME_None, 1));
		TestTrue(TEXT("Instant craft succeeds in history cap loop"), InstantRes.bSuccess);
	}
	TestEqual(TEXT("Remaining active jobs unaffected"), Subsystem->GetActiveCraftJobCount(), 2);
	TestEqual(TEXT("Resolved job history capped at 256 plus 2 active"), Subsystem->GetCraftJobCount(), 258);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCrafting_StabilizationObservabilityCatalogAndBlueprintAutomationTest,
	"PGX.Crafting.Stabilization.ObservabilityCatalogAndBlueprint", PGX_CRAFTING_AUTOMATION_FLAGS)
bool FPGXCrafting_StabilizationObservabilityCatalogAndBlueprintAutomationTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Observability registry resolves PGXRecipeDefinition"),
		FPGXObservabilityRegistry::FindClassByTypeName(TEXT("PGXRecipeDefinition")),
		UPGXRecipeDefinition::StaticClass());

	UPGXRecipeDefinition* SourceAsset = NewObject<UPGXRecipeDefinition>(GetTransientPackage(), UPGXRecipeDefinition::StaticClass(), NAME_None, RF_Transient);
	UPGXRecipeDefinition* TargetAsset = NewObject<UPGXRecipeDefinition>(GetTransientPackage(), UPGXRecipeDefinition::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Source recipe asset"), SourceAsset) || !TestNotNull(TEXT("Target recipe asset"), TargetAsset))
	{
		return false;
	}

	SourceAsset->Recipe = PGXCraftingAutomation::MakeRecipe(false, 2.5f);
	SourceAsset->Recipe.DisplayName = FText::FromString(TEXT("Line1\nTab\t\"Quoted\"\\Slash"));

	const FPGXJsonValue Json = SourceAsset->ToJson();
	TestTrue(TEXT("FromJson round-trip succeeds"), TargetAsset->FromJson(Json).bValid);
	TestEqual(TEXT("Round-trip RecipeTag matches"), TargetAsset->Recipe.RecipeTag, SourceAsset->Recipe.RecipeTag);
	TestEqual(TEXT("Round-trip DisplayName control chars preserved"), TargetAsset->Recipe.DisplayName.ToString(), SourceAsset->Recipe.DisplayName.ToString());
	TestEqual(TEXT("Round-trip Inputs count matches"), TargetAsset->Recipe.Inputs.Num(), 1);
	TestEqual(TEXT("Round-trip Outputs count matches"), TargetAsset->Recipe.Outputs.Num(), 1);
	TestEqual(TEXT("Round-trip Input Quantity matches"), TargetAsset->Recipe.Inputs[0].Quantity, 2);
	TestEqual(TEXT("Round-trip Enabled flag matches"), TargetAsset->Recipe.bIsSupportedByBaseline, false);
	TestTrue(TEXT("Round-trip CraftDurationSeconds matches"), FMath::IsNearlyEqual(TargetAsset->Recipe.CraftDurationSeconds, 2.5f));

	const FPGXSchemaDescriptor Descriptor = SourceAsset->GetSchemaDescriptor();
	const bool bHasUnwrappedRecipeTag = Descriptor.Fields.ContainsByPredicate([](const FPGXSchemaField& Field)
	{
		return Field.FieldName == TEXT("RecipeTag");
	});
	const bool bHasUnwrappedOutputs = Descriptor.Fields.ContainsByPredicate([](const FPGXSchemaField& Field)
	{
		return Field.FieldName == TEXT("Outputs");
	});
	TestTrue(TEXT("Schema descriptor exposes unwrapped RecipeTag"), bHasUnwrappedRecipeTag);
	TestTrue(TEXT("Schema descriptor exposes unwrapped Outputs"), bHasUnwrappedOutputs);

	FPGXJsonValue Malformed;
	Malformed.JsonString = TEXT("{bad");
	TestFalse(TEXT("Malformed JSON rejected"), TargetAsset->FromJson(Malformed).bValid);

	FPGXJsonValue WrongVersion;
	WrongVersion.JsonString = TEXT("{\"schema\":{\"type\":\"PGXRecipeDefinition\",\"version\":\"99.0\"},\"data\":{}}");
	TestFalse(TEXT("Unsupported schema version rejected"), TargetAsset->FromJson(WrongVersion).bValid);

	// Blueprint Library + TaggedRegistry + SimulateCraftWithSummary contract.
	PGXCraftingAutomation::FScopedGameInstanceFixture Fixture(*this);
	UWorld* World = Fixture.GetWorld();
	UPGXCraftingSubsystem* Subsystem = Fixture.GetCraftingSubsystem();
	if (!TestNotNull(TEXT("World"), World) || !TestNotNull(TEXT("Subsystem"), Subsystem))
	{
		return false;
	}

	TestEqual(TEXT("Blueprint GetCraftingSubsystem resolves"), UPGXCraftingBlueprintLibrary::GetCraftingSubsystem(World), Subsystem);
	SourceAsset->Recipe.bIsSupportedByBaseline = true;
	TestTrue(TEXT("Blueprint RegisterRecipeAsset succeeds"), UPGXCraftingBlueprintLibrary::RegisterRecipeAsset(World, SourceAsset).bSuccess);

	FPGXCraftingRecipeDefinition FetchedRecipe;
	TestTrue(TEXT("Blueprint GetRecipe succeeds"), UPGXCraftingBlueprintLibrary::GetRecipe(World, TAG_PGX_Crafting_Recipe_Default.GetTag(), FetchedRecipe));
	TestEqual(TEXT("Fetched recipe duration matches"), FetchedRecipe.CraftDurationSeconds, 2.5f);

	TestTrue(TEXT("IPGXTaggedRegistry HasEntryByTag"), Subsystem->HasEntryByTag(TAG_PGX_Crafting_Recipe_Default.GetTag()));
	TestEqual(TEXT("IPGXTaggedRegistry GetCount"), Subsystem->GetCount(), 1);
	TArray<FGameplayTag> SnapshotTags;
	Subsystem->GetSnapshot(SnapshotTags);
	TestEqual(TEXT("IPGXTaggedRegistry GetSnapshot count"), SnapshotTags.Num(), 1);

	FPGXCraftingSimulationSummary Summary;
	const FPGXCraftingResult SimResult = UPGXCraftingBlueprintLibrary::SimulateCraftWithSummary(
		World,
		PGXCraftingAutomation::MakeRequest(true, NAME_None, 3),
		Summary);
	TestTrue(TEXT("SimulateCraftWithSummary succeeds"), SimResult.bSuccess);
	TestEqual(TEXT("Scaled input quantity matches batch 3"), Summary.ScaledInputs.Num() == 1 ? Summary.ScaledInputs[0].Quantity : -1, 6);
	TestEqual(TEXT("Scaled output quantity matches batch 3"), Summary.ScaledOutputs.Num() == 1 ? Summary.ScaledOutputs[0].Quantity : -1, 3);
	TestTrue(TEXT("Scaled duration matches 3 * 2.5s"), FMath::IsNearlyEqual(Summary.TotalDurationSeconds, 7.5f));

	const FPGXCraftingResult BPStart = UPGXCraftingBlueprintLibrary::StartCraft(World, PGXCraftingAutomation::MakeRequest(false, FName(TEXT("BP")), 1));
	TestTrue(TEXT("Blueprint StartCraft succeeds"), BPStart.bSuccess);
	TestTrue(TEXT("Blueprint IsValidJobHandle"), UPGXCraftingBlueprintLibrary::IsValidJobHandle(BPStart.Handle));
	TestTrue(TEXT("Blueprint CompleteCraft succeeds"), UPGXCraftingBlueprintLibrary::CompleteCraft(World, BPStart.Handle, TEXT("BP done")).bSuccess);

	const FPGXCraftingResult DuplicateFail = Subsystem->RegisterRecipe(SourceAsset->Recipe);
	const FPGXValidationResult ValidationFail = UPGXCraftingBlueprintLibrary::ResultToValidationResult(DuplicateFail);
	TestFalse(TEXT("ResultToValidationResult maps failure"), ValidationFail.bValid);
	TestTrue(TEXT("ResultToValidationResult preserves enum code name"),
		ValidationFail.Errors.Num() == 1 && ValidationFail.Errors[0].Code == TEXT("DuplicateRecipe"));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

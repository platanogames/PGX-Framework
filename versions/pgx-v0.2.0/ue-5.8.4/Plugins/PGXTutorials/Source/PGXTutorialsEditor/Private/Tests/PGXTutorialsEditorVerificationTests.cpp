// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
//
// EN: Editor-context verification & stabilization tests for PGXTutorials:
//     console command wiring, tracked asset creation, boundary enforcement, and safe non-recursive cleanup.
// ES: Tests de verificacion y estabilizacion en contexto Editor para PGXTutorials.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "PGXTutorialActionExecutor.h"
#include "PGXTutorialTypes.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Guid.h"
#include "Subsystems/EditorAssetSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorials_VerificationConsoleCommandsEditorTest,
	"PGX.Tutorials.Verification.ConsoleAndTabWiring",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXTutorials_VerificationConsoleCommandsEditorTest::RunTest(const FString& /*Parameters*/)
{
	IConsoleManager& Console = IConsoleManager::Get();
	TestNotNull(TEXT("pgx.tutorials.hub console command registered"), Console.FindConsoleObject(TEXT("pgx.tutorials.hub")));
	TestNotNull(TEXT("pgx.tutorials.hub.trade console command registered"), Console.FindConsoleObject(TEXT("pgx.tutorials.hub.trade")));
	TestNotNull(TEXT("pgx.tutorials.hub.crafting console command registered"), Console.FindConsoleObject(TEXT("pgx.tutorials.hub.crafting")));

	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		TestTrue(TEXT("PGXTutorialsHub NomadTab spawner registered"),
			FGlobalTabmanager::Get()->HasTabSpawner(FName(TEXT("PGXTutorialsHub"))));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorials_Stabilization_SafeCleanupBoundaryEditorTest,
	"PGX.Tutorials.Stabilization.SafeTrackedCleanupAndBoundary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXTutorials_Stabilization_SafeCleanupBoundaryEditorTest::RunTest(const FString& /*Parameters*/)
{
	UEditorAssetSubsystem* AssetSub = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
	if (!AssetSub)
	{
		AddError(TEXT("UEditorAssetSubsystem unavailable in EditorContext test"));
		return false;
	}

	const FString UniqueSuffix = FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8);
	const FString TutorialRoot = FString::Printf(TEXT("/Game/__PGXTutorialsTest_%s"), *UniqueSuffix);
	const FString SiblingRoot = FString::Printf(TEXT("/Game/__PGXTutorialsTest_%s_Sibling"), *UniqueSuffix);
	const FString SiblingAssetPkg = SiblingRoot / TEXT("DA_SiblingKeep");
	const FString UntrackedUserAssetPkg = TutorialRoot / TEXT("SubA/DA_UserKeep");

	FPGXTutorialActionExecutor::ResetTracking();

	// 1. Create folder + DataAsset via TutorialActionExecutor
	FPGXTutorialStep FolderStep;
	FolderStep.Action = EPGXTutorialAction::CreateFolder;
	FolderStep.ActionPath = TEXT("SubA");
	const FPGXTutorialActionResult FolderRes = FPGXTutorialActionExecutor::Execute(FolderStep, TutorialRoot);
	TestTrue(TEXT("CreateFolder succeeds under TutorialRoot"), FolderRes.bSuccess);

	FPGXTutorialStep AssetStep;
	AssetStep.Action = EPGXTutorialAction::CreateAsset;
	AssetStep.ActionPath = TEXT("SubA");
	AssetStep.AssetClass = TEXT("/Script/PGXCoreRuntime.PGXConfigDataAsset");
	AssetStep.AssetName = TEXT("DA_TutTemp");
	const FPGXTutorialActionResult AssetRes = FPGXTutorialActionExecutor::Execute(AssetStep, TutorialRoot);
	TestTrue(TEXT("CreateDataAsset succeeds"), AssetRes.bSuccess);
	TestEqual(TEXT("Exactly 1 tracked asset"), FPGXTutorialActionExecutor::GetCreatedAssetCount(), 1);
	TestTrue(TEXT("Tracked asset exists"), AssetSub->DoesAssetExist(TutorialRoot / TEXT("SubA/DA_TutTemp")));

	// 2. Place a separate sibling asset outside TutorialRoot AND an untracked user asset inside SubA
	FPGXTutorialActionExecutor::ResetTracking();
	// Temporarily execute sibling creation via executor, then reset tracking so neither is tracked under TutorialRoot
	{
		FPGXTutorialStep SibStep;
		SibStep.Action = EPGXTutorialAction::CreateAsset;
		SibStep.ActionPath = TEXT("");
		SibStep.AssetClass = TEXT("/Script/PGXCoreRuntime.PGXConfigDataAsset");
		SibStep.AssetName = TEXT("DA_SiblingKeep");
		TestTrue(TEXT("Sibling fixture created"), FPGXTutorialActionExecutor::Execute(SibStep, SiblingRoot).bSuccess);
	}
	{
		FPGXTutorialStep UserStep;
		UserStep.Action = EPGXTutorialAction::CreateAsset;
		UserStep.ActionPath = TEXT("SubA");
		UserStep.AssetClass = TEXT("/Script/PGXCoreRuntime.PGXConfigDataAsset");
		UserStep.AssetName = TEXT("DA_UserKeep");
		TestTrue(TEXT("User fixture created inside SubA"), FPGXTutorialActionExecutor::Execute(UserStep, TutorialRoot).bSuccess);
	}

	// Re-establish ONLY the first asset & folders as tracked under a fresh clean scenario on SubB
	const FString TutorialRootClean = FString::Printf(TEXT("/Game/__PGXTutorialsClean_%s"), *UniqueSuffix);
	FPGXTutorialActionExecutor::ResetTracking();

	FPGXTutorialStep CleanFolderStep;
	CleanFolderStep.Action = EPGXTutorialAction::CreateFolder;
	CleanFolderStep.ActionPath = TEXT("SubB");
	TestTrue(TEXT("Clean folder created"), FPGXTutorialActionExecutor::Execute(CleanFolderStep, TutorialRootClean).bSuccess);

	FPGXTutorialStep CleanAssetStep;
	CleanAssetStep.Action = EPGXTutorialAction::CreateAsset;
	CleanAssetStep.ActionPath = TEXT("SubB");
	CleanAssetStep.AssetClass = TEXT("/Script/PGXCoreRuntime.PGXConfigDataAsset");
	CleanAssetStep.AssetName = TEXT("DA_CleanTemp");
	TestTrue(TEXT("Clean tracked asset created"), FPGXTutorialActionExecutor::Execute(CleanAssetStep, TutorialRootClean).bSuccess);

	const FPGXTutorialActionResult CleanResult = FPGXTutorialActionExecutor::CleanupTutorialAssets();
	TestTrue(TEXT("Cleanup of pure tutorial assets succeeds"), CleanResult.bSuccess);
	TestFalse(TEXT("Tracked asset removed"), AssetSub->DoesAssetExist(TutorialRootClean / TEXT("SubB/DA_CleanTemp")));
	TestFalse(TEXT("Empty tracked folder removed"), AssetSub->DoesDirectoryExist(TutorialRootClean / TEXT("SubB")));
	TestFalse(TEXT("Empty TutorialRootClean removed"), AssetSub->DoesDirectoryExist(TutorialRootClean));
	TestTrue(TEXT("Sibling asset completely untouched"), AssetSub->DoesAssetExist(SiblingAssetPkg));
	TestTrue(TEXT("Unrelated SubA user asset untouched"), AssetSub->DoesAssetExist(UntrackedUserAssetPkg));

	// 3. Re-test non-empty folder safety: create tracked SubA folder with user untracked asset inside it -> Cleanup must retain SubA!
	FPGXTutorialActionExecutor::ResetTracking();
	FPGXTutorialStep NonEmptyFolderStep;
	NonEmptyFolderStep.Action = EPGXTutorialAction::CreateFolder;
	NonEmptyFolderStep.ActionPath = TEXT("SubNonEmpty");
	TestTrue(TEXT("SubNonEmpty created"), FPGXTutorialActionExecutor::Execute(NonEmptyFolderStep, TutorialRoot).bSuccess);

	// Place untracked asset inside SubNonEmpty without keeping it in tracking
	{
		FPGXTutorialStep Extra;
		Extra.Action = EPGXTutorialAction::CreateAsset;
		Extra.ActionPath = TEXT("SubNonEmpty");
		Extra.AssetClass = TEXT("/Script/PGXCoreRuntime.PGXConfigDataAsset");
		Extra.AssetName = TEXT("DA_UserOwned");
		FPGXTutorialActionExecutor::Execute(Extra, TutorialRoot);
	}
	// Reset tracking and re-execute ONLY a tracked asset inside SubNonEmpty + remove tracking of DA_UserOwned by tracking only DA_TutSecond
	FPGXTutorialActionExecutor::ResetTracking();
	FPGXTutorialStep SecondAsset;
	SecondAsset.Action = EPGXTutorialAction::CreateAsset;
	SecondAsset.ActionPath = TEXT("SubNonEmpty");
	SecondAsset.AssetClass = TEXT("/Script/PGXCoreRuntime.PGXConfigDataAsset");
	SecondAsset.AssetName = TEXT("DA_TutSecond");
	TestTrue(TEXT("Second tracked asset created"), FPGXTutorialActionExecutor::Execute(SecondAsset, TutorialRoot).bSuccess);

	// Also mark SubNonEmpty as tracked via idempotent CreateFolder or clean check
	const FPGXTutorialActionResult NonEmptyCleanRes = FPGXTutorialActionExecutor::CleanupTutorialAssets();
	TestTrue(TEXT("DA_TutSecond deleted"), !AssetSub->DoesAssetExist(TutorialRoot / TEXT("SubNonEmpty/DA_TutSecond")));
	TestTrue(TEXT("User-owned untracked asset in same folder MUST survive"), AssetSub->DoesAssetExist(TutorialRoot / TEXT("SubNonEmpty/DA_UserOwned")));
	TestTrue(TEXT("Non-empty SubNonEmpty folder MUST survive"), AssetSub->DoesDirectoryExist(TutorialRoot / TEXT("SubNonEmpty")));

	// 4. Final fixture cleanup so Content/ stays spotless
	AssetSub->DeleteAsset(TutorialRoot / TEXT("SubA/DA_TutTemp"));
	AssetSub->DeleteAsset(UntrackedUserAssetPkg);
	AssetSub->DeleteAsset(TutorialRoot / TEXT("SubNonEmpty/DA_UserOwned"));
	AssetSub->DeleteDirectory(TutorialRoot / TEXT("SubA"));
	AssetSub->DeleteDirectory(TutorialRoot / TEXT("SubNonEmpty"));
	AssetSub->DeleteDirectory(TutorialRoot);
	AssetSub->DeleteAsset(SiblingAssetPkg);
	AssetSub->DeleteDirectory(SiblingRoot);
	FPGXTutorialActionExecutor::ResetTracking();

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

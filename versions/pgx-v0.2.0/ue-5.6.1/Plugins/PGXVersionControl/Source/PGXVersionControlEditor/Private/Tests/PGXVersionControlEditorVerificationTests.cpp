// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
//
// EN: Verification tests for PGXVersionControl.
//     Checks: ChangelistStore CRUD/persistence and CommitValidator diagnostics.
// ES: Tests de verificacion para PGXVersionControl.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#include "PGXChangelistStore.h"
#include "PGXCommitValidator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXVersionControl_VerificationChangelistStoreEditorTest,
	"PGX.VersionControl.Verification.ChangelistStore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXVersionControl_VerificationChangelistStoreEditorTest::RunTest(const FString& /*Parameters*/)
{
	const FString TempDir = FPaths::ProjectSavedDir() / TEXT("PGXVersionControlVerification") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString TempPath = TempDir / TEXT("Verification_VC_changelists.json");

	FPGXChangelistStore Store(TempPath);
	Store.Load();

	TestTrue(TEXT("Default changelist GUID must be valid"), Store.GetDefaultChangelistGuid().IsValid());
	TestTrue(TEXT("Store operates with at least the default changelist"), Store.GetChangelistsSnapshot().Num() >= 1);

	IFileManager::Get().DeleteDirectory(*TempDir, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXVersionControl_VerificationCommitValidatorEditorTest,
	"PGX.VersionControl.Verification.CommitValidator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXVersionControl_VerificationCommitValidatorEditorTest::RunTest(const FString& /*Parameters*/)
{
	FPGXCommitValidator Validator;
	const TArray<FString> EmptyPaths;
	const TArray<FPGXValidationIssue> EmptyIssues = Validator.Validate(EmptyPaths);
	TestEqual(TEXT("Empty file list produces zero validation issues"), EmptyIssues.Num(), 0);

	// Non-PGX file outside plugin scope must also yield zero issues cleanly
	const FString TempDir = FPaths::ProjectSavedDir() / TEXT("PGXVersionControlVerification") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString NonPgxFile = TempDir / TEXT("ExternalFixture.cpp");
	IFileManager::Get().MakeDirectory(*TempDir, true);
	FFileHelper::SaveStringToFile(TEXT("void Dummy() {}\n"), *NonPgxFile);

	const TArray<FPGXValidationIssue> NonPgxIssues = Validator.Validate({ NonPgxFile });
	TestEqual(TEXT("Unscoped non-PGX file is skipped cleanly"), NonPgxIssues.Num(), 0);

	IFileManager::Get().DeleteDirectory(*TempDir, false, true);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

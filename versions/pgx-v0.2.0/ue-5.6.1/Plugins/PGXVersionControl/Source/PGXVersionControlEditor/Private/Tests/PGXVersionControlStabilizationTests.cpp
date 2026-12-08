// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#include "PGXChangelistStore.h"
#include "PGXCommitTagger.h"
#include "PGXCommitValidator.h"
#include "PGXSourceControlSubsystem.h"
#include "PGXVersionControlSettings.h"
#include "PGXVersionControlTypes.h"
#include "Observability/PGXJsonValue.h"
#include "Editor.h"
#include "UObject/UObjectGlobals.h"

namespace PGXVCSStabilizationTestHelpers
{
	struct FScopedTempDir
	{
		FString DirPath;

		explicit FScopedTempDir(const FString& Prefix)
		{
			DirPath = FPaths::Combine(
				FPaths::ProjectSavedDir(),
				TEXT("PGXVersionControlStabilizationTests"),
				Prefix + TEXT("_") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
			IFileManager::Get().MakeDirectory(*DirPath, true);
		}

		~FScopedTempDir()
		{
			if (!DirPath.IsEmpty() && FPaths::DirectoryExists(DirPath))
			{
				IFileManager::Get().DeleteDirectory(*DirPath, false, true);
			}
		}
	};

	struct FScopedSettingsBackup
	{
		UPGXVersionControlSettings* Settings = nullptr;
		FPGXJsonValue Snapshot;

		FScopedSettingsBackup()
		{
			Settings = GetMutableDefault<UPGXVersionControlSettings>();
			if (Settings)
			{
				Snapshot = Settings->ToJson();
			}
		}

		~FScopedSettingsBackup()
		{
			if (Settings && !Snapshot.IsEmpty())
			{
				Settings->FromJson(Snapshot);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXVersionControl_PathGuardConfinementTest,
	"PGX.VersionControl.Stabilization.PathGuardConfinement",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXVersionControl_PathGuardConfinementTest::RunTest(const FString& /*Parameters*/)
{
	const FString TraversalPath = TEXT("../../OutsideEscape/changelists.json");
	FPGXChangelistStore EscapeStore(TraversalPath);

	AddExpectedError(TEXT("Rejected save path"), EAutomationExpectedErrorFlags::Contains, 2);

	EscapeStore.Load();
	TestEqual(TEXT("Load rejects path traversal with PathValidationFailed"),
		static_cast<int32>(EscapeStore.GetLastOperationResult().Status),
		static_cast<int32>(EPGXVersionControlOperationStatus::PathValidationFailed));

	const FPGXVersionControlOperationResult SaveRes = EscapeStore.SaveWithResult();
	TestFalse(TEXT("SaveWithResult rejects path traversal"), SaveRes.IsSuccess());
	TestEqual(TEXT("Save returns PathValidationFailed"),
		static_cast<int32>(SaveRes.Status),
		static_cast<int32>(EPGXVersionControlOperationStatus::PathValidationFailed));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXVersionControl_JsonErrorAndTempSafetyTest,
	"PGX.VersionControl.Stabilization.JsonAndUniqueTempSafety",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXVersionControl_JsonErrorAndTempSafetyTest::RunTest(const FString& /*Parameters*/)
{
	PGXVCSStabilizationTestHelpers::FScopedTempDir TempDir(TEXT("StoreSafety"));
	const FString StorePath = FPaths::Combine(TempDir.DirPath, TEXT("changelists.json"));

	// 1. Corrupt JSON must set JsonParseFailed, quarantine corrupt file, and stay non-dirty
	FFileHelper::SaveStringToFile(TEXT("{ bad json "), *StorePath);
	FPGXChangelistStore CorruptStore(StorePath);
	CorruptStore.Load();

	TestEqual(TEXT("Corrupt JSON reports JsonParseFailed"),
		static_cast<int32>(CorruptStore.GetLastOperationResult().Status),
		static_cast<int32>(EPGXVersionControlOperationStatus::JsonParseFailed));
	TestFalse(TEXT("Store stays non-dirty after corrupt load recovery"), CorruptStore.IsDirty());
	TestTrue(TEXT("Default changelist exists after corrupt reset"), CorruptStore.GetDefaultChangelistGuid().IsValid());

	TArray<FString> CorruptBackups;
	IFileManager::Get().FindFiles(CorruptBackups, *(TempDir.DirPath / TEXT("changelists.json.corrupt.*")), true, false);
	TestTrue(TEXT("Corrupt file is quarantined to .corrupt.<guid>"), CorruptBackups.Num() == 1);

	// 2. Version mismatch must report VersionMismatch
	FFileHelper::SaveStringToFile(TEXT("{\"version\": 99, \"changelists\": []}"), *StorePath);
	CorruptStore.Load();
	TestEqual(TEXT("Version mismatch reports VersionMismatch"),
		static_cast<int32>(CorruptStore.GetLastOperationResult().Status),
		static_cast<int32>(EPGXVersionControlOperationStatus::VersionMismatch));

	// 3. Round-trip + lock-free OnChangelistsChanged callback + .bak recovery
	const FString RoundTripPath = FPaths::Combine(TempDir.DirPath, TEXT("roundtrip.json"));
	FPGXChangelistStore Store(RoundTripPath);
	Store.Load();

	bool bDelegateSawSuccess = false;
	int32 SnapshotCountInCallback = 0;
	Store.OnChangelistsChanged.AddLambda([&Store, &bDelegateSawSuccess, &SnapshotCountInCallback]()
	{
		// Calling getters inside delegate must not deadlock or see stale LastOperationResult
		bDelegateSawSuccess = Store.GetLastOperationResult().IsSuccess();
		SnapshotCountInCallback = Store.GetChangelistsSnapshot().Num();
	});

	const FGuid ClGuid = Store.CreateChangelist(TEXT("Gameplay"), TEXT("Fix inventory sync"));
	TestTrue(TEXT("Created changelist GUID valid"), ClGuid.IsValid());
	TestTrue(TEXT("Delegate observed updated LastOperationResult without deadlock"), bDelegateSawSuccess);
	TestEqual(TEXT("Delegate observed 2 changelists in snapshot"), SnapshotCountInCallback, 2);
	TestTrue(TEXT("Move file succeeds"), Store.MoveFileToChangelist(TEXT("Plugins/PGXVersionControl/FileA.cpp"), ClGuid));
	TestTrue(TEXT("Set description succeeds"), Store.SetChangelistDescription(ClGuid, TEXT("Updated description")));

	const FPGXVersionControlOperationResult SaveResult = Store.SaveWithResult();
	TestTrue(TEXT("Atomic SaveWithResult succeeds"), SaveResult.IsSuccess());
	TestFalse(TEXT("Dirty flag cleared after successful save"), Store.IsDirty());

	// Verify no leftover .tmp files remain after save
	TArray<FString> LeftoverTmps;
	IFileManager::Get().FindFiles(LeftoverTmps, *(TempDir.DirPath / TEXT("*.tmp")), true, false);
	TestEqual(TEXT("No leftover unique .tmp files remain after SaveWithResult"), LeftoverTmps.Num(), 0);

	// Simulate missing main file + existing .bak recovery
	IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
	PF.CopyFile(*(RoundTripPath + TEXT(".bak")), *RoundTripPath);
	PF.DeleteFile(*RoundTripPath);

	FPGXChangelistStore BackupStore(RoundTripPath);
	BackupStore.Load();
	FPGXChangelist RecoveredCL;
	TestTrue(TEXT("Backup recovery restores created changelist from .bak"), BackupStore.TryGetChangelist(ClGuid, RecoveredCL));
	TestEqual(TEXT("Recovered description preserved"), RecoveredCL.Description, TEXT("Updated description"));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXVersionControl_DynamicTaggerAndTemplateTest,
	"PGX.VersionControl.Stabilization.DynamicTaggerAndTemplate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXVersionControl_DynamicTaggerAndTemplateTest::RunTest(const FString& /*Parameters*/)
{
	PGXVCSStabilizationTestHelpers::FScopedSettingsBackup SettingsGuard;
	SettingsGuard.Settings->CommitMessageTemplate = TEXT("{PREFIX} {NAME}\n\n{DESC}");
	SettingsGuard.Settings->AdditionalSystemTagMappings.Add(TEXT("CustomGameModule"), TEXT("Gameplay"));

	FPGXCommitTagger Tagger;

	// Segment-boundary checks prevent false matches from unrelated root folder names
	const TArray<FString> NonMatching = {
		TEXT("Workspace/PGXVersionControlBackup/Source/Foo.cpp")
	};
	TestEqual(TEXT("Segment boundary rejects non-exact plugin folder name"),
		Tagger.DetectSystems(NonMatching).Num(), 0);

	// Discovers enabled PGX plugins dynamically plus AdditionalSystemTagMappings
	const TArray<FString> Matching = {
		TEXT("Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Private/PGXCommitTagger.cpp"),
		TEXT("Source/CustomGameModule/Private/Game.cpp")
	};
	const TArray<FString> Tags = Tagger.DetectSystems(Matching);
	TestTrue(TEXT("Dynamic plugin tagger detects VersionControl"), Tags.Contains(TEXT("VersionControl")));
	TestTrue(TEXT("Settings AdditionalSystemTagMappings adds Gameplay tag"), Tags.Contains(TEXT("Gameplay")));

	// Template renders {PREFIX}, {NAME}, {DESC} and trims leading whitespace when empty
	const FString FullMsg = Tagger.GetCommitTemplate(TEXT("MyCL"), { TEXT("Docs") }, TEXT("Short body"));
	TestTrue(TEXT("Template includes prefix"), FullMsg.Contains(TEXT("[Docs] MyCL")));
	TestTrue(TEXT("Template includes description"), FullMsg.Contains(TEXT("Short body")));

	const FString NoTagMsg = Tagger.GetCommitTemplate(TEXT("MyCL"), {}, TEXT(""));
	TestEqual(TEXT("Empty prefix and description trim cleanly"), NoTagMsg, TEXT("MyCL"));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXVersionControl_ValidatorAndBranchParserTest,
	"PGX.VersionControl.Stabilization.ValidatorAndBranchParser",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXVersionControl_ValidatorAndBranchParserTest::RunTest(const FString& /*Parameters*/)
{
	PGXVCSStabilizationTestHelpers::FScopedSettingsBackup SettingsGuard;
	SettingsGuard.Settings->bEnablePreSubmitValidation = true;
	SettingsGuard.Settings->bValidateLogCategories = true;
	SettingsGuard.Settings->bValidateDelegateSymmetry = true;
	SettingsGuard.Settings->bValidateBuildCsDeps = false;
	SettingsGuard.Settings->bValidateNamingConventions = true;
	SettingsGuard.Settings->bValidateUPropertyAnnotation = true;

	// 1. Branch parser edge cases
	TestEqual(TEXT("Parses Branch: main"),
		UPGXSourceControlSubsystem::ExtractBranchNameFromStatusText(TEXT("Connected\nBranch: feature/vc-fixes (clean)")),
		TEXT("feature/vc-fixes"));
	TestEqual(TEXT("Parses detached HEAD commit hash"),
		UPGXSourceControlSubsystem::ExtractBranchNameFromStatusText(TEXT("HEAD detached at deadbeef")),
		TEXT("Detached (deadbeef)"));
	TestEqual(TEXT("Parses (no branch)"),
		UPGXSourceControlSubsystem::ExtractBranchNameFromStatusText(TEXT("On (no branch)")),
		TEXT("Detached HEAD"));
	TestEqual(TEXT("Empty status yields Unknown"),
		UPGXSourceControlSubsystem::ExtractBranchNameFromStatusText(TEXT("")),
		TEXT("Unknown"));

	// 2. Validator comment/string skipping & UPROPERTY pointer detection
	PGXVCSStabilizationTestHelpers::FScopedTempDir TempDir(TEXT("ValidatorFixes"));
	const FString HeaderPath = FPaths::Combine(TempDir.DirPath, TEXT("PGXValidationFixture.h"));
	const FString CppPath = FPaths::Combine(TempDir.DirPath, TEXT("PGXValidationFixture.cpp"));

	// Note: TObjectPtr without UPROPERTY and initialized raw pointer should BOTH be caught,
	// whereas multiline UPROPERTY + local pointers inside method body should NOT be flagged.
	const FString HeaderContent = TEXT(
		"#pragma once\n"
		"class UPGXValidationFixture : public UObject\n"
		"{\n"
		"\tUPROPERTY(\n"
		"\t\tEditAnywhere)\n"
		"\tTObjectPtr<UObject> ValidAnnotated;\n"
		"\tTObjectPtr<UObject> UnannotatedObjPtr;\n"
		"\tUObject* InitializedRaw = nullptr;\n"
		"\tvoid Helper(class UObject* Param)\n"
		"\t{\n"
		"\t\tUObject* LocalVar = nullptr;\n"
		"\t}\n"
		"};\n");
	FFileHelper::SaveStringToFile(HeaderContent, *HeaderPath);

	// LogTemp inside comment/string must NOT trigger, whereas array.Remove() must NOT suppress AddDynamic
	const FString CppContent = TEXT(
		"// Do not use LogTemp here\n"
		"const TCHAR* Name = TEXT(\"LogTemp\");\n"
		"void BindOnly()\n"
		"{\n"
		"\tDelegate.AddDynamic(this, &Foo::Bar);\n"
		"\tItems.Remove(0);\n"
		"}\n");
	FFileHelper::SaveStringToFile(CppContent, *CppPath);

	FPGXCommitValidator Validator;
	const TArray<FPGXValidationIssue> Issues = Validator.Validate({ HeaderPath, CppPath });

	int32 UPropertyIssueCount = 0;
	int32 LogTempIssueCount = 0;
	int32 DelegateIssueCount = 0;
	for (const FPGXValidationIssue& Issue : Issues)
	{
		if (Issue.RuleId == TEXT("UProperty.MissingTag"))
		{
			++UPropertyIssueCount;
		}
		else if (Issue.RuleId == TEXT("Log.TempUsed"))
		{
			++LogTempIssueCount;
		}
		else if (Issue.RuleId == TEXT("Delegate.NoUnbind"))
		{
			++DelegateIssueCount;
		}
	}

	TestEqual(TEXT("Both unmarked TObjectPtr and initialized raw ptr flagged; method local ignored"),
		UPropertyIssueCount, 2);
	TestEqual(TEXT("Comments and strings containing LogTemp do not false-positive"),
		LogTempIssueCount, 0);
	TestEqual(TEXT("Container .Remove() does not mask missing delegate teardown for AddDynamic"),
		DelegateIssueCount, 1);

	// Verify ValidationMode WarningOnly vs InfoOnly via active EditorSubsystem when GEditor is present
	if (GEditor)
	{
		if (UPGXSourceControlSubsystem* Sub = GEditor->GetEditorSubsystem<UPGXSourceControlSubsystem>())
		{
			SettingsGuard.Settings->ValidationMode = EPGXValidationMode::WarningOnly;
			EDataValidationResult WarnResult = EDataValidationResult::NotValidated;
			TArray<FText> WarnErrors;
			TArray<FText> WarnWarnings;
			TestTrue(TEXT("WarningOnly allows submit"),
				Sub->EvaluatePreSubmitValidation({ HeaderPath, CppPath }, WarnResult, WarnErrors, WarnWarnings));
			TestTrue(TEXT("WarningOnly populates OutWarnings"), WarnWarnings.Num() >= 1);
			TestEqual(TEXT("WarningOnly sets Valid result"),
				static_cast<int32>(WarnResult), static_cast<int32>(EDataValidationResult::Valid));

			SettingsGuard.Settings->ValidationMode = EPGXValidationMode::InfoOnly;
			EDataValidationResult InfoResult = EDataValidationResult::NotValidated;
			TArray<FText> InfoErrors;
			TArray<FText> InfoWarnings;
			TestTrue(TEXT("InfoOnly allows submit"),
				Sub->EvaluatePreSubmitValidation({ HeaderPath, CppPath }, InfoResult, InfoErrors, InfoWarnings));
			TestEqual(TEXT("InfoOnly suppresses OutWarnings"), InfoWarnings.Num(), 0);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

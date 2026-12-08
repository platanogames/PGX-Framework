// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
//
// EN: Verification tests for PGXDocs (in PGXDocsEditor).
//     Checks: DocSystem initialization + sample doc discovery, and SearchIndex indexing/querying.
// ES: Tests de verificacion para PGXDocs en PGXDocsEditor.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "PGXDocSystem.h"
#include "PGXDocSearchIndex.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_VerificationDocSystemEditorTest,
	"PGX.Docs.Verification.DocSystem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_VerificationDocSystemEditorTest::RunTest(const FString& /*Parameters*/)
{
	FDocSystem& DocSystem = FDocSystem::Get();
	const bool bWasInitialized = DocSystem.IsInitialized();

	DocSystem.Initialize();
	TestTrue(TEXT("Docs FDocSystem should be initialized after Initialize()"), DocSystem.IsInitialized());
	TestTrue(TEXT("Docs FDocSystem should discover at least one documentation entry"), DocSystem.GetDocCount() > 0);

	if (!bWasInitialized)
	{
		DocSystem.Shutdown();
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_VerificationSearchIndexEditorTest,
	"PGX.Docs.Verification.SearchIndex",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_VerificationSearchIndexEditorTest::RunTest(const FString& /*Parameters*/)
{
	FDocSearchIndex Index;
	TestEqual(TEXT("Fresh SearchIndex starts empty"), Index.GetIndexedCount(), 0);

	FDocDocument Doc;
	Doc.DocId = TEXT("sample/verify_doc");
	Doc.ModuleId = TEXT("sample");
	Doc.Title = TEXT("Verification Guide");
	Doc.RawMarkdown = TEXT("# Verification Guide\n\nSearchable verification keyword pgxverifytoken.");
	Doc.PlainText = FDocSearchIndex::StripMarkdown(Doc.RawMarkdown);
	Doc.Tags = { TEXT("verification") };
	Doc.ContentHash = FDocSearchIndex::ComputeHash(Doc.RawMarkdown);

	Index.IndexDocument(Doc);
	TestEqual(TEXT("Indexed document count should be 1"), Index.GetIndexedCount(), 1);

	const TArray<FDocSearchResult> Results = Index.Search(TEXT("pgxverifytoken"), FDocSearchFilters());
	TestEqual(TEXT("Search should locate the indexed verification document"), Results.Num(), 1);
	if (Results.Num() == 1)
	{
		TestEqual(TEXT("Search result DocId matches indexed doc"), Results[0].DocId, Doc.DocId);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

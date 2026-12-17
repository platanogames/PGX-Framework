// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/Package.h"
#include "Framework/Application/SlateApplication.h"
#include "Interfaces/IPluginManager.h"

#include "PGXDocSystem.h"
#include "PGXDocRegistry.h"
#include "PGXDocSearchIndex.h"
#include "PGXDocValidator.h"
#include "PGXDocLinkResolver.h"
#include "PGXDocsConfig.h"
#include "PGXDocTypes.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Render/SDocSlateRenderer.h"
#include "Render/FDocWatcher.h"
#include "Widgets/SDocSearchPanel.h"
#include "Widgets/SDocWindow.h"

namespace PGXDocsStabilizationTestHelpers
{
	struct FScopedTempDir
	{
		FString DirPath;

		explicit FScopedTempDir(const FString& Prefix)
		{
			DirPath = FPaths::Combine(
				FPaths::ProjectSavedDir(),
				TEXT("PGXDocsStabilizationTests"),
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_XmlAndTemplateEscapingTest,
	"PGX.Docs.Stabilization.SlateXmlEscaping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_XmlAndTemplateEscapingTest::RunTest(const FString& /*Parameters*/)
{
	// Markdown parser should preserve C++ generic types and escape raw HTML cleanly
	const FString Markdown = TEXT("Use `TArray<FString>` and std::vector<int> with A & B.\n\n> quoted > nested");
	const TArray<FDocElement> Elements = FDocSystem::ParseMarkdownToTree(Markdown);
	TestTrue(TEXT("Parsed element tree should contain paragraph"), Elements.Num() >= 1);

	const FString RenderedHtml = FDocSystem::RenderMarkdownToHtml(TEXT("Safe <script>alert(1)</script> & TArray<T>"));
	TestFalse(TEXT("Raw <script> tag must be escaped/suppressed in HTML output"),
		RenderedHtml.Contains(TEXT("<script>")));

	// Deeply nested blockquotes must not trigger stack overflow
	FString DeepBlockquote;
	for (int32 i = 0; i < 80; ++i)
	{
		DeepBlockquote.Append(TEXT("> "));
	}
	DeepBlockquote.Append(TEXT("leaf content"));
	const TArray<FDocElement> DeepTree = FDocSystem::ParseMarkdownToTree(DeepBlockquote);
	TestTrue(TEXT("Deep blockquote parse succeeds cleanly with depth cap"), DeepTree.Num() >= 1);

	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("SlateApplication not initialized in headless environment; skipping widget XML test"));
		return true;
	}

	TSharedRef<SDocSlateRenderer> Renderer = SNew(SDocSlateRenderer).Config(nullptr);

	TArray<FDocTextRun> Runs;
	FDocTextRun PlainRun;
	PlainRun.Text = TEXT("TArray<FString> & \"quoted\" 'single'");
	PlainRun.Style = EDocTextStyle::Normal;
	Runs.Add(PlainRun);

	FDocTextRun LinkRun;
	LinkRun.Text = TEXT("Open <Docs> & More");
	LinkRun.LinkUrl = TEXT("https://example.org/docs?a=1&b=\"2\"");
	Runs.Add(LinkRun);

	FDocTextRun UnderlineRun;
	UnderlineRun.Text = TEXT("Underlined <T>");
	UnderlineRun.Style = EDocTextStyle::Underline;
	Runs.Add(UnderlineRun);

	const FString RichXml = Renderer->RunsToRichText(Runs);
	TestFalse(TEXT("Unescaped <FString> XML tag must not exist in RichText"),
		RichXml.Contains(TEXT("<FString>")));
	TestFalse(TEXT("Unescaped <Docs> XML tag must not exist in RichText"),
		RichXml.Contains(TEXT("<Docs>")));
	TestTrue(TEXT("Escaped lt entity expected"), RichXml.Contains(TEXT("&lt;FString&gt;")));
	TestTrue(TEXT("Escaped amp entity expected"), RichXml.Contains(TEXT("&amp;")));
	TestTrue(TEXT("Escaped quot entity expected"), RichXml.Contains(TEXT("&quot;")));
	TestTrue(TEXT("Underline tag uses RichText.Underline"), RichXml.Contains(TEXT("<RichText.Underline>")));
	TestTrue(TEXT("Hyperlink uses href attribute"), RichXml.Contains(TEXT("<a id=\"href\" href=\"")));

	// Verify link click delegation
	FString ClickedUrl;
	Renderer->OnLinkClicked.BindLambda([&ClickedUrl](const FString& Url)
	{
		ClickedUrl = Url;
	});
	Renderer->DispatchHyperlinkClick(TEXT("pgxdoc://sample/getting_started"));
	TestEqual(TEXT("DispatchHyperlinkClick forwards URL to OnLinkClicked"),
		ClickedUrl, TEXT("pgxdoc://sample/getting_started"));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_HyperlinkSanitizationTest,
	"PGX.Docs.Stabilization.HyperlinkSanitization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_HyperlinkSanitizationTest::RunTest(const FString& /*Parameters*/)
{
	TestTrue(TEXT("https URL is allowed"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("https://docs.example.com/guide?v=1")));
	TestTrue(TEXT("http URL is allowed"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("http://example.com/index.html")));

	TestFalse(TEXT("javascript: scheme rejected"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("javascript:alert(1)")));
	TestFalse(TEXT("vbscript: scheme rejected"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("vbscript:msgbox(1)")));
	TestFalse(TEXT("data: scheme rejected"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("data:text/html,hello")));
	TestFalse(TEXT("file: scheme rejected"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("file:/etc/passwd")));
	TestFalse(TEXT("URL containing whitespace/newline rejected"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("https://example.com/\nmalicious")));
	TestFalse(TEXT("Empty URL rejected"),
		FDocLinkResolver::IsSafeExternalUrl(TEXT("")));

	// Cross-reference HTML attribute escaping
	FDocRegistry EmptyRegistry;
	FDocLinkResolver Resolver;
	const FString EscapedCrossRef = Resolver.ProcessCrossRefsInHtml(
		TEXT("[[Doc:guide\" onclick=\"evil()]]"), EmptyRegistry);
	TestFalse(TEXT("Raw unescaped attribute quote must not leak into href"),
		EscapedCrossRef.Contains(TEXT("\" onclick=\"")));
	TestTrue(TEXT("Escaped quote expected in crossref HTML"),
		EscapedCrossRef.Contains(TEXT("&quot;")));

	// Policy enforcement: disabled link categories return false without launching
	FPGXDocsConfigSnapshot Policy;
	Policy.bEnableExternalLinks = false;
	Policy.bEnableDocLinks = false;
	Policy.bEnableClassLinks = false;
	Policy.bEnableBlueprintLinks = false;

	FDocLinkResolver::FResolvedLink ExtLink;
	ExtLink.Type = FDocLinkResolver::ELinkType::External;
	ExtLink.Value = TEXT("https://example.com");
	TestFalse(TEXT("External link blocked when bEnableExternalLinks is false"),
		Resolver.ExecuteLink(ExtLink, &Policy));

	Policy.bEnableExternalLinks = true;
	ExtLink.Value = TEXT("javascript:alert(1)");
	TestFalse(TEXT("Unsafe scheme blocked even when bEnableExternalLinks is true"),
		Resolver.ExecuteLink(ExtLink, &Policy));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_PathTraversalRejectionTest,
	"PGX.Docs.Stabilization.PathTraversalRejection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_PathTraversalRejectionTest::RunTest(const FString& /*Parameters*/)
{
	PGXDocsStabilizationTestHelpers::FScopedTempDir TempRoot(TEXT("PathGuard"));
	const FString DocsRoot = FPaths::Combine(TempRoot.DirPath, TEXT("DocsRoot"));
	IFileManager::Get().MakeDirectory(*DocsRoot, true);

	const FString ValidDoc = FPaths::Combine(DocsRoot, TEXT("guide.md"));
	const FString ValidImg = FPaths::Combine(DocsRoot, TEXT("images/diagram.png"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(ValidImg), true);

	FFileHelper::SaveStringToFile(
		TEXT("# Guide\n\nValid image: ![ok](images/diagram.png)\n\nEscaping image: ![bad](../../outside.png)\n"),
		*ValidDoc,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(TEXT("png"), *ValidImg);

	// Manifest attempts path traversal outside DocsRoot
	const FString ManifestJson = TEXT("{\n"
		"  \"module_id\": \"test_guard\",\n"
		"  \"title\": \"Test Guard\",\n"
		"  \"order\": 1,\n"
		"  \"entries\": [\n"
		"    { \"id\": \"guide\", \"file\": \"guide.md\", \"title\": \"Guide\" },\n"
		"    { \"id\": \"escape\", \"file\": \"../../outside.md\", \"title\": \"Escape\" }\n"
		"  ]\n"
		"}\n");
	FFileHelper::SaveStringToFile(ManifestJson, *FPaths::Combine(DocsRoot, TEXT("module.manifest.json")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	UPGXDocsConfig* Config = NewObject<UPGXDocsConfig>(GetTransientPackage());
	Config->bIncludeProjectDocs = false;
	Config->bIncludePluginDocs = false;
	Config->bSandboxImagePaths = true;

	FDirectoryPath DirPath;
	DirPath.Path = DocsRoot;
	Config->AdditionalDocRoots.Add(DirPath);

	// Attempt relative traversal root that should be rejected
	FDirectoryPath TraversalRoot;
	TraversalRoot.Path = TEXT("../../TraversalAttempt");
	Config->AdditionalDocRoots.Add(TraversalRoot);

	FDocRegistry Registry;
	Registry.Initialize(Config);

	TestTrue(TEXT("Manifest traversal entry must not be registered"),
		Registry.ResolveDocId(TEXT("test_guard/escape")).IsEmpty());
	TestFalse(TEXT("Valid manifest doc should be registered"),
		Registry.ResolveDocId(TEXT("test_guard/guide")).IsEmpty());

	FString NormalizedPath;
	FString GuardError;
	TestFalse(TEXT("IsPathUnderAnyRoot rejects traversal outside doc roots"),
		Registry.IsPathUnderAnyRoot(FPaths::Combine(TempRoot.DirPath, TEXT("outside.png")), NormalizedPath, &GuardError));
	TestTrue(TEXT("IsPathUnderAnyRoot allows file strictly under DocsRoot"),
		Registry.IsPathUnderAnyRoot(ValidImg, NormalizedPath, &GuardError));

	// Validator must report the escaping image while allowing the sandboxed image
	FDocValidator Validator;
	const FDocValidationReport Report = Validator.ValidateAll(Registry, true);
	bool bFoundEscapingImageError = false;
	for (const FDocValidationEntry& Err : Report.Errors)
	{
		if (Err.Type == TEXT("UnsafeImagePath") && Err.Message.Contains(TEXT("outside.png")))
		{
			bFoundEscapingImageError = true;
			break;
		}
	}
	TestTrue(TEXT("Validator detects sandboxed image traversal violation"), bFoundEscapingImageError);

	// Manifest resource limits reject abusive inputs while preserving values at each boundary.
	constexpr int32 MaxManifestBytes = 1024 * 1024;
	constexpr int32 MaxManifestChapters = 1024;
	constexpr int32 MaxChapterIdUtf8Bytes = 1024;
	constexpr int32 MaxChapterIdSegments = 64;

	auto InitializeRegistryForRoot = [](FDocRegistry& Registry, const FString& RootPath)
	{
		FPGXDocsConfigSnapshot Snapshot;
		Snapshot.bIncludeProjectDocs = false;
		Snapshot.bIncludePluginDocs = false;
		Snapshot.AdditionalDocRoots.Add(RootPath);
		Registry.Initialize(Snapshot);
	};

	const FString IdLimitsRoot = FPaths::Combine(TempRoot.DirPath, TEXT("ManifestIdLimits"));
	IFileManager::Get().MakeDirectory(*IdLimitsRoot, true);
	for (const TCHAR* FileName : { TEXT("depth_ok.md"), TEXT("depth_over.md"), TEXT("bytes_ok.md"), TEXT("bytes_over.md") })
	{
		FFileHelper::SaveStringToFile(TEXT("# Limit test\n"), *FPaths::Combine(IdLimitsRoot, FileName),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	TArray<FString> MaxDepthParts;
	TArray<FString> OverDepthParts;
	for (int32 Index = 0; Index < MaxChapterIdSegments; ++Index)
	{
		MaxDepthParts.Add(FString::Printf(TEXT("s%d"), Index));
	}
	OverDepthParts = MaxDepthParts;
	OverDepthParts.Add(TEXT("overflow"));
	const FString MaxDepthId = FString::Join(MaxDepthParts, TEXT("/"));
	const FString OverDepthId = FString::Join(OverDepthParts, TEXT("/"));
	const FString MaxByteId = FString::ChrN(MaxChapterIdUtf8Bytes, TEXT('a'));
	const FString OverByteId = FString::ChrN(MaxChapterIdUtf8Bytes + 1, TEXT('b'));
	const FString IdLimitsManifest = FString::Printf(
		TEXT("{\"module_id\":\"manifest_id_limits\",\"chapters\":[")
		TEXT("{\"id\":\"%s\",\"file\":\"depth_ok.md\"},")
		TEXT("{\"id\":\"%s\",\"file\":\"depth_over.md\"},")
		TEXT("{\"id\":\"%s\",\"file\":\"bytes_ok.md\"},")
		TEXT("{\"id\":\"%s\",\"file\":\"bytes_over.md\"}]}"),
		*MaxDepthId, *OverDepthId, *MaxByteId, *OverByteId);
	FFileHelper::SaveStringToFile(IdLimitsManifest, *FPaths::Combine(IdLimitsRoot, TEXT("module.manifest.json")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	FDocRegistry IdLimitsRegistry;
	InitializeRegistryForRoot(IdLimitsRegistry, IdLimitsRoot);
	TestFalse(TEXT("Chapter ID at 64 segments remains registered"),
		IdLimitsRegistry.ResolveDocId(TEXT("manifest_id_limits/") + MaxDepthId).IsEmpty());
	TestTrue(TEXT("Chapter ID above 64 segments is rejected"),
		IdLimitsRegistry.ResolveDocId(TEXT("manifest_id_limits/") + OverDepthId).IsEmpty());
	TestFalse(TEXT("Chapter ID at 1024 UTF-8 bytes remains registered"),
		IdLimitsRegistry.ResolveDocId(TEXT("manifest_id_limits/") + MaxByteId).IsEmpty());
	TestTrue(TEXT("Chapter ID above 1024 UTF-8 bytes is rejected"),
		IdLimitsRegistry.ResolveDocId(TEXT("manifest_id_limits/") + OverByteId).IsEmpty());

	auto BuildChapterCountManifest = [](const FString& ModuleId, int32 ChapterCount)
	{
		FString Json = FString::Printf(TEXT("{\"module_id\":\"%s\",\"chapters\":["), *ModuleId);
		for (int32 Index = 0; Index < ChapterCount; ++Index)
		{
			if (Index > 0)
			{
				Json.AppendChar(TEXT(','));
			}
			Json += FString::Printf(TEXT("{\"id\":\"chapter_%d\",\"file\":\"shared.md\"}"), Index);
		}
		Json += TEXT("]}");
		return Json;
	};

	const FString ChapterLimitRoot = FPaths::Combine(TempRoot.DirPath, TEXT("ManifestChapterLimit"));
	IFileManager::Get().MakeDirectory(*ChapterLimitRoot, true);
	FFileHelper::SaveStringToFile(TEXT("# Shared\n"), *FPaths::Combine(ChapterLimitRoot, TEXT("shared.md")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(BuildChapterCountManifest(TEXT("manifest_chapters_ok"), MaxManifestChapters),
		*FPaths::Combine(ChapterLimitRoot, TEXT("module.manifest.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FDocRegistry ChapterLimitRegistry;
	InitializeRegistryForRoot(ChapterLimitRegistry, ChapterLimitRoot);
	TestFalse(TEXT("Manifest at 1024 chapters remains registered"),
		ChapterLimitRegistry.ResolveDocId(TEXT("manifest_chapters_ok/chapter_0")).IsEmpty());

	const FString ChapterOverRoot = FPaths::Combine(TempRoot.DirPath, TEXT("ManifestChapterOver"));
	IFileManager::Get().MakeDirectory(*ChapterOverRoot, true);
	FFileHelper::SaveStringToFile(TEXT("# Shared\n"), *FPaths::Combine(ChapterOverRoot, TEXT("shared.md")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(BuildChapterCountManifest(TEXT("manifest_chapters_over"), MaxManifestChapters + 1),
		*FPaths::Combine(ChapterOverRoot, TEXT("module.manifest.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FDocRegistry ChapterOverRegistry;
	InitializeRegistryForRoot(ChapterOverRegistry, ChapterOverRoot);
	TestTrue(TEXT("Manifest above 1024 chapters is rejected before registration"),
		ChapterOverRegistry.ResolveDocId(TEXT("manifest_chapters_over/chapter_0")).IsEmpty());

	auto BuildSizedManifest = [](const FString& ModuleId, int32 TargetBytes)
	{
		FString Json = FString::Printf(
			TEXT("{\"module_id\":\"%s\",\"chapters\":[{\"id\":\"doc\",\"file\":\"doc.md\"}]}"), *ModuleId);
		Json += FString::ChrN(TargetBytes - Json.Len(), TEXT(' '));
		return Json;
	};

	const FString ByteLimitRoot = FPaths::Combine(TempRoot.DirPath, TEXT("ManifestByteLimit"));
	IFileManager::Get().MakeDirectory(*ByteLimitRoot, true);
	FFileHelper::SaveStringToFile(TEXT("# Doc\n"), *FPaths::Combine(ByteLimitRoot, TEXT("doc.md")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(BuildSizedManifest(TEXT("manifest_bytes_ok"), MaxManifestBytes),
		*FPaths::Combine(ByteLimitRoot, TEXT("module.manifest.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FDocRegistry ByteLimitRegistry;
	InitializeRegistryForRoot(ByteLimitRegistry, ByteLimitRoot);
	TestFalse(TEXT("Manifest at one MiB remains registered"),
		ByteLimitRegistry.ResolveDocId(TEXT("manifest_bytes_ok/doc")).IsEmpty());

	const FString ByteOverRoot = FPaths::Combine(TempRoot.DirPath, TEXT("ManifestByteOver"));
	IFileManager::Get().MakeDirectory(*ByteOverRoot, true);
	FFileHelper::SaveStringToFile(TEXT("# Doc\n"), *FPaths::Combine(ByteOverRoot, TEXT("doc.md")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(BuildSizedManifest(TEXT("manifest_bytes_over"), MaxManifestBytes + 1),
		*FPaths::Combine(ByteOverRoot, TEXT("module.manifest.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FDocRegistry ByteOverRegistry;
	InitializeRegistryForRoot(ByteOverRegistry, ByteOverRoot);
	TestTrue(TEXT("Manifest above one MiB is rejected before registration"),
		ByteOverRegistry.ResolveDocId(TEXT("manifest_bytes_over/doc")).IsEmpty());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_Utf8HashDeterminismTest,
	"PGX.Docs.Stabilization.Utf8HashDeterminism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_Utf8HashDeterminismTest::RunTest(const FString& /*Parameters*/)
{
	// Non-ASCII codepoints differing only in high bytes must produce distinct 64-bit UTF-8 hashes
	const FString StrA(TEXT("Resumen de arquitectura: \u03B1\u03B2\u03B3 Caf\u00E9"));
	const FString StrB(TEXT("Resumen de arquitectura: \u03B1\u03B2\u03B4 Caf\u00E9"));

	const uint64 HashA1 = FDocSearchIndex::ComputeHash(StrA);
	const uint64 HashA2 = FDocSearchIndex::ComputeHash(StrA);
	const uint64 HashB = FDocSearchIndex::ComputeHash(StrB);

	TestTrue(TEXT("Hash must be non-zero for non-empty UTF-8 text"), HashA1 != 0);
	TestEqual(TEXT("UTF-8 hash is deterministic"), HashA1, HashA2);
	TestNotEqual(TEXT("Distinct Unicode strings produce distinct UTF-8 hashes"), HashA1, HashB);

	// Identifier underscores and C++ generic brackets must survive StripMarkdown
	const FString Stripped = FDocSearchIndex::StripMarkdown(
		TEXT("Call my_helper_func with `TArray<int32>` and ![alt](img.png) plus [Link](doc.md)."));
	TestTrue(TEXT("Underscores inside snake_case identifiers preserved"),
		Stripped.Contains(TEXT("my_helper_func")));
	TestTrue(TEXT("C++ angle brackets preserved"),
		Stripped.Contains(TEXT("TArray<int32>")));
	TestTrue(TEXT("Markdown link text kept"),
		Stripped.Contains(TEXT("Link")));

	// Headings extraction skips fenced code blocks (#include should not be treated as H1)
	const TArray<FString> Headings = FDocSearchIndex::ExtractHeadings(
		TEXT("# Real Title\n```cpp\n#include \"CoreMinimal.h\"\n# NotAHeading\n```\n## Sub Section\n"));
	TestEqual(TEXT("Only markdown headings outside fenced code are extracted"), Headings.Num(), 2);
	if (Headings.Num() == 2)
	{
		TestEqual(TEXT("First heading text"), Headings[0], TEXT("Real Title"));
		TestEqual(TEXT("Second heading text"), Headings[1], TEXT("Sub Section"));
	}

	// Search handles MaxResults <= 0 and Unicode case-folding length changes safely
	FDocSearchIndex Index;
	FDocDocument UnicodeDoc;
	UnicodeDoc.DocId = TEXT("test/unicode_case");
	UnicodeDoc.ModuleId = TEXT("test");
	UnicodeDoc.Title = TEXT("Stra\u00DFe Guide");
	UnicodeDoc.RawMarkdown = TEXT("Die Gro\u00DFe Stra\u00DFe dokumentiert pgxunicodetoken cleanly.");
	UnicodeDoc.PlainText = UnicodeDoc.RawMarkdown;
	Index.IndexDocument(UnicodeDoc);

	const TArray<FDocSearchResult> ZeroResults = Index.Search(TEXT("pgxunicodetoken"), FDocSearchFilters(), 0);
	TestEqual(TEXT("MaxResults <= 0 returns zero results"), ZeroResults.Num(), 0);

	const TArray<FDocSearchResult> Hits = Index.Search(TEXT("pgxunicodetoken"), FDocSearchFilters());
	TestEqual(TEXT("Search finds document with Unicode characters before match"), Hits.Num(), 1);
	if (Hits.Num() == 1)
	{
		TestTrue(TEXT("Match snippet contains query token"), Hits[0].MatchContext.Contains(TEXT("pgxunicodetoken")));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_ActivePluginDiscoveryTest,
	"PGX.Docs.Stabilization.ActivePluginDiscovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_ActivePluginDiscoveryTest::RunTest(const FString& /*Parameters*/)
{
	UPGXDocsConfig* Config = NewObject<UPGXDocsConfig>(GetTransientPackage());
	Config->bIncludeProjectDocs = false;
	Config->bIncludePluginDocs = true;

	FDocRegistry Registry;
	Registry.Initialize(Config);

	const TSharedPtr<IPlugin> DocsPlugin = IPluginManager::Get().FindPlugin(TEXT("PGXDocs"));
	if (!TestTrue(TEXT("PGXDocs plugin is enabled"), DocsPlugin.IsValid() && DocsPlugin->IsEnabled()))
	{
		return false;
	}
	const FString Welcome = FPaths::Combine(DocsPlugin->GetBaseDir(), TEXT("Docs/Sample/00_Welcome.md"));
	TestFalse(TEXT("The actual PGXDocs welcome chapter is discoverable in the distributed plugin"),
		Registry.GetDocIdForPath(Welcome).IsEmpty());

	// Verify all discovered roots live under enabled plugins only
	const TArray<FString> RootPaths = Registry.GetDocRootPaths();
	TSet<FString> EnabledPluginDirs;
	for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
	{
		if (Plugin->IsEnabled())
		{
			FString NormDir = FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir());
			FPaths::NormalizeDirectoryName(NormDir);
			EnabledPluginDirs.Add(NormDir.ToLower());
		}
	}

	for (const FString& RootPath : RootPaths)
	{
		FString NormRoot = RootPath;
		FPaths::NormalizeDirectoryName(NormRoot);
		const FString LowerRoot = NormRoot.ToLower();

		bool bMatchesEnabledPlugin = false;
		for (const FString& PluginDir : EnabledPluginDirs)
		{
			if (LowerRoot.StartsWith(PluginDir + TEXT("/")))
			{
				bMatchesEnabledPlugin = true;
				break;
			}
		}
		TestTrue(FString::Printf(TEXT("Doc root '%s' belongs strictly to an enabled plugin"), *RootPath),
			bMatchesEnabledPlugin);
	}

	// Verify SearchPanel and SDocWindow search integration when Slate is running
	if (FSlateApplication::IsInitialized())
	{
		FString SelectedFromPanel;
		TSharedRef<SDocSearchPanel> SearchPanel = SNew(SDocSearchPanel)
			.OnResultSelected_Lambda([&SelectedFromPanel](const FString& DocId)
			{
				SelectedFromPanel = DocId;
			});

		FDocSearchResult FakeResult;
		FakeResult.DocId = TEXT("sample/getting_started");
		FakeResult.Title = TEXT("Getting Started");
		FakeResult.Score = 50;
		SearchPanel->SetResults({ FakeResult });
		TestEqual(TEXT("SearchPanel holds populated search result"), SearchPanel->GetResultCount(), 1);
		TestTrue(TEXT("Selecting search result dispatches OnResultSelected"), SearchPanel->SelectResult(0));
		TestEqual(TEXT("SearchPanel dispatched expected DocId"), SelectedFromPanel, FakeResult.DocId);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDocs_WatcherAndCacheLifecycleTest,
	"PGX.Docs.Stabilization.WatcherAndCacheLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXDocs_WatcherAndCacheLifecycleTest::RunTest(const FString& /*Parameters*/)
{
	PGXDocsStabilizationTestHelpers::FScopedTempDir TempRoot(TEXT("WatcherCache"));
	const FString ExistingDir = FPaths::Combine(TempRoot.DirPath, TEXT("ValidDocs"));
	const FString MissingDir = FPaths::Combine(TempRoot.DirPath, TEXT("MissingDocs"));
	IFileManager::Get().MakeDirectory(*ExistingDir, true);

	// 1. FDocWatcher must pair handles strictly with valid watched dirs and stop cleanly
	{
		FDocWatcher Watcher;
		Watcher.Start({ MissingDir, ExistingDir });
		TestTrue(TEXT("Watcher becomes active"), Watcher.IsActive());
		TestEqual(TEXT("Only valid directories register handles (no misaligned arrays)"),
			Watcher.GetWatchedDirectoryCount(), 1);

		TArray<FFileChangeData> Changes;
		Changes.Emplace(ExistingDir / TEXT("guide.md"), FFileChangeData::FCA_Modified);
		Changes.Emplace(ExistingDir / TEXT("module.manifest.json"), FFileChangeData::FCA_Modified);
		Watcher.HandleDirectoryChanged(Changes);

		Watcher.Stop();
		TestFalse(TEXT("Watcher inactive after Stop()"), Watcher.IsActive());
		TestEqual(TEXT("All registered watch handles released on Stop()"),
			Watcher.GetWatchedDirectoryCount(), 0);
	}

	// 2. ParseFrontMatter preserves body horizontal rules '---', populates Full FDocDocument, and RebuildRegistry invalidates cache
	const FString DocFile = FPaths::Combine(ExistingDir, TEXT("frontmatter_hr.md"));
	FFileHelper::SaveStringToFile(
		TEXT("---\ntitle: Front Title\ntags: guide, test\n---\n# Body\n\nAbove rule\n\n---\n\nBelow rule\n"),
		*DocFile,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	UPGXDocsConfig* TempConfig = NewObject<UPGXDocsConfig>(GetTransientPackage());
	TempConfig->bIncludeProjectDocs = false;
	TempConfig->bIncludePluginDocs = false;
	FDirectoryPath ExtraRoot;
	ExtraRoot.Path = ExistingDir;
	TempConfig->AdditionalDocRoots.Add(ExtraRoot);

	FDocSystem& DocSystem = FDocSystem::Get();
	const bool bWasInit = DocSystem.IsInitialized();
	DocSystem.Shutdown();
	DocSystem.Initialize(TempConfig);

	TArray<FString> Ids = DocSystem.GetRegistry().GetAllDocIds();
	TestEqual(TEXT("Custom doc root indexed exactly 1 document"), Ids.Num(), 1);
	if (Ids.Num() == 1)
	{
		const FString DocId = Ids[0];
		TSharedPtr<FDocDocument> FirstLoad = DocSystem.LoadDocument(DocId);
		TestTrue(TEXT("LoadDocument returns valid document"), FirstLoad.IsValid());
		if (FirstLoad.IsValid())
		{
			TestEqual(TEXT("FrontMatter title applied"), FirstLoad->Title, TEXT("Front Title"));
			TestTrue(TEXT("Body horizontal rule text below '---' preserved"),
				FirstLoad->RawMarkdown.Contains(TEXT("Below rule")));
			TestFalse(TEXT("PlainText populated on load"), FirstLoad->PlainText.IsEmpty());
			TestFalse(TEXT("Html populated on load"), FirstLoad->Html.IsEmpty());
			TestTrue(TEXT("ContentHash populated on load"), FirstLoad->ContentHash != 0);
		}

		// Modify file on disk -> RebuildRegistry() must invalidate stale DocumentCache
		FFileHelper::SaveStringToFile(
			TEXT("---\ntitle: Updated Title\n---\n# Body\n\nFreshly reloaded\n"),
			*DocFile,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		DocSystem.RebuildRegistry();

		TSharedPtr<FDocDocument> SecondLoad = DocSystem.LoadDocument(DocId);
		TestTrue(TEXT("Reloaded doc exists"), SecondLoad.IsValid());
		if (SecondLoad.IsValid())
		{
			TestEqual(TEXT("RebuildRegistry invalidated stale DocumentCache"), SecondLoad->Title, TEXT("Updated Title"));
			TestTrue(TEXT("Updated content loaded after RebuildRegistry"),
				SecondLoad->RawMarkdown.Contains(TEXT("Freshly reloaded")));
		}

		// Removing file and notifying OnFilesChanged clears stale entry
		IFileManager::Get().Delete(*DocFile);
		DocSystem.OnFilesChanged({ DocFile });
		TestEqual(TEXT("Deleted document removed after OnFilesChanged"), DocSystem.GetDocCount(), 0);
	}

	DocSystem.Shutdown();
	if (bWasInit)
	{
		DocSystem.Initialize();
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

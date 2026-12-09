// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
//
// EN: [EDITOR] verification tests for PGXScaffold. The automation tests live
//     in this plugin so they can access
//     the plugin's own public API without cross-module private access.
//     Checks: TemplateRegistry has built-in templates + ProjectAnalyzer responds.
// ES: Tests de verificacion [EDITOR] para PGXScaffold, dentro del propio
//     plugin para acceder a su API sin cross-module private access.
//
// UBT and CI are the compile gates for these editor-facing API checks.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Core/PGXProjectAnalyzer.h"
#include "Core/PGXScaffoldTemplateRegistry.h"
#include "Core/PGXScaffoldTypes.h"
#include "Misc/Paths.h"

// [EDITOR] Built-in TemplateRegistry must be populated by StartupModule() without test-time masking.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXScaffold_TemplateRegistryEditorTest,
	"PGX.Scaffold.TemplateRegistry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_TemplateRegistryEditorTest::RunTest(const FString& /*Parameters*/)
{
	const FPGXScaffoldTemplateRegistry& Registry = FPGXScaffoldTemplateRegistry::Get();
	const int32 Count = Registry.GetAllTemplates().Num();
	AddInfo(FString::Printf(TEXT("[EDITOR] Scaffold TemplateRegistry template count = %d"), Count));
	TestTrue(TEXT("[EDITOR] Scaffold TemplateRegistry populated at module startup (>= 4 templates)"), Count >= 4);
	TestNotNull(TEXT("[EDITOR] Built-in game_quickstart template exists"), Registry.FindTemplate(FName("pgx.template.game_quickstart")));
	return Count >= 4;
}

// [EDITOR] ProjectAnalyzer returns populated project metadata and non-relative ContentDir.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXScaffold_ProjectAnalyzerEditorTest,
	"PGX.Scaffold.ProjectAnalyzer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_ProjectAnalyzerEditorTest::RunTest(const FString& /*Parameters*/)
{
	FPGXProjectAnalyzer Analyzer;
	const FPGXScaffoldProjectInfo Info = Analyzer.Analyze();

	TestFalse(TEXT("[EDITOR] ProjectName is populated"), Info.ProjectName.IsEmpty());
	TestFalse(TEXT("[EDITOR] ContentDir is populated"), Info.ContentDir.IsEmpty());
	TestFalse(TEXT("[EDITOR] ContentDir is absolute"), FPaths::IsRelative(Info.ContentDir));
	TestTrue(TEXT("[EDITOR] Enabled plugins discovered"), Info.Plugins.Num() > 0);
	return !Info.ProjectName.IsEmpty() && !Info.ContentDir.IsEmpty();
}

#endif // WITH_DEV_AUTOMATION_TESTS

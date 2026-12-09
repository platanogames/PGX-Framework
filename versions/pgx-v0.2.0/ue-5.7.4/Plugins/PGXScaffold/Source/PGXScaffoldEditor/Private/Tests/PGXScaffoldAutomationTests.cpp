// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Core/PGXBuildPlanGenerator.h"
#include "Core/PGXHierarchyResolver.h"
#include "Core/PGXProjectAnalyzer.h"
#include "Core/PGXScaffoldExecutor.h"
#include "Core/PGXScaffoldLogger.h"
#include "Core/PGXScaffoldTemplateRegistry.h"
#include "Core/PGXScaffoldTypes.h"
#include "Core/PGXScaffoldValidator.h"
#include "Templates/PGXBuiltInTemplates.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

namespace
{
FPGXScaffoldTemplateItem PGXScaffoldMakeItem(
	const FName ItemId,
	const EPGXScaffoldActionType ActionType,
	const FString& RelativePath,
	const FName ParentItemId = NAME_None,
	const int32 ExecutionOrder = 0)
{
	FPGXScaffoldTemplateItem Item;
	Item.ItemId = ItemId;
	Item.DisplayName = FText::FromName(ItemId);
	Item.ActionType = ActionType;
	Item.RelativePath = RelativePath;
	Item.ParentItemId = ParentItemId;
	Item.ExecutionOrder = ExecutionOrder;
	return Item;
}

FPGXScaffoldTemplate PGXScaffoldMakeTemplate(const FName TemplateId, const FName Category)
{
	FPGXScaffoldTemplate Template;
	Template.TemplateId = TemplateId;
	Template.DisplayName = FText::FromName(TemplateId);
	Template.Description = FText::FromString(TEXT("Automation fixture"));
	Template.Category = Category;
	return Template;
}

FPGXScaffoldProjectInfo PGXScaffoldMakeProjectInfo()
{
	FPGXScaffoldProjectInfo Info;
	Info.ProjectType = EPGXProjectType::CppProject;
	Info.ProjectName = TEXT("PGXAutomationProject");
	Info.ContentDir = FPaths::ProjectContentDir();
	Info.Modules.Add(TEXT("PGXAutomationModule"));
	Info.Plugins.Add(TEXT("PGXScaffold"));
	Info.ExistingAssets.Add(TEXT("ExistingAsset"));
	return Info;
}

bool PGXScaffoldHasSeverity(const TArray<FPGXScaffoldValidationResult>& Results, const EPGXScaffoldSeverity Severity)
{
	return Results.ContainsByPredicate([Severity](const FPGXScaffoldValidationResult& Result)
	{
		return Result.Severity == Severity;
	});
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_ProjectAnalyzerSourceTruthAutomationTest,
	"PGX.Scaffold.Behavior.ProjectAnalyzerSourceTruth",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_ProjectAnalyzerSourceTruthAutomationTest::RunTest(const FString& /*Parameters*/)
{
	FPGXProjectAnalyzer Analyzer;
	const FPGXScaffoldProjectInfo First = Analyzer.Analyze();
	const FPGXScaffoldProjectInfo Cached = Analyzer.GetCachedInfo();

	TestFalse(TEXT("Analyzer project name is visible"), First.ProjectName.IsEmpty());
	TestTrue(TEXT("Analyzer content dir is visible"), FPaths::IsRelative(First.ContentDir) == false);
	TestEqual(TEXT("Cached project name matches first analysis"), Cached.ProjectName, First.ProjectName);

	Analyzer.InvalidateCache();
	const FPGXScaffoldProjectInfo Second = Analyzer.Analyze();
	TestEqual(TEXT("Re-analysis keeps project identity stable"), Second.ProjectName, First.ProjectName);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_TemplateRegistryDuplicateAndCategoryAutomationTest,
	"PGX.Scaffold.Behavior.TemplateRegistryDuplicateAndCategory",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_TemplateRegistryDuplicateAndCategoryAutomationTest::RunTest(const FString& /*Parameters*/)
{
	FPGXScaffoldTemplateRegistry Registry;
	FPGXScaffoldTemplate Alpha = PGXScaffoldMakeTemplate(TEXT("pgx.test.alpha"), TEXT("Automation"));
	Alpha.Items.Add(PGXScaffoldMakeItem(TEXT("root"), EPGXScaffoldActionType::CreateFolder, TEXT("Root")));
	FPGXScaffoldTemplate Duplicate = Alpha;
	Duplicate.DisplayName = FText::FromString(TEXT("Duplicate should be ignored"));

	Registry.RegisterTemplate(Alpha);
	Registry.RegisterTemplate(Duplicate);
	Registry.RegisterTemplate(PGXScaffoldMakeTemplate(TEXT("pgx.test.beta"), TEXT("Other")));

	TestEqual(TEXT("Duplicate template id is ignored"), Registry.GetAllTemplates().Num(), 2);
	TestNotNull(TEXT("Registered template can be found"), Registry.FindTemplate(TEXT("pgx.test.alpha")));
	TestNull(TEXT("Unknown template is absent"), Registry.FindTemplate(TEXT("pgx.test.missing")));

	const TArray<FName> Categories = Registry.GetCategories();
	TestTrue(TEXT("Automation category present"), Categories.Contains(TEXT("Automation")));
	TestEqual(TEXT("Automation category has one template"), Registry.GetTemplatesByCategory(TEXT("Automation")).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_HierarchyResolverPropagationAutomationTest,
	"PGX.Scaffold.Behavior.HierarchyResolverPropagation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_HierarchyResolverPropagationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	FPGXScaffoldTemplate Template = PGXScaffoldMakeTemplate(TEXT("pgx.test.hierarchy"), TEXT("Automation"));
	Template.Items.Add(PGXScaffoldMakeItem(TEXT("root"), EPGXScaffoldActionType::CreateFolder, TEXT("Root"), NAME_None, 0));
	Template.Items.Add(PGXScaffoldMakeItem(TEXT("child_b"), EPGXScaffoldActionType::CreateFolder, TEXT("Root/B"), TEXT("root"), 2));
	Template.Items.Add(PGXScaffoldMakeItem(TEXT("child_a"), EPGXScaffoldActionType::CreateFolder, TEXT("Root/A"), TEXT("root"), 1));
	Template.Items.Add(PGXScaffoldMakeItem(TEXT("orphan"), EPGXScaffoldActionType::CreateFolder, TEXT("Orphan"), TEXT("missing_parent"), 3));

	FPGXHierarchyResolver Resolver;
	TArray<TSharedPtr<FPGXScaffoldTreeNode>> Roots = Resolver.BuildTree(Template);
	TestEqual(TEXT("Root plus orphan become top-level nodes"), Roots.Num(), 2);
	TestEqual(TEXT("Primary root first by order"), Roots[0]->Item.ItemId, FName(TEXT("root")));
	TestEqual(TEXT("Children sorted by execution order"), Roots[0]->Children[0]->Item.ItemId, FName(TEXT("child_a")));

	FPGXHierarchyResolver::ToggleNode(Roots[0], false);
	TestFalse(TEXT("Unchecking parent unchecks child A"), Roots[0]->Children[0]->bChecked);
	TestFalse(TEXT("Unchecking parent unchecks child B"), Roots[0]->Children[1]->bChecked);

	FPGXHierarchyResolver::ToggleNode(Roots[0]->Children[0], true);
	TestTrue(TEXT("Checking child re-checks ancestor"), Roots[0]->bChecked);
	TestTrue(TEXT("Checked child is selected"), Roots[0]->Children[0]->bChecked);
	TestFalse(TEXT("Unchecked sibling remains unchecked"), Roots[0]->Children[1]->bChecked);

	const TArray<FPGXScaffoldTemplateItem> Selected = Resolver.GetSelectedItems(Roots);
	TestTrue(TEXT("Selected items include root"), Selected.ContainsByPredicate([](const FPGXScaffoldTemplateItem& Item) { return Item.ItemId == FName(TEXT("root")); }));
	TestTrue(TEXT("Selected items include checked child"), Selected.ContainsByPredicate([](const FPGXScaffoldTemplateItem& Item) { return Item.ItemId == FName(TEXT("child_a")); }));
	TestFalse(TEXT("Selected items exclude unchecked sibling"), Selected.ContainsByPredicate([](const FPGXScaffoldTemplateItem& Item) { return Item.ItemId == FName(TEXT("child_b")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_ValidatorPureRulesAutomationTest,
	"PGX.Scaffold.Behavior.ValidatorPureRules",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_ValidatorPureRulesAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FPGXScaffoldTemplateItem> Items;
	Items.Add(PGXScaffoldMakeItem(TEXT("root"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/Root")));
	Items.Add(PGXScaffoldMakeItem(TEXT("dup_a"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/Duplicate")));
	Items.Add(PGXScaffoldMakeItem(TEXT("dup_b"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/Duplicate")));
	FPGXScaffoldTemplateItem MissingDep = PGXScaffoldMakeItem(TEXT("asset"), EPGXScaffoldActionType::CreateDataAsset, TEXT("{ProjectName}/Data/ExistingAsset"));
	MissingDep.DependsOn.Add(TEXT("missing_dependency"));
	Items.Add(MissingDep);

	TMap<FString, FString> Variables;
	Variables.Add(TEXT("ProjectName"), TEXT(""));

	FPGXScaffoldValidator Validator;
	const TArray<FPGXScaffoldValidationResult> Results = Validator.Validate(Items, Variables, PGXScaffoldMakeProjectInfo());

	TestTrue(TEXT("Validator reports blocking errors"), Validator.HasErrors());
	TestTrue(TEXT("Validator emitted at least one error"), PGXScaffoldHasSeverity(Results, EPGXScaffoldSeverity::Error));
	TestTrue(TEXT("Duplicate path finding present"), Results.ContainsByPredicate([](const FPGXScaffoldValidationResult& Result)
	{
		return Result.Message.ToString().Contains(TEXT("Duplicate path"));
	}));
	TestTrue(TEXT("Missing variable finding present"), Results.ContainsByPredicate([](const FPGXScaffoldValidationResult& Result)
	{
		return Result.Message.ToString().Contains(TEXT("ProjectName"));
	}));
	TestTrue(TEXT("Missing dependency finding present"), Results.ContainsByPredicate([](const FPGXScaffoldValidationResult& Result)
	{
		return Result.Message.ToString().Contains(TEXT("depends on"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_BuildPlanOrderingAutomationTest,
	"PGX.Scaffold.Behavior.BuildPlanOrdering",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_BuildPlanOrderingAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FPGXScaffoldTemplateItem> Items;
	FPGXScaffoldTemplateItem Blueprint = PGXScaffoldMakeItem(TEXT("bp"), EPGXScaffoldActionType::CreateBlueprint, TEXT("{ProjectName}/Blueprints/BP_Test"), NAME_None, 0);
	Blueprint.ParentClassPath = TEXT("/Script/Engine.Actor");
	Items.Add(Blueprint);
	Items.Add(PGXScaffoldMakeItem(TEXT("folder"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/Blueprints"), NAME_None, 10));
	FPGXScaffoldTemplateItem DataAsset = PGXScaffoldMakeItem(TEXT("da"), EPGXScaffoldActionType::CreateDataAsset, TEXT("{ProjectName}/Data/DA_Test"), NAME_None, 5);
	DataAsset.AssetClassName = TEXT("UPrimaryDataAsset");
	Items.Add(DataAsset);

	TMap<FString, FString> Variables;
	Variables.Add(TEXT("ProjectName"), TEXT("ProjectAlpha"));

	FPGXBuildPlanGenerator Generator;
	const FString ContentDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("Content"));
	const FPGXScaffoldBuildPlan Plan = Generator.Generate(Items, Variables, ContentDir, TEXT("pgx.test.plan"));

	TestEqual(TEXT("Plan has three steps"), Plan.Steps.Num(), 3);
	TestEqual(TEXT("Folders are emitted first"), static_cast<int32>(Plan.Steps[0].ActionType), static_cast<int32>(EPGXScaffoldActionType::CreateFolder));
	TestEqual(TEXT("DataAssets are emitted second"), static_cast<int32>(Plan.Steps[1].ActionType), static_cast<int32>(EPGXScaffoldActionType::CreateDataAsset));
	TestEqual(TEXT("Blueprints are emitted third"), static_cast<int32>(Plan.Steps[2].ActionType), static_cast<int32>(EPGXScaffoldActionType::CreateBlueprint));
	TestTrue(TEXT("Variables are substituted in absolute paths"), Plan.Steps[0].AbsolutePath.Contains(TEXT("ProjectAlpha")));
	TestEqual(TEXT("CountByType sees one Blueprint"), Plan.CountByType(EPGXScaffoldActionType::CreateBlueprint), 1);
	TestTrue(TEXT("Plan JSON includes TemplateId"), Plan.ToJsonString().Contains(TEXT("pgx.test.plan")));
	return true;
}

// ============================================================================
// Stabilization Regression Suite
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_Stabilization_ResolveVariablesSinglePassTest,
	"PGX.Scaffold.Stabilization.ResolveVariablesSinglePass",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_Stabilization_ResolveVariablesSinglePassTest::RunTest(const FString& /*Parameters*/)
{
	TMap<FString, FString> Variables;
	Variables.Add(TEXT("A"), TEXT("{B}"));
	Variables.Add(TEXT("B"), TEXT("ExpandedB"));

	const FString Resolved = FPGXBuildPlanGenerator::ResolveVariables(TEXT("Pre_{A}_Mid_{B}_Post"), Variables);
	TestEqual(TEXT("Single-pass substitution never re-expands injected placeholder from A"),
		Resolved, FString(TEXT("Pre_{B}_Mid_ExpandedB_Post")));

	TMap<FString, FString> CaseVars;
	CaseVars.Add(TEXT("ProjectName"), TEXT("AlphaGame"));
	TestEqual(TEXT("Mismatched case token stays literal"),
		FPGXBuildPlanGenerator::ResolveVariables(TEXT("{projectname}/Data/{ProjectName}"), CaseVars),
		FString(TEXT("{projectname}/Data/AlphaGame")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_Stabilization_PathGuardAndTraversalRejectionTest,
	"PGX.Scaffold.Stabilization.PathGuardAndTraversalRejection",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_Stabilization_PathGuardAndTraversalRejectionTest::RunTest(const FString& /*Parameters*/)
{
	const FString ContentDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
	FPGXScaffoldProjectInfo Info = PGXScaffoldMakeProjectInfo();
	Info.ContentDir = ContentDir;

	const FString DriveProbe = FString::Printf(TEXT("%c:%s"), TEXT('Z'), TEXT("/Escape/Target"));

	// Case 1: Traversal ".."
	{
		TArray<FPGXScaffoldTemplateItem> Items;
		Items.Add(PGXScaffoldMakeItem(TEXT("trav"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/../../Escape")));
		TMap<FString, FString> Vars;
		Vars.Add(TEXT("ProjectName"), TEXT("SafeRoot"));

		FPGXScaffoldValidator Validator;
		Validator.Validate(Items, Vars, Info);
		TestTrue(TEXT("Validator rejects parent traversal .."), Validator.HasErrors());

		AddExpectedError(TEXT("Unsafe relative path"), EAutomationExpectedErrorFlags::Contains, 1);
		FPGXBuildPlanGenerator Generator;
		const FPGXScaffoldBuildPlan Plan = Generator.Generate(Items, Vars, ContentDir, TEXT("pgx.test.trav"));
		TestEqual(TEXT("BuildPlanGenerator refuses plan on traversal path"), Plan.Steps.Num(), 0);
	}

	// Case 2: Windows drive probe + space/dot/OS-reserved segments
	{
		const TArray<FString> BadValues = {
			DriveProbe,
			TEXT("Space Folder"),
			TEXT("Dot.Folder"),
			TEXT("CON")
		};

		for (const FString& Bad : BadValues)
		{
			TArray<FPGXScaffoldTemplateItem> Items;
			Items.Add(PGXScaffoldMakeItem(TEXT("bad"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/Sub")));
			TMap<FString, FString> Vars;
			Vars.Add(TEXT("ProjectName"), Bad);

			FPGXScaffoldValidator Validator;
			Validator.Validate(Items, Vars, Info);
			TestTrue(*FString::Printf(TEXT("Validator rejects unsafe token '%s'"), *Bad), Validator.HasErrors());
		}
	}

	// Case 3: Unclosed brace syntax
	{
		TArray<FPGXScaffoldTemplateItem> Items;
		Items.Add(PGXScaffoldMakeItem(TEXT("unclosed"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName/Sub")));
		TMap<FString, FString> Vars;
		Vars.Add(TEXT("ProjectName"), TEXT("Alpha"));

		FPGXScaffoldValidator Validator;
		Validator.Validate(Items, Vars, Info);
		TestTrue(TEXT("Validator rejects unclosed brace placeholder"), Validator.HasErrors());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_Stabilization_CycleDetectionAndTopologicalSortTest,
	"PGX.Scaffold.Stabilization.CycleDetectionAndTopologicalSort",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_Stabilization_CycleDetectionAndTopologicalSortTest::RunTest(const FString& /*Parameters*/)
{
	const FString ContentDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("Content"));
	FPGXScaffoldProjectInfo Info = PGXScaffoldMakeProjectInfo();
	Info.ContentDir = ContentDir;

	// Case 1: Inverted ExecutionOrder + cross-type dependency (DataAsset depends on Blueprint)
	{
		TArray<FPGXScaffoldTemplateItem> Items;
		Items.Add(PGXScaffoldMakeItem(TEXT("child_dir"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/Root/Child"), TEXT("parent_dir"), 0));
		Items.Add(PGXScaffoldMakeItem(TEXT("parent_dir"), EPGXScaffoldActionType::CreateFolder, TEXT("{ProjectName}/Root"), NAME_None, 99));

		FPGXScaffoldTemplateItem BP = PGXScaffoldMakeItem(TEXT("bp"), EPGXScaffoldActionType::CreateBlueprint, TEXT("{ProjectName}/Root/Child/BP_Item"), TEXT("child_dir"), 50);
		BP.ParentClassPath = TEXT("/Script/Engine.Actor");
		Items.Add(BP);

		FPGXScaffoldTemplateItem DA = PGXScaffoldMakeItem(TEXT("da"), EPGXScaffoldActionType::CreateDataAsset, TEXT("{ProjectName}/Root/Child/DA_AfterBP"), TEXT("child_dir"), 1);
		DA.AssetClassName = TEXT("/Script/PGXGameFlowRuntime.PGXGameFlowConfig");
		DA.DependsOn.Add(TEXT("bp"));
		Items.Add(DA);

		TMap<FString, FString> Vars;
		Vars.Add(TEXT("ProjectName"), TEXT("TopoGame"));

		FPGXScaffoldValidator Validator;
		Validator.Validate(Items, Vars, Info);
		TestFalse(TEXT("Valid DAG passes validation"), Validator.HasErrors());

		FPGXBuildPlanGenerator Generator;
		const FPGXScaffoldBuildPlan Plan = Generator.Generate(Items, Vars, ContentDir, TEXT("pgx.test.topo"));
		TestEqual(TEXT("Plan has all 4 steps"), Plan.Steps.Num(), 4);
		if (Plan.Steps.Num() == 4)
		{
			TestEqual(TEXT("Step 0 is parent_dir despite higher ExecutionOrder"), Plan.Steps[0].ItemId, FName(TEXT("parent_dir")));
			TestEqual(TEXT("Step 1 is child_dir"), Plan.Steps[1].ItemId, FName(TEXT("child_dir")));
			TestEqual(TEXT("Step 2 is bp before dependent da"), Plan.Steps[2].ItemId, FName(TEXT("bp")));
			TestEqual(TEXT("Step 3 is da after bp"), Plan.Steps[3].ItemId, FName(TEXT("da")));
		}
	}

	// Case 2: Dependency cycle (A <-> B)
	{
		TArray<FPGXScaffoldTemplateItem> CyclicItems;
		FPGXScaffoldTemplateItem NodeA = PGXScaffoldMakeItem(TEXT("node_a"), EPGXScaffoldActionType::CreateFolder, TEXT("CycleRoot/A"));
		NodeA.DependsOn.Add(TEXT("node_b"));
		FPGXScaffoldTemplateItem NodeB = PGXScaffoldMakeItem(TEXT("node_b"), EPGXScaffoldActionType::CreateFolder, TEXT("CycleRoot/B"));
		NodeB.DependsOn.Add(TEXT("node_a"));
		CyclicItems.Add(NodeA);
		CyclicItems.Add(NodeB);

		TMap<FString, FString> Vars;
		FPGXScaffoldValidator Validator;
		const TArray<FPGXScaffoldValidationResult> Results = Validator.Validate(CyclicItems, Vars, Info);
		TestTrue(TEXT("Validator catches circular dependency"), Validator.HasErrors());
		TestTrue(TEXT("Cycle diagnostic emitted"), Results.ContainsByPredicate([](const FPGXScaffoldValidationResult& R)
		{
			return R.Message.ToString().Contains(TEXT("cycle"));
		}));

		AddExpectedError(TEXT("Dependency cycle detected"), EAutomationExpectedErrorFlags::Contains, 1);
		FPGXBuildPlanGenerator Generator;
		const FPGXScaffoldBuildPlan Plan = Generator.Generate(CyclicItems, Vars, ContentDir, TEXT("pgx.test.cycle"));
		TestEqual(TEXT("BuildPlanGenerator aborts cyclic graph"), Plan.Steps.Num(), 0);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_Stabilization_BuiltInTemplatesAndSystemClassMapTest,
	"PGX.Scaffold.Stabilization.BuiltInTemplatesAndSystemClassMap",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_Stabilization_BuiltInTemplatesAndSystemClassMapTest::RunTest(const FString& /*Parameters*/)
{
	FPGXScaffoldTemplateRegistry Registry;
	FPGXBuiltInTemplates::RegisterAll(Registry);

	const FPGXScaffoldTemplate* T1 = Registry.FindTemplate(TEXT("pgx.template.game_quickstart"));
	const FPGXScaffoldTemplate* T2 = Registry.FindTemplate(TEXT("pgx.template.system_data"));
	const FPGXScaffoldTemplate* T3 = Registry.FindTemplate(TEXT("pgx.template.bp_architecture"));
	TestNotNull(TEXT("T1 registered"), T1);
	TestNotNull(TEXT("T2 registered"), T2);
	TestNotNull(TEXT("T3 registered"), T3);

	if (T1)
	{
		const FPGXScaffoldTemplateItem* GFItem = T1->Items.FindByPredicate([](const FPGXScaffoldTemplateItem& Item)
		{
			return Item.ItemId == FName(TEXT("da_gf"));
		});
		TestNotNull(TEXT("T1 contains da_gf"), GFItem);
		if (GFItem)
		{
			TestEqual(TEXT("T1 da_gf uses real PGXGameFlowConfig"), GFItem->AssetClassName, FName(TEXT("/Script/PGXGameFlowRuntime.PGXGameFlowConfig")));
		}
	}

	if (T3)
	{
		for (const FPGXScaffoldTemplateItem& Item : T3->Items)
		{
			if (Item.ActionType == EPGXScaffoldActionType::CreateBlueprint)
			{
				TestTrue(TEXT("T3 Blueprint uses PGXCoreRuntime parent class"),
					Item.ParentClassPath.StartsWith(TEXT("/Script/PGXCoreRuntime.PGX")));
			}
		}
	}

	TestEqual(TEXT("Save maps to PGXSaveConfig"),
		FPGXBuiltInTemplates::ResolveSystemConfigClass(TEXT("Save")),
		FName(TEXT("/Script/PGXSaveRuntime.PGXSaveConfig")));
	TestEqual(TEXT("Audio maps to PGXAudioConfig"),
		FPGXBuiltInTemplates::ResolveSystemConfigClass(TEXT("Audio")),
		FName(TEXT("/Script/PGXAudioRuntime.PGXAudioConfig")));
	TestEqual(TEXT("Unknown custom system maps to PGXConfigDataAsset"),
		FPGXBuiltInTemplates::ResolveSystemConfigClass(TEXT("Combat")),
		FName(TEXT("/Script/PGXCoreRuntime.PGXConfigDataAsset")));

	if (T2)
	{
		TMap<FString, FString> Vars;
		Vars.Add(TEXT("ProjectName"), TEXT("TestProj"));
		Vars.Add(TEXT("SystemName"), TEXT("Audio"));
		FPGXBuildPlanGenerator Generator;
		const FPGXScaffoldBuildPlan Plan = Generator.Generate(
			T2->Items, Vars, FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()), T2->TemplateId);
		TestEqual(TEXT("T2 builds 2 steps"), Plan.Steps.Num(), 2);
		if (Plan.Steps.Num() == 2)
		{
			TestEqual(TEXT("T2 step resolves dynamic Audio config class"),
				Plan.Steps[1].AssetClassName, FName(TEXT("/Script/PGXAudioRuntime.PGXAudioConfig")));
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_Stabilization_TemplateRegistryPointerStabilityTest,
	"PGX.Scaffold.Stabilization.TemplateRegistryPointerStability",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_Stabilization_TemplateRegistryPointerStabilityTest::RunTest(const FString& /*Parameters*/)
{
	FPGXScaffoldTemplateRegistry Registry;
	Registry.RegisterTemplate(PGXScaffoldMakeTemplate(TEXT("pgx.stab.first"), TEXT("Stability")));
	const FPGXScaffoldTemplate* FirstPtr = Registry.FindTemplate(TEXT("pgx.stab.first"));
	TSharedPtr<const FPGXScaffoldTemplate> SharedPtr = Registry.FindTemplateShared(TEXT("pgx.stab.first"));
	TestNotNull(TEXT("First template pointer valid"), FirstPtr);
	TestTrue(TEXT("Shared template handle valid"), SharedPtr.IsValid());

	for (int32 i = 0; i < 32; ++i)
	{
		Registry.RegisterTemplate(PGXScaffoldMakeTemplate(FName(*FString::Printf(TEXT("pgx.stab.extra_%d"), i)), TEXT("Stability")));
	}

	TestEqual(TEXT("Template pointer remains address-stable across reallocations"),
		Registry.FindTemplate(TEXT("pgx.stab.first")), FirstPtr);
	TestEqual(TEXT("Shared template handle resolves same address"), SharedPtr.Get(), FirstPtr);

	Registry.Reset();
	TestEqual(TEXT("Reset clears all registered templates"), Registry.GetAllTemplates().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_Stabilization_ExecutorFolderRollbackTest,
	"PGX.Scaffold.Stabilization.ExecutorFolderIdempotencyAndRollback",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_Stabilization_ExecutorFolderRollbackTest::RunTest(const FString& /*Parameters*/)
{
	const FString SandboxRoot = FPaths::ConvertRelativePathToFull(
		FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PGXScaffoldTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)));

	IFileManager& FM = IFileManager::Get();
	const FString PreExistingDir = FPaths::Combine(SandboxRoot, TEXT("ExistingDir"));
	const FString PreExistingMarker = FPaths::Combine(PreExistingDir, TEXT("PreserveMe.txt"));
	FM.MakeDirectory(*PreExistingDir, true);
	FFileHelper::SaveStringToFile(TEXT("keep"), *PreExistingMarker);

	FPGXBuildPlanGenerator Generator;
	FPGXScaffoldExecutor Executor;

	// Execution 1: Mixed skip (ExistingDir) + new nested folder
	{
		TArray<FPGXScaffoldTemplateItem> Items;
		Items.Add(PGXScaffoldMakeItem(TEXT("existing"), EPGXScaffoldActionType::CreateFolder, TEXT("ExistingDir")));
		Items.Add(PGXScaffoldMakeItem(TEXT("nested"), EPGXScaffoldActionType::CreateFolder, TEXT("CreatedTree/SubA/SubB")));

		TMap<FString, FString> Vars;
		FPGXScaffoldBuildPlan Plan = Generator.Generate(Items, Vars, SandboxRoot, TEXT("pgx.test.exec_ok"));
		const FPGXScaffoldExecutionResult Result = Executor.Execute(Plan, FPGXScaffoldProgressDelegate(), SandboxRoot);

		TestEqual(TEXT("Mixed execution completes"), static_cast<int32>(Result.Status), static_cast<int32>(EPGXScaffoldOperationStatus::Completed));
		TestEqual(TEXT("1 completed step"), Result.CompletedSteps, 1);
		TestEqual(TEXT("1 skipped step"), Result.SkippedSteps, 1);
		TestEqual(TEXT("0 failed steps"), Result.FailedSteps, 0);
		TestEqual(TEXT("Result.Plan reflects Skipped status on step 0"), static_cast<int32>(Result.Plan.Steps[0].Status), static_cast<int32>(EPGXScaffoldStepStatus::Skipped));
		TestEqual(TEXT("Result.Plan reflects Completed status on step 1"), static_cast<int32>(Result.Plan.Steps[1].Status), static_cast<int32>(EPGXScaffoldStepStatus::Completed));
		TestTrue(TEXT("Nested leaf folder exists"), FM.DirectoryExists(*FPaths::Combine(SandboxRoot, TEXT("CreatedTree/SubA/SubB"))));
		TestTrue(TEXT("Log entry uses SKIP label"), Result.LogEntries.Num() == 2 && Result.LogEntries[0].Message.Contains(TEXT("SKIP")));
	}

	// Execution 2: New intermediate folders + non-DataAsset UObject class failure triggers full folder rollback
	{
		TArray<FPGXScaffoldTemplateItem> Items;
		Items.Add(PGXScaffoldMakeItem(TEXT("existing"), EPGXScaffoldActionType::CreateFolder, TEXT("ExistingDir")));
		Items.Add(PGXScaffoldMakeItem(TEXT("rb_tree"), EPGXScaffoldActionType::CreateFolder, TEXT("RollbackTree/Level1/Level2")));
		FPGXScaffoldTemplateItem BadDA = PGXScaffoldMakeItem(TEXT("bad_da"), EPGXScaffoldActionType::CreateDataAsset, TEXT("RollbackTree/Level1/BadAsset"), TEXT("rb_tree"), 10);
		BadDA.AssetClassName = TEXT("/Script/CoreUObject.Object");
		Items.Add(BadDA);

		TMap<FString, FString> Vars;
		FPGXScaffoldBuildPlan Plan = Generator.Generate(Items, Vars, SandboxRoot, TEXT("pgx.test.exec_rb"));

		AddExpectedError(TEXT("Cannot resolve concrete UDataAsset subclass"), EAutomationExpectedErrorFlags::Contains, 1);
		AddExpectedError(TEXT("aborting and rolling back"), EAutomationExpectedErrorFlags::Contains, 1);

		const FPGXScaffoldExecutionResult Result = Executor.Execute(Plan, FPGXScaffoldProgressDelegate(), SandboxRoot);
		TestEqual(TEXT("Execution fails cleanly"), static_cast<int32>(Result.Status), static_cast<int32>(EPGXScaffoldOperationStatus::Failed));
		TestEqual(TEXT("1 failed step"), Result.FailedSteps, 1);
		TestFalse(TEXT("Rollback removed intermediate folder RollbackTree"), FM.DirectoryExists(*FPaths::Combine(SandboxRoot, TEXT("RollbackTree"))));
		TestTrue(TEXT("Rollback preserved pre-existing user file"), FM.FileExists(*PreExistingMarker));
	}

	FM.DeleteDirectory(*SandboxRoot, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXScaffold_Stabilization_LoggerSanitizationAndUniqueFilesTest,
	"PGX.Scaffold.Stabilization.LoggerSanitizationAndUniqueFiles",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXScaffold_Stabilization_LoggerSanitizationAndUniqueFilesTest::RunTest(const FString& /*Parameters*/)
{
	FPGXScaffoldBuildPlan Plan1;
	Plan1.TemplateId = FName(TEXT("../escape:bad"));
	FPGXScaffoldBuildPlan Plan2;
	Plan2.TemplateId = FName(TEXT("../escape:bad"));

	FPGXScaffoldExecutionResult Result1;
	Result1.Plan = Plan1;
	Result1.Status = EPGXScaffoldOperationStatus::Completed;
	Result1.CompletedSteps = 1;

	FPGXScaffoldExecutionResult Result2 = Result1;
	Result2.Plan = Plan2;

	FPGXScaffoldLogEntry Entry;
	Entry.Timestamp = FDateTime::Now();
	Entry.StepIndex = 0;
	Entry.Status = EPGXScaffoldStepStatus::Completed;
	Entry.Message = TEXT("[0] OK: Sample");

	FPGXScaffoldLogger Logger;
	Logger.BeginSession(Plan1);
	Logger.LogStep(Entry);
	const FString Path1 = Logger.EndSession(Result1);

	Logger.BeginSession(Plan2);
	Logger.LogStep(Entry);
	const FString Path2 = Logger.EndSession(Result2);

	const FString LogDir = FPaths::ConvertRelativePathToFull(FPGXScaffoldLogger::GetLogDirectory());
	FString NormDir = LogDir;
	FPaths::NormalizeDirectoryName(NormDir);

	TestFalse(TEXT("First audit log saved"), Path1.IsEmpty());
	TestFalse(TEXT("Second audit log saved"), Path2.IsEmpty());
	TestNotEqual(TEXT("Same-second sessions create distinct files via PlanId suffix"), Path1, Path2);
	TestTrue(TEXT("Log 1 stays strictly inside LogDirectory"), Path1.StartsWith(NormDir + TEXT("/")));
	TestTrue(TEXT("Log 2 stays strictly inside LogDirectory"), Path2.StartsWith(NormDir + TEXT("/")));

	FString JsonContent;
	if (!Path1.IsEmpty() && FFileHelper::LoadFileToString(JsonContent, *Path1))
	{
		TestTrue(TEXT("Audit log uses symbolic step status string"), JsonContent.Contains(TEXT("\"Completed\"")));
	}

	IFileManager::Get().Delete(*Path1, false, true);
	IFileManager::Get().Delete(*Path2, false, true);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

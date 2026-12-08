// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/DataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "GameplayTagContainer.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

#include "Commandlet/PGXDemoAssetGeneratorCommandlet.h"
#include "FPGXHarnessCoverage.h"
#include "FPGXHarnessReport.h"
#include "FPGXHarnessSimulation.h"
#include "FPGXScenarioFixtures.h"
#include "FPGXVisualHarness.h"
#include "PGXAIConfig.h"
#include "PGXAbilityComponent.h"
#include "PGXDemoPopulator.h"
#include "PGXDemoRegistry.h"
#include "PGXHarnessPanelList.h"
#include "PGXHarnessSaveableStub.h"
#include "PGXInputConfig.h"
#include "PGXInputSubsystem.h"
#include "Profile/PGXProjectProfileConfig.h"
#include "Data/PGXObjectDataAsset.h"
#include "PGXSaveConfig.h"
#include "PGXSimHarnessEditorModule.h"
#include "Utils/FPGXComponentLifecycleHarness.h"
#include "Utils/FPGXOwnedResourceTracker.h"
#include "Utils/FPGXPluginDescriptorDependencyValidator.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace PGXSimHarnessStabilization
{
	struct FScopedStandaloneWorld
	{
		explicit FScopedStandaloneWorld(const TCHAR* WorldName)
		{
			if (!GEngine)
			{
				return;
			}
			GI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (IsValid(GI))
			{
				GI->AddToRoot();
				GI->InitializeStandalone(WorldName);
				World = GI->GetWorld();
			}
		}

		~FScopedStandaloneWorld()
		{
			if (IsValid(GI))
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GI);
				GI->Shutdown();
				if (GI->IsRooted())
				{
					GI->RemoveFromRoot();
				}
				GI = nullptr;
			}
			World = nullptr;
		}

		UGameInstance* GetGameInstance() const { return GI; }
		UWorld* GetWorld() const { return World; }

	private:
		UGameInstance* GI = nullptr;
		UWorld* World = nullptr;
	};

	struct FScopedTempDir
	{
		FString DirPath;

		explicit FScopedTempDir(const FString& Prefix)
		{
			DirPath = FPaths::Combine(
				FPaths::ProjectSavedDir(),
				TEXT("PGXSimHarnessStabTests"),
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_DescriptorAndModularityTest,
	"PGX.SimHarness.Stabilization.DescriptorAndModularity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_DescriptorAndModularityTest::RunTest(const FString& /*Parameters*/)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PGXSimHarness"));
	if (!TestTrue(TEXT("PGXSimHarness plugin found"), Plugin.IsValid()))
	{
		return false;
	}

	const FString UPluginPath = FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir()) / TEXT("PGXSimHarness.uplugin");
	FString RawJson;
	if (!TestTrue(TEXT(".uplugin file readable"), FFileHelper::LoadFileToString(RawJson, *UPluginPath)))
	{
		return false;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(RawJson);
	if (!TestTrue(TEXT(".uplugin parses cleanly as JSON"), FJsonSerializer::Deserialize(Reader, RootObj) && RootObj.IsValid()))
	{
		return false;
	}

	bool bEnabledByDefault = true;
	TestTrue(TEXT("EnabledByDefault field exists"), RootObj->TryGetBoolField(TEXT("EnabledByDefault"), bEnabledByDefault));
	TestFalse(TEXT("PGXSimHarness must have EnabledByDefault == false"), bEnabledByDefault);

	const TArray<TSharedPtr<FJsonValue>>* PluginsArr = nullptr;
	if (TestTrue(TEXT("Plugins array exists"), RootObj->TryGetArrayField(TEXT("Plugins"), PluginsArr) && PluginsArr != nullptr))
	{
		for (const TSharedPtr<FJsonValue>& Entry : *PluginsArr)
		{
			const TSharedPtr<FJsonObject> EntryObj = Entry.IsValid() ? Entry->AsObject() : nullptr;
			FString DepName;
			if (EntryObj.IsValid() && EntryObj->TryGetStringField(TEXT("Name"), DepName))
			{
				TestFalse(TEXT("PGXEditorTools dead dependency must not appear in PGXSimHarness.uplugin"),
					DepName == TEXT("PGXEditorTools"));
			}
		}
	}

	// Verify stub class metadata
	TestTrue(TEXT("UPGXHarnessSaveableStub must be marked Hidden"),
		UPGXHarnessSaveableStub::StaticClass()->HasAnyClassFlags(CLASS_Hidden));
	TestFalse(TEXT("UPGXHarnessSaveableStub must not be Blueprintable"),
		UPGXHarnessSaveableStub::StaticClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint));

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_CoverageHonestyTest,
	"PGX.SimHarness.Stabilization.CoverageHonesty",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_CoverageHonestyTest::RunTest(const FString& /*Parameters*/)
{
	TestEqual(TEXT("Canonical plugin count must equal 32"), FPGXHarnessCoverage::GetCanonicalPluginCount(), 32);

	// 1. Null world must yield Skipped (not Pass) for runtime plugins
	const FPGXPluginCoverageEntry SaveNullWorld = FPGXHarnessCoverage::VerifyPluginPresence(FName(TEXT("PGXSave")), nullptr);
	TestEqual(TEXT("PGXSave with null World reports Skipped"), SaveNullWorld.Result, EPGXVerificationResult::Skipped);
	TestEqual(TEXT("PGXSave with null World stops at SubsystemExists"), SaveNullWorld.Depth, EPGXVerificationDepth::SubsystemExists);

	// 2. Unknown plugin must report NotApplicable/NotPresent
	const FPGXPluginCoverageEntry UnknownEntry = FPGXHarnessCoverage::VerifyPluginPresence(FName(TEXT("PGXNonExistentPlugin")), nullptr);
	TestEqual(TEXT("Unknown plugin reports NotApplicable"), UnknownEntry.Result, EPGXVerificationResult::NotApplicable);
	TestEqual(TEXT("Unknown plugin reports NotPresent"), UnknownEntry.Depth, EPGXVerificationDepth::NotPresent);

	// 3. Real world checks PGXCore (6), PGXMGOS (Engine container), PGXGameFlow (no abstract shell)
	PGXSimHarnessStabilization::FScopedStandaloneWorld ScopedWorld(TEXT("PGXSimHarness_CoverageWorld"));
	UWorld* World = ScopedWorld.GetWorld();
	if (!TestNotNull(TEXT("Standalone world initialized"), World))
	{
		return false;
	}

	const FPGXPluginCoverageEntry CoreEntry = FPGXHarnessCoverage::VerifyPluginPresence(FName(TEXT("PGXCore")), World);
	TestEqual(TEXT("PGXCore passes with live world"), CoreEntry.Result, EPGXVerificationResult::Pass);
	TestTrue(TEXT("PGXCore exercises multiple subsystems (>= 5)"), CoreEntry.SubsystemClassNames.Num() >= 5);

	const FPGXPluginCoverageEntry MGOSEntry = FPGXHarnessCoverage::VerifyPluginPresence(FName(TEXT("PGXMGOS")), World);
	TestEqual(TEXT("PGXMGOS resolves via Engine container and passes"), MGOSEntry.Result, EPGXVerificationResult::Pass);

	const FPGXPluginCoverageEntry GameFlowEntry = FPGXHarnessCoverage::VerifyPluginPresence(FName(TEXT("PGXGameFlow")), World);
	TestEqual(TEXT("PGXGameFlow passes"), GameFlowEntry.Result, EPGXVerificationResult::Pass);
	TestFalse(TEXT("Abstract PGXLevelTransitionSubsystem must be excluded from PGXGameFlow refs"),
		GameFlowEntry.SubsystemClassNames.Contains(FName(TEXT("PGXLevelTransitionSubsystem"))));

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_SimulationFixturesAndReportTest,
	"PGX.SimHarness.Stabilization.SimulationFixturesAndReport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_SimulationFixturesAndReportTest::RunTest(const FString& /*Parameters*/)
{
	PGXSimHarnessStabilization::FScopedStandaloneWorld ScopedWorld(TEXT("PGXSimHarness_SimAndFixtures"));
	UWorld* World = ScopedWorld.GetWorld();
	if (!TestNotNull(TEXT("Standalone world initialized"), World))
	{
		return false;
	}

	// 1. Standalone ScenarioFixtures lifecycle
	FPGXScenarioFixtures Fixtures;
	const int32 LevelACount = Fixtures.SpawnLevelA(World, 4, 2);
	TestEqual(TEXT("SpawnLevelA(4,2) spawns 1 + 2 + 4 + 4 = 11 actors"), LevelACount, 11);
	TestEqual(TEXT("GetLevelAActorCount matches spawned actors"), Fixtures.GetLevelAActorCount(), 11);

	const int32 LevelBCount = Fixtures.SpawnLevelB(World, 6, 3);
	TestEqual(TEXT("SpawnLevelB tears down Level A"), Fixtures.GetLevelAActorCount(), 0);
	TestEqual(TEXT("SpawnLevelB(6,3) spawns 6 + 3 = 9 actors"), LevelBCount, 9);
	TestTrue(TEXT("LevelFlow smoke check responded with valid GI"), Fixtures.DidLevelFlowRespond());

	Fixtures.TeardownAll();
	TestEqual(TEXT("TeardownAll destroys Level A and B actors"), Fixtures.GetLevelAActorCount() + Fixtures.GetLevelBActorCount(), 0);

	// 2. HarnessReport escaping and directory error handling
	FPGXHarnessReport Report;
	Report.Reset(TEXT("TestSim_01"));
	Report.AddPhaseEvent(1.5, TEXT("Warmup"), TEXT("Verify|Event"), true, TEXT("path1 | path2\nline2"));
	AddExpectedError(TEXT("HarnessReport::ExportJson"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedError(TEXT("HarnessReport::ExportMarkdown"), EAutomationExpectedErrorFlags::Contains, 1);
	TestTrue(TEXT("Empty directory ExportJson must return empty path"), Report.ExportJson(TEXT("")).IsEmpty());
	TestTrue(TEXT("Empty directory ExportMarkdown must return empty path"), Report.ExportMarkdown(TEXT("")).IsEmpty());

	const FString EscapedMd = FPGXHarnessReport::EscapeMarkdownCell(TEXT("A | B\r\nC"));
	TestFalse(TEXT("Escaped Markdown cell must strip newlines"), EscapedMd.Contains(TEXT("\n")) || EscapedMd.Contains(TEXT("\r")));
	TestTrue(TEXT("Escaped Markdown cell must escape pipes"), EscapedMd.Contains(TEXT("\\|")));

	PGXSimHarnessStabilization::FScopedTempDir TempDir(TEXT("SimReport"));
	const FString MdPath = Report.ExportMarkdown(TempDir.DirPath);
	FString MdContent;
	if (TestFalse(TEXT("ExportMarkdown produces file path"), MdPath.IsEmpty())
		&& TestTrue(TEXT("Markdown readable"), FFileHelper::LoadFileToString(MdContent, *MdPath)))
	{
		TestTrue(TEXT("Markdown preserves escaped pipe safely"), MdContent.Contains(TEXT("\\|")));
	}

	// 3. FPGXHarnessSimulation sequential phase progression & export flags
	FPGXSimulationConfig SimCfg;
	SimCfg.WarmupDuration = 1.0f;
	SimCfg.LevelASteadyDuration = 1.0f;
	SimCfg.LevelTransitionDuration = 1.0f;
	SimCfg.LevelBStressDuration = 1.0f;
	SimCfg.CooldownDuration = 1.0f;
	SimCfg.TeardownDuration = 1.0f;
	SimCfg.MaxSpawnedNPCs = 2;
	SimCfg.MaxSpawnedItems = 2;
	SimCfg.bExportJSON = true;
	SimCfg.bExportMD = false;

	FPGXHarnessSimulation Sim;
	if (!TestTrue(TEXT("HarnessSimulation Start succeeds"), Sim.Start(World, SimCfg)))
	{
		return false;
	}

	// Single jump past total duration must traverse ALL phases sequentially without skipping intermediate EnterPhase events
	Sim.StepForTesting(SimCfg.GetTotalDuration() + 0.5);
	const FPGXHarnessSimulationStatus DoneStatus = Sim.GetStatus();
	ON_SCOPE_EXIT
	{
		if (!DoneStatus.LastReportJson.IsEmpty())
		{
			IFileManager::Get().Delete(*DoneStatus.LastReportJson, false, true);
		}
		if (!DoneStatus.LastReportMarkdown.IsEmpty())
		{
			IFileManager::Get().Delete(*DoneStatus.LastReportMarkdown, false, true);
		}
	};

	TestFalse(TEXT("Simulation finished running"), DoneStatus.bRunning);
	TestEqual(TEXT("Final phase is Complete"), DoneStatus.Phase, EPGXHarnessSimulationPhase::Complete);
	TestTrue(TEXT("PhaseElapsedSeconds must never be negative in Complete"), DoneStatus.PhaseElapsedSeconds >= 0.0f);
	TestFalse(TEXT("bExportJSON=true produced non-empty LastReportJson"), DoneStatus.LastReportJson.IsEmpty());
	TestTrue(TEXT("bExportMD=false left LastReportMarkdown empty"), DoneStatus.LastReportMarkdown.IsEmpty());
	TestEqual(TEXT("Scenario fixtures cleaned up on simulation finish"),
		Sim.GetScenarioFixtures().GetLevelAActorCount() + Sim.GetScenarioFixtures().GetLevelBActorCount(), 0);

	TSet<FString> EnteredPhases;
	for (const FPGXHarnessPhaseEvent& Ev : Sim.GetReport().GetPhaseEvents())
	{
		if (Ev.Event == TEXT("EnterPhase"))
		{
			EnteredPhases.Add(Ev.Phase);
		}
	}
	TestEqual(TEXT("All 8 phases (Setup..Complete) entered sequentially"), EnteredPhases.Num(), 8);

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_DemoCommandletAndPopulatorTest,
	"PGX.SimHarness.Stabilization.DemoCommandletAndPopulator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_DemoCommandletAndPopulatorTest::RunTest(const FString& /*Parameters*/)
{
	// 1. Commandlet path/argument/dryrun validation
	UPGXDemoAssetGeneratorCommandlet* Cmd = NewObject<UPGXDemoAssetGeneratorCommandlet>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("UPGXDemoAssetGeneratorCommandlet instantiates cleanly"), Cmd))
	{
		return false;
	}

	AddExpectedError(TEXT("invalid or unmounted -savedir"), EAutomationExpectedErrorFlags::Contains, 2);
	AddExpectedError(TEXT("matched 0 entries in FPGXDemoRegistry"), EAutomationExpectedErrorFlags::Contains, 1);
	TestEqual(TEXT("Commandlet rejects non-/Game savedir"),
		Cmd->Main(TEXT("-savedir=/Engine/Forbidden -dryrun")), 1);
	TestEqual(TEXT("Commandlet rejects traversal savedir"),
		Cmd->Main(TEXT("-savedir=/Game/../Escape -dryrun")), 1);
	TestEqual(TEXT("Commandlet returns CreateFailed when -only matches 0 entries"),
		Cmd->Main(TEXT("-only=NonExistent_DemoAsset_XYZ -dryrun")), 1);
	TestEqual(TEXT("Commandlet passes -dryrun for valid target without loading"),
		Cmd->Main(TEXT("-only=DA_Demo_SaveConfig -dryrun -savedir=/Game/PGX_Demo_UnitTestProbe")), 0);

	// 2. DemoPopulator honest enum status + real property delta vs CDO
	UPGXSaveConfig* SaveDA = NewObject<UPGXSaveConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	TestEqual(TEXT("SaveConfig populates cleanly as Populated"),
		FPGXDemoPopulator::PopulateDemoWithStatus(SaveDA), EPGXDemoPopulateStatus::Populated);

	UPGXObjectDataAsset* ObjDA = NewObject<UPGXObjectDataAsset>(
		GetTransientPackage(), UPGXObjectDataAsset::StaticClass(), FName(TEXT("DA_Item_IronSword")), RF_Transient);
	TestEqual(TEXT("UPGXObjectDataAsset populates cleanly as Populated"),
		FPGXDemoPopulator::PopulateDemoWithStatus(ObjDA), EPGXDemoPopulateStatus::Populated);
	TestFalse(TEXT("ObjectDA AssetId populated"), ObjDA->AssetId.IsNone());
	TestTrue(TEXT("ObjectDA CategoryTag populated"), ObjDA->CategoryTag.IsValid());
	TestFalse(TEXT("ObjectDA DisplayName populated"), ObjDA->DisplayName.IsEmpty());
	TestFalse(TEXT("ObjectDA Description populated"), ObjDA->Description.IsEmpty());

	UPGXProjectProfileConfig* ProfileDA = NewObject<UPGXProjectProfileConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	TestEqual(TEXT("ProjectProfileConfig reports DefaultsOnly honestly"),
		FPGXDemoPopulator::PopulateDemoWithStatus(ProfileDA), EPGXDemoPopulateStatus::DefaultsOnly);
	TestFalse(TEXT("PopulateDemo wrapper returns false for DefaultsOnly"),
		FPGXDemoPopulator::PopulateDemo(ProfileDA));

	UPGXAIConfig* UnhandledDA = NewObject<UPGXAIConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	TestEqual(TEXT("Unhandled DA returns Unsupported"),
		FPGXDemoPopulator::PopulateDemoWithStatus(UnhandledDA), EPGXDemoPopulateStatus::Unsupported);

	// 3. Verify DemoRegistry tooltips & icons are truthful
	for (const FPGXDemoEntry& Entry : FPGXDemoRegistry::GetDemoEntries())
	{
		TestFalse(FString::Printf(TEXT("%s must not advertise nonexistent draw calls / particle limits"), *Entry.SuggestedName),
			Entry.Tooltip.Contains(TEXT("draw calls")) || Entry.Tooltip.Contains(TEXT("particle limits")));
		TestFalse(FString::Printf(TEXT("%s must not use missing ClassIcon.{Weapon,Pickup,Guard,Input}"), *Entry.SuggestedName),
			Entry.IconStyleName == TEXT("ClassIcon.Weapon")
			|| Entry.IconStyleName == TEXT("ClassIcon.Pickup")
			|| Entry.IconStyleName == TEXT("ClassIcon.Guard")
			|| Entry.IconStyleName == TEXT("ClassIcon.Input"));
	}

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_DescriptorValidatorParsingTest,
	"PGX.SimHarness.Stabilization.DescriptorValidatorParsing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_DescriptorValidatorParsingTest::RunTest(const FString& /*Parameters*/)
{
	PGXSimHarnessStabilization::FScopedTempDir TempDir(TEXT("DescValidator"));
	const FString BuildCsPath = TempDir.DirPath / TEXT("Sample.Build.cs");
	const FString UPluginPath = TempDir.DirPath / TEXT("Sample.uplugin");

	const FString BuildCsContent = TEXT(
		"// \"CommentedOutModule\"\n"
		"/* \"BlockCommentedModule\" */\n"
		"PrivateDependencyModuleNames.AddRange(new string[] { \"LiveModuleA\" });\n");
	TestTrue(TEXT("Write sample Build.cs"), FFileHelper::SaveStringToFile(BuildCsContent, *BuildCsPath));

	TArray<FPGXPluginDescriptorDependencyValidator::FDependencyCheck> Checks;
	Checks.Add({ TEXT("PluginA"), TEXT("LiveModuleA") });
	Checks.Add({ TEXT("CommentedPlugin"), TEXT("CommentedOutModule") });
	Checks.Add({ TEXT("BlockPlugin"), TEXT("BlockCommentedModule") });

	// Case 1: compact JSON Enabled:true -> comment strings ignored, passes
	TestTrue(TEXT("Write compact valid .uplugin"),
		FFileHelper::SaveStringToFile(TEXT("{\"FileVersion\":3,\"Plugins\":[{\"Name\":\"PluginA\",\"Enabled\":true}]}"), *UPluginPath));
	TArray<FString> Issues;
	TestTrue(TEXT("Commented modules do not fail and compact Enabled:true JSON passes"),
		FPGXPluginDescriptorDependencyValidator::ValidateBuildModulesDeclaredInDescriptor(
			BuildCsPath, UPluginPath, Checks, Issues, true));

	// Case 2: Enabled:false -> must fail
	Issues.Reset();
	TestTrue(TEXT("Write disabled .uplugin"),
		FFileHelper::SaveStringToFile(TEXT("{\"FileVersion\":3,\"Plugins\":[{\"Name\":\"PluginA\",\"Enabled\":false}]}"), *UPluginPath));
	TestFalse(TEXT("Enabled:false must fail descriptor validation"),
		FPGXPluginDescriptorDependencyValidator::ValidateBuildModulesDeclaredInDescriptor(
			BuildCsPath, UPluginPath, Checks, Issues, false));

	// Case 3: extraneous Enabled:true plugin detected when bidirectional check enabled
	Issues.Reset();
	TestTrue(TEXT("Write .uplugin with extraneous dep"),
		FFileHelper::SaveStringToFile(TEXT("{\"FileVersion\":3,\"Plugins\":[{\"Name\":\"PluginA\",\"Enabled\":true},{\"Name\":\"UnusedPlugin\",\"Enabled\":true}]}"), *UPluginPath));
	TestFalse(TEXT("Extraneous Enabled:true plugin must fail when bCheckExtraneousEnabledPlugins=true"),
		FPGXPluginDescriptorDependencyValidator::ValidateBuildModulesDeclaredInDescriptor(
			BuildCsPath, UPluginPath, Checks, Issues, true));

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_TagsLifecycleAndInputRestoreTest,
	"PGX.SimHarness.Stabilization.TagsLifecycleAndInputRestore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_TagsLifecycleAndInputRestoreTest::RunTest(const FString& /*Parameters*/)
{
	// 1. Verify PGX.Harness.PSO.Context.Cinematic + key PGX.Harness.* tags are registered cleanly
	const TArray<FName> RequiredHarnessTags = {
		FName(TEXT("PGX.Harness.PSO.Context.Cinematic")),
		FName(TEXT("PGX.Harness.PSO.Context.MainMenu")),
		FName(TEXT("PGX.Harness.Input.Context.Gameplay")),
		FName(TEXT("PGX.Harness.Input.Context.UI")),
		FName(TEXT("PGX.Harness.Spawn.Wave.Smoke")),
		FName(TEXT("PGX.Harness.Ability.Smoke")),
		FName(TEXT("PGX.Harness.Registry.Items")),
		FName(TEXT("PGX.Harness.Registry.NPCs"))
	};
	for (const FName& TagName : RequiredHarnessTags)
	{
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TagName, false);
		TestTrue(FString::Printf(TEXT("Harness tag registered: %s"), *TagName.ToString()), Tag.IsValid());
	}

	// 2. Verify PanelList inclusion of AudioInspector and TradeInspector + HasTabSpawner filter
	const TArray<FName>& DataPanels = PGX::Harness::GetHarnessDataPanelIds();
	const TArray<FName>& ToolingPanels = PGX::Harness::GetHarnessToolingPanelIds();
	TestTrue(TEXT("Panel list includes PGXAudioInspector"), DataPanels.Contains(FName(TEXT("PGXAudioInspector"))));
	TestTrue(TEXT("Panel list includes PGXTradeInspector"), ToolingPanels.Contains(FName(TEXT("PGXTradeInspector"))));
	const TArray<FName> FilteredUnitPanels = FPGXVisualHarness::GetUnitTestOnlyPanelIds();
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		TestEqual(TEXT("Headless GetUnitTestOnlyPanelIds filters to 0 when spawners uninitialized"),
			FilteredUnitPanels.Num(), 0);
	}

	// 3. Component lifecycle + OwnedResourceTracker + VisualHarness InputConfig restore + ExportReport accuracy
	PGXSimHarnessStabilization::FScopedStandaloneWorld ScopedWorld(TEXT("PGXSimHarness_LifecycleAndRestore"));
	UWorld* World = ScopedWorld.GetWorld();
	UGameInstance* GI = ScopedWorld.GetGameInstance();
	if (!TestNotNull(TEXT("Standalone world initialized"), World) || !TestNotNull(TEXT("Standalone GI initialized"), GI))
	{
		return false;
	}

	// ComponentLifecycle + OwnedResourceTracker
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* TestActor = World->SpawnActor<AActor>(AActor::StaticClass(), SpawnParams);
	if (TestNotNull(TEXT("Spawned transient actor for lifecycle test"), TestActor))
	{
		UPGXAbilityComponent* Comp = FPGXComponentLifecycleHarness::CreateRuntimeComponent<UPGXAbilityComponent>(World, TestActor);
		TestNotNull(TEXT("CreateRuntimeComponent attached UPGXAbilityComponent"), Comp);
		if (Comp)
		{
			TestTrue(TEXT("CreateRuntimeComponent invoked BeginPlay"), Comp->HasBegunPlay());
		}
		FPGXOwnedResourceTracker Tracker;
		const FGameplayTag OwnerTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Harness.Ability.Smoke")), false);
		Tracker.TrackActor(TestActor, OwnerTag);
		TestEqual(TEXT("OwnedResourceTracker destroys exact tracked actor"), Tracker.DestroyActorsForTag(OwnerTag), 1);
	}

	// InputConfig restore + VerifyAllAPIs + ExportReport categorization
	UPGXInputSubsystem* InputSub = FPGXSubsystemResolver::GetGISubsystem<UPGXInputSubsystem>(GI);
	UPGXInputConfig* OriginalInputConfig = NewObject<UPGXInputConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	if (InputSub)
	{
		InputSub->SetInputConfig(OriginalInputConfig);
	}

	FPGXVisualHarness Harness;
	Harness.Setup(World);
	if (TestTrue(TEXT("VisualHarness Setup succeeds on standalone world"), Harness.IsActive()))
	{
		ON_SCOPE_EXIT
		{
			if (Harness.IsActive())
			{
				Harness.Teardown();
			}
		};

		Harness.VerifyAllAPIs();
		TestTrue(TEXT("VerifyAllAPIs recorded >= 1 run"), Harness.GetVerificationRunCount() >= 1);

		const FString ReportPath = Harness.ExportReport();
		FString ReportMd;
		if (TestFalse(TEXT("ExportReport returned valid file path"), ReportPath.IsEmpty())
			&& TestTrue(TEXT("ExportReport file readable"), FFileHelper::LoadFileToString(ReportMd, *ReportPath)))
		{
			// VerifyAllAPIs must NOT be misclassified under "Not Executed"
			const int32 NotExecutedIdx = ReportMd.Find(TEXT("## Not Executed"));
			const FString NotExecutedSection = (NotExecutedIdx != INDEX_NONE) ? ReportMd.Mid(NotExecutedIdx) : FString();
			TestFalse(TEXT("VerifyAllAPIs must not appear under Not Executed after execution"),
				NotExecutedSection.Contains(TEXT("VerifyAllAPIs")));
			IFileManager::Get().Delete(*ReportPath, false, true);
		}
	}

	if (InputSub)
	{
		TestEqual(TEXT("TeardownInput must restore pre-harness InputConfig"),
			InputSub->GetActiveInputConfig(), OriginalInputConfig);
		TestEqual(TEXT("TeardownInput must deactivate all harness contexts"),
			InputSub->GetActiveContexts().Num(), 0);
	}

	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS

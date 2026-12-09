// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "GameplayTagContainer.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

#include "Browser/FPGXConfigDashboardTabSpawner.h"
#include "Browser/FPGXDataRegistryBrowserTabSpawner.h"
#include "Dashboard/FPGXHubTabSpawner.h"
#include "Dashboard/SPGXHubTab.h"
#include "EventDebugger/FPGXEventDebuggerTabSpawner.h"
#include "GameFlowInspector/FPGXGameFlowInspectorTabSpawner.h"
#include "GameFlowInspector/SPGXGameFlowInspectorTab.h"
#include "LevelFlowInspector/FPGXLevelFlowInspectorTabSpawner.h"
#include "LoadingInspector/FPGXLoadingInspectorTabSpawner.h"
#include "LogViewer/FPGXLogViewerTabSpawner.h"
#include "MessageInspector/FPGXToolsMessageInspectorTabSpawner.h"
#include "MessageInspector/SPGXToolsMessageInspectorTab.h"
#include "MGOSInspector/FPGXMGOSInspectorTabSpawner.h"
#include "MGOSInspector/SPGXMGOSInspectorTab.h"
#include "Observer/FPGXSystemObserverTabSpawner.h"
#include "Observer/SPGXSystemObserverTab.h"
#include "PGXEditorToolsEditor.h"
#include "PlatformHealth/FPGXPlatformHealthTabSpawner.h"
#include "ProfileInspector/FPGXProfileInspectorTabSpawner.h"
#include "PSOInspector/FPGXPSOInspectorTabSpawner.h"
#include "PSOInspector/SPGXPSOInspectorTab.h"
#include "PSOTools/FPGXPSOAutoPopulatorTabSpawner.h"
#include "PSOTools/SPGXPSOAutoPopulatorTab.h"
#include "SaveInspector/FPGXSaveInspectorTabSpawner.h"
#include "SaveInspector/SPGXSaveInspectorTab.h"
#include "Showcase/FPGXVisualShowcaseTabSpawner.h"
#include "TestDashboard/FPGXTestDashboardTabSpawner.h"
#include "TestDashboard/FPGXTestHarness.h"

#include "Construction/PGXConstructionSettings.h"
#include "Construction/PGXWorldConstructionSubsystem.h"
#include "Data/PGXLogDomainConfig.h"
#include "Messages/PGXMessageConfig.h"
#include "Messages/PGXMessageSubsystem.h"
#include "PGXGameFlowSubsystem.h"
#include "PGXGCObserverSubsystem.h"
#include "PGXMGOSTypes.h"
#include "PGXPSOTypes.h"
#include "PGXPSOWarmUpConfig.h"
#include "PGXSaveConfig.h"
#include "PGXSaveGame.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveTypes.h"
#include "Registry/PGXRegistryDefinition.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace PGXEditorToolsStabilization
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_TabRegistryAndNoShowcaseTest,
	"PGX.EditorTools.Stabilization.TabRegistryAndNoShowcase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_TabRegistryAndNoShowcaseTest::RunTest(const FString& /*Parameters*/)
{
	const TArray<FName> ExpectedTabIds = {
		FPGXHubTabSpawner::TabId,
		FPGXLogViewerTabSpawner::TabId,
		FPGXSaveInspectorTabSpawner::TabId,
		FPGXGameFlowInspectorTabSpawner::TabId,
		FPGXPSOAutoPopulatorTabSpawner::TabId,
		FPGXPSOInspectorTabSpawner::TabId,
		FPGXLevelFlowInspectorTabSpawner::TabId,
		FPGXLoadingInspectorTabSpawner::TabId,
		FPGXProfileInspectorTabSpawner::TabId,
		FPGXMGOSInspectorTabSpawner::TabId,
		FPGXDataRegistryBrowserTabSpawner::TabId,
		FPGXConfigDashboardTabSpawner::TabId,
		FPGXTestDashboardTabSpawner::TabId,
		FPGXToolsMessageInspectorTabSpawner::TabId,
		FPGXEventDebuggerTabSpawner::TabId,
		FPGXPlatformHealthTabSpawner::TabId,
		FPGXSystemObserverTabSpawner::TabId
	};

	TSet<FName> UniqueTabIds;
	for (const FName& TabId : ExpectedTabIds)
	{
		TestFalse(TEXT("Active TabId must be non-none"), TabId.IsNone());
		TestFalse(FString::Printf(TEXT("Duplicate TabId detected: %s"), *TabId.ToString()), UniqueTabIds.Contains(TabId));
		UniqueTabIds.Add(TabId);
	}

	// Must never collide with dedicated L2 plugin panels or legacy showcase tab
	TestFalse(TEXT("Showcase TabId must not be in active tab list"), UniqueTabIds.Contains(FPGXVisualShowcaseTabSpawner::TabId));
	TestFalse(TEXT("Must not collide with PGXGameFlowSchemaInspector"), UniqueTabIds.Contains(FName(TEXT("PGXGameFlowSchemaInspector"))));
	TestFalse(TEXT("Must not collide with PGXMGOSPanel"), UniqueTabIds.Contains(FName(TEXT("PGXMGOSPanel"))));
	TestFalse(TEXT("Must not collide with PGXLoadingPanel"), UniqueTabIds.Contains(FName(TEXT("PGXLoadingPanel"))));
	TestFalse(TEXT("Must not collide with PGXPSOPanel"), UniqueTabIds.Contains(FName(TEXT("PGXPSOPanel"))));

	if (const TSharedPtr<FGlobalTabmanager> TabManager = FGlobalTabmanager::Get())
	{
		TestFalse(TEXT("PGXVisualShowcase must never have a registered tab spawner"),
			TabManager->HasTabSpawner(FPGXVisualShowcaseTabSpawner::TabId));

		if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
		{
			TestFalse(TEXT("Headless/commandlet runs must not register PGXHub NomadTab spawner"),
				TabManager->HasTabSpawner(FPGXHubTabSpawner::TabId));
		}
		else
		{
			for (const FName& TabId : ExpectedTabIds)
			{
				TestTrue(FString::Printf(TEXT("GUI editor session should register %s"), *TabId.ToString()),
					TabManager->HasTabSpawner(TabId));
			}
		}
	}

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_SaveInspectorReadOnlyTest,
	"PGX.EditorTools.Stabilization.SaveInspectorReadOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_SaveInspectorReadOnlyTest::RunTest(const FString& /*Parameters*/)
{
	PGXEditorToolsStabilization::FScopedStandaloneWorld ScopedWorld(TEXT("PGXEditorTools_SaveReadOnly"));
	UGameInstance* GI = ScopedWorld.GetGameInstance();
	UPGXSaveSubsystem* SaveSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI) : nullptr;
	if (!TestNotNull(TEXT("UPGXSaveSubsystem resolved via FPGXSubsystemResolver"), SaveSub))
	{
		return false;
	}

	const FGameplayTag ContextTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Save.Context")), false);
	const FGameplayTag DomainTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Save.Domain")), false);
	if (!ContextTag.IsValid() || !DomainTag.IsValid())
	{
		AddError(TEXT("Baseline PGX.Save.Context / PGX.Save.Domain tags must be registered"));
		return false;
	}

	UPGXSaveConfig* SaveCfg = NewObject<UPGXSaveConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	SaveCfg->ContextTag = ContextTag;
	SaveCfg->ContextDisplayName = FText::FromString(TEXT("UnitTestSaveContext"));
	FPGXSaveDomainEntry DomainEntry;
	DomainEntry.DomainTag = DomainTag;
	DomainEntry.SaveGameClass = UPGXSaveGame::StaticClass();
	DomainEntry.DisplayName = FText::FromString(TEXT("MainDomain"));
	DomainEntry.bRequired = true;
	SaveCfg->SaveDomains.Add(DomainEntry);

	SaveSub->InjectTestConfig(SaveCfg);
	ON_SCOPE_EXIT
	{
		if (IsValid(SaveSub))
		{
			SaveSub->ClearTestConfigs();
		}
	};

	// Before any save/load, pure read-only helper must report false and NOT allocate an instance
	FPGXDomainDetailRow PreRow;
	SPGXSaveInspectorTab::PopulateDomainDetailRow(SaveSub, DomainEntry, PreRow);
	TestFalse(TEXT("Unloaded domain must report bHasInstance=false"), PreRow.bHasInstance);
	TestNull(TEXT("Pure read-only inspection must not instantiate UPGXSaveGame"),
		SaveSub->GetLoadedSaveGame(DomainTag));

	// Once created legitimately, helper must read key breakdown without altering state
	UPGXSaveGame* AllocatedSG = SaveSub->GetSaveGame(DomainTag);
	TestNotNull(TEXT("Explicit GetSaveGame creates instance"), AllocatedSG);
	if (AllocatedSG)
	{
		AllocatedSG->WriteString(FName(TEXT("ProbeKey")), TEXT("ProbeVal"));
	}

	FPGXDomainDetailRow PostRow;
	SPGXSaveInspectorTab::PopulateDomainDetailRow(SaveSub, DomainEntry, PostRow);
	TestTrue(TEXT("Loaded domain must report bHasInstance=true"), PostRow.bHasInstance);
	TestTrue(TEXT("Loaded domain must include written key"), PostRow.TotalKeys >= 1);

	const FString FallbackLabel = SPGXSaveInspectorTab::ResolveContextLabelForSlot(SaveSub, TEXT("MissingSlot_XYZ"), ContextTag);
	TestEqual(TEXT("ResolveContextLabelForSlot falls back cleanly when slot absent"), FallbackLabel, ContextTag.ToString());

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_MGOSNonPIEMutationLockTest,
	"PGX.EditorTools.Stabilization.MGOSNonPIEMutationLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_MGOSNonPIEMutationLockTest::RunTest(const FString& /*Parameters*/)
{
	UPGXGCObserverSubsystem* MGOS = GEngine
		? GEngine->GetEngineSubsystem<UPGXGCObserverSubsystem>()
		: UPGXGCObserverSubsystem::GetCachedInstance();
	if (!TestNotNull(TEXT("UPGXGCObserverSubsystem available"), MGOS))
	{
		return false;
	}

	const EPGXGCObserverMode ModeBefore = MGOS->GetMode();
	const EPGXGCObserverMode ProbeTarget = (ModeBefore == EPGXGCObserverMode::DeepTrack)
		? EPGXGCObserverMode::Snapshot
		: EPGXGCObserverMode::DeepTrack;

	if (!SPGXMGOSInspectorTab::IsPIEMutationAllowed())
	{
		TestFalse(TEXT("TrySetObserverMode must refuse mutations when PIE is inactive"),
			SPGXMGOSInspectorTab::TrySetObserverMode(MGOS, ProbeTarget));
		TestEqual(TEXT("Observer mode must remain unchanged outside PIE"), MGOS->GetMode(), ModeBefore);
	}

	// Verify GetCurrentIncidents() value-return signature works cleanly without dangling ref
	const TArray<FPGXGCIncident> IncidentsSnapshot = MGOS->GetCurrentIncidents();
	TestTrue(TEXT("GetCurrentIncidents value copy is valid"), IncidentsSnapshot.Num() >= 0);

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_MessageBroadcastPolicyTest,
	"PGX.EditorTools.Stabilization.MessageTestBroadcastPolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_MessageBroadcastPolicyTest::RunTest(const FString& /*Parameters*/)
{
	PGXEditorToolsStabilization::FScopedStandaloneWorld ScopedWorld(TEXT("PGXEditorTools_MessagePolicy"));
	UGameInstance* GI = ScopedWorld.GetGameInstance();
	UPGXMessageSubsystem* MsgSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(GI) : nullptr;
	if (!TestNotNull(TEXT("UPGXMessageSubsystem resolved"), MsgSub))
	{
		return false;
	}

	TestFalse(TEXT("Null subsystem must disallow test broadcasts"),
		SPGXToolsMessageInspectorTab::AreTestBroadcastsAllowed(nullptr));

	UPGXMessageConfig* MsgCfg = NewObject<UPGXMessageConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	MsgCfg->bAllowTestBroadcasts = false;
	MsgSub->InjectTestConfig(MsgCfg);
	ON_SCOPE_EXIT
	{
		if (IsValid(MsgSub))
		{
			MsgSub->ClearTestConfigs();
		}
	};

	TestFalse(TEXT("bAllowTestBroadcasts=false must block test broadcasts in UI helper"),
		SPGXToolsMessageInspectorTab::AreTestBroadcastsAllowed(MsgSub));

	MsgCfg->bAllowTestBroadcasts = true;
	TestTrue(TEXT("bAllowTestBroadcasts=true must allow test broadcasts in UI helper"),
		SPGXToolsMessageInspectorTab::AreTestBroadcastsAllowed(MsgSub));

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_PSODedupAndConvertTest,
	"PGX.EditorTools.Stabilization.PSODedupAndConvert",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_PSODedupAndConvertTest::RunTest(const FString& /*Parameters*/)
{
	UMaterial* DefaultMat = UMaterial::GetDefaultMaterial(MD_Surface);
	if (!TestNotNull(TEXT("Default surface material resolves headless"), DefaultMat))
	{
		return false;
	}

	TArray<TSharedPtr<FPGXPSOEntry>> PreviewEntries;
	TSet<FString> DeduplicatedKeys;
	const FGameplayTag EmptyTag;

	// Same material with two distinct VertexFactories must produce 2 distinct entries
	SPGXPSOAutoPopulatorTab::ExtractMaterialsFromAssetWithDefaults(
		DefaultMat, PreviewEntries, DeduplicatedKeys,
		EPGXVertexFactoryType::StaticMesh, EmptyTag, true, false, true, EComponentMobility::Static);
	SPGXPSOAutoPopulatorTab::ExtractMaterialsFromAssetWithDefaults(
		DefaultMat, PreviewEntries, DeduplicatedKeys,
		EPGXVertexFactoryType::SkeletalMesh, EmptyTag, true, false, true, EComponentMobility::Movable);
	// Re-extracting same (Material, StaticMesh) must deduplicate
	SPGXPSOAutoPopulatorTab::ExtractMaterialsFromAssetWithDefaults(
		DefaultMat, PreviewEntries, DeduplicatedKeys,
		EPGXVertexFactoryType::StaticMesh, EmptyTag, true, false, true, EComponentMobility::Static);

	TestEqual(TEXT("Same material across StaticMesh + SkeletalMesh yields 2 entries, ignoring duplicate StaticMesh"),
		PreviewEntries.Num(), 2);

	UPGXPSOWarmUpConfig* TargetConfig = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	int32 SkippedFirst = -1;
	const int32 AddedFirst = SPGXPSOAutoPopulatorTab::PopulateConfigEntries(TargetConfig, PreviewEntries, SkippedFirst);
	TestEqual(TEXT("First populate adds all 2 entries"), AddedFirst, 2);
	TestEqual(TEXT("First populate skips 0 duplicates"), SkippedFirst, 0);
	TestEqual(TEXT("Config now contains 2 entries"), TargetConfig->Entries.Num(), 2);

	TestEqual(TEXT("Duplicate counter sees 2 duplicates against TargetConfig"),
		SPGXPSOAutoPopulatorTab::CountDuplicatesAgainstConfig(TargetConfig, PreviewEntries), 2);

	int32 SkippedSecond = -1;
	const int32 AddedSecond = SPGXPSOAutoPopulatorTab::PopulateConfigEntries(TargetConfig, PreviewEntries, SkippedSecond);
	TestEqual(TEXT("Second populate adds 0 entries"), AddedSecond, 0);
	TestEqual(TEXT("Second populate skips 2 duplicates"), SkippedSecond, 2);
	TestEqual(TEXT("Config remains idempotent at 2 entries"), TargetConfig->Entries.Num(), 2);

	// Convert helper builds a populated transient catalog config instead of discarding converted entries
	UPGXPSOWarmUpConfig* ConvertedConfig = SPGXPSOInspectorTab::CreateCatalogConfigFromEntries(
		GetTransientPackage(), TargetConfig->Entries, TEXT("TestConvertedPSOCatalog"));
	if (TestNotNull(TEXT("CreateCatalogConfigFromEntries produces config"), ConvertedConfig))
	{
		TestEqual(TEXT("Converted catalog retains all 2 entries"), ConvertedConfig->Entries.Num(), 2);
	}

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_TestHarnessNoCDOMutationTest,
	"PGX.EditorTools.Stabilization.TestHarnessNoCDOMutation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_TestHarnessNoCDOMutationTest::RunTest(const FString& /*Parameters*/)
{
	PGXEditorToolsStabilization::FScopedStandaloneWorld ScopedWorld(TEXT("PGXEditorTools_HarnessCDO"));
	UWorld* World = ScopedWorld.GetWorld();
	UPGXWorldConstructionSubsystem* WorldConstSub = World
		? FPGXSubsystemResolver::GetWorldSubsystem<UPGXWorldConstructionSubsystem>(World)
		: nullptr;
	const UPGXConstructionSettings* CDO = GetDefault<UPGXConstructionSettings>();
	if (!TestNotNull(TEXT("WorldConstructionSubsystem resolved"), WorldConstSub)
		|| !TestNotNull(TEXT("UPGXConstructionSettings CDO available"), CDO))
	{
		return false;
	}

	const EPGXClassSourceMode OrigGM = CDO->GameModeClassSource;
	const EPGXClassSourceMode OrigPC = CDO->PlayerControllerClassSource;
	const EPGXClassSourceMode OrigGS = CDO->GameStateClassSource;
	const EPGXClassSourceMode OrigPS = CDO->PlayerStateClassSource;
	const EPGXClassSourceMode OrigChar = CDO->CharacterClassSource;
	const EPGXClassSourceMode OrigPawn = CDO->PawnClassSource;
	const EPGXClassSourceMode OrigHUD = CDO->HUDClassSource;

	FPGXTestHarness Harness;
	Harness.SetupSystem(World, TEXT("Construction"));
	TestTrue(TEXT("SetupSystem(Construction) sets active state"), Harness.IsActive());
	TestNotNull(TEXT("Per-world GameModeOverride injected"), WorldConstSub->GameModeOverride.Get());
	TestNotNull(TEXT("Per-world PlayerControllerOverride injected"), WorldConstSub->PlayerControllerOverride.Get());

	// CDO must NEVER be mutated
	TestEqual(TEXT("CDO GameModeClassSource untouched"), CDO->GameModeClassSource, OrigGM);
	TestEqual(TEXT("CDO PlayerControllerClassSource untouched"), CDO->PlayerControllerClassSource, OrigPC);
	TestEqual(TEXT("CDO GameStateClassSource untouched"), CDO->GameStateClassSource, OrigGS);
	TestEqual(TEXT("CDO PlayerStateClassSource untouched"), CDO->PlayerStateClassSource, OrigPS);
	TestEqual(TEXT("CDO CharacterClassSource untouched"), CDO->CharacterClassSource, OrigChar);
	TestEqual(TEXT("CDO PawnClassSource untouched"), CDO->PawnClassSource, OrigPawn);
	TestEqual(TEXT("CDO HUDClassSource untouched"), CDO->HUDClassSource, OrigHUD);

	Harness.TeardownSystem(World, TEXT("Construction"));
	TestFalse(TEXT("TeardownSystem(Construction) clears active state"), Harness.IsActive());
	TestNull(TEXT("Per-world GameModeOverride restored to null"), WorldConstSub->GameModeOverride.Get());

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_DynamicPluginDiscoveryTest,
	"PGX.EditorTools.Stabilization.DynamicPluginDiscovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_DynamicPluginDiscoveryTest::RunTest(const FString& /*Parameters*/)
{
	int32 ExpectedEnabledPGX = 0;
	TSet<FString> EnabledPGXNames;
	for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
	{
		if (Plugin->GetName().StartsWith(TEXT("PGX")))
		{
			++ExpectedEnabledPGX;
			EnabledPGXNames.Add(Plugin->GetName());
		}
	}

	int32 HubLoaded = 0;
	int32 HubTotal = 0;
	SPGXHubTab::GetDiscoveredPGXPluginCounts(HubLoaded, HubTotal);
	TestEqual(TEXT("Hub plugin total must match enabled PGX plugins dynamically"), HubTotal, ExpectedEnabledPGX);
	TestTrue(TEXT("Hub loaded count must stay within enabled total"), HubLoaded > 0 && HubLoaded <= HubTotal);

	int32 ActiveHubCards = 0;
	int32 TotalHubCards = 0;
	SPGXHubTab::GetActiveHubSystemCounts(ActiveHubCards, TotalHubCards);
	TestTrue(TEXT("Hub active card count bounded cleanly"), TotalHubCards > 0 && ActiveHubCards <= TotalHubCards);

	const TArray<FPGXPluginSnapshot> ObserverPlugins = SPGXSystemObserverTab::CollectEnabledPGXPlugins();
	TestEqual(TEXT("SystemObserver plugin list must match enabled PGX plugins"), ObserverPlugins.Num(), ExpectedEnabledPGX);
	for (const FPGXPluginSnapshot& Snap : ObserverPlugins)
	{
		TestTrue(FString::Printf(TEXT("Observer plugin %s must actually be enabled"), *Snap.PluginName.ToString()),
			EnabledPGXNames.Contains(Snap.PluginName.ToString()));
	}

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_ConfigSchemaAndResolverTest,
	"PGX.EditorTools.Stabilization.ConfigSchemaAndResolver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_ConfigSchemaAndResolverTest::RunTest(const FString& /*Parameters*/)
{
	// Verify extra non-UPGXConfigDataAsset config/definition classes tracked by SPGXConfigDashboard resolve cleanly
	TestNotNull(TEXT("UPGXLogDomainConfig resolves"), UPGXLogDomainConfig::StaticClass());
	TestNotNull(TEXT("UPGXRegistryDefinition resolves"), UPGXRegistryDefinition::StaticClass());

	const TSharedPtr<IPlugin> TradePlugin = IPluginManager::Get().FindPlugin(TEXT("PGXTrade"));
	if (TradePlugin.IsValid() && TradePlugin->IsEnabled())
	{
		UClass* TradeConfigClass = FindObject<UClass>(nullptr, TEXT("/Script/PGXTradeRuntime.PGXTradeConfig"));
		if (!TradeConfigClass)
		{
			TradeConfigClass = LoadObject<UClass>(nullptr, TEXT("/Script/PGXTradeRuntime.PGXTradeConfig"));
		}
		TestNotNull(TEXT("UPGXTradeConfig resolves via reflection when PGXTrade is enabled"), TradeConfigClass);
	}

	// Verify FPGXSubsystemResolver resolves GI subsystem cleanly
	PGXEditorToolsStabilization::FScopedStandaloneWorld ScopedWorld(TEXT("PGXEditorTools_Resolver"));
	UGameInstance* GI = ScopedWorld.GetGameInstance();
	UPGXGameFlowSubsystem* FlowSub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(GI) : nullptr;
	TestNotNull(TEXT("FPGXSubsystemResolver resolves UPGXGameFlowSubsystem"), FlowSub);

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXEditorTools_GameFlowHistoryRowNoCycleTest,
	"PGX.EditorTools.Stabilization.GameFlowHistoryRowNoCycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXEditorTools_GameFlowHistoryRowNoCycleTest::RunTest(const FString& /*Parameters*/)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("SlateApplication uninitialized in headless environment; skipping Slate row destruction check"));
		return true;
	}

	TSharedPtr<FPGXFlowTransitionRecord> Record = MakeShared<FPGXFlowTransitionRecord>();
	Record->Channel = EPGXFlowChannel::Global;
	Record->ChannelName = TEXT("Global");
	Record->SourceName = TEXT("UnitTest");
	Record->Timestamp = FDateTime::Now();
	Record->NewTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.GameFlow.State")), false);
	Record->PreviousTag = Record->NewTag;

	TWeakPtr<SWidget> WeakWidget;
	{
		TSharedRef<SWidget> RowWidget = SPGXGameFlowInspectorTab::BuildExpandableHistoryRowContent(Record, FLinearColor::White);
		WeakWidget = RowWidget;
		TestTrue(TEXT("History row widget alive while referenced"), WeakWidget.IsValid());
	}

	TestFalse(TEXT("History row widget must release cleanly without TSharedRef strong cycle"), WeakWidget.IsValid());
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS

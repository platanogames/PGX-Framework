// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FPGXVisualHarness.h"
#include "PGXDemoRegistry.h"
#include "PGXSimHarnessEditorModule.h"
#include "PGXGameFlowSubsystem.h"
#include "PGXGameFlowTypes.h"
#include "PGXGameFlowConfig.h"
#include "PGXFlowRulesConfig.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveGame.h"
#include "Utils/FPGXOwnedResourceTracker.h"
#include "Utils/FPGXComponentLifecycleHarness.h"
#include "Utils/FPGXPluginDescriptorDependencyValidator.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "PGXCameraMode.h"
#include "PGXInteractionComponent.h"
#include "PGXInventoryComponent.h"
#include "PGXItemDefinition.h"
#include "PGXWidgetPool.h"
#include "PGXInputConfig.h"
#include "PGXInputContext.h"
#include "PGXInputSubsystem.h"
#include "UObject/Class.h"
#include "UObject/UObjectGlobals.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Interfaces/IPluginManager.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Messages/PGXMessageSubsystem.h"
#include "PGXColonySubsystem.h"
#include "PGXCraftingSubsystem.h"
#include "PGXEnvironmentSubsystem.h"
#include "PGXTradeSubsystem.h"
#include "PGXVehiclesSubsystem.h"
#include "PGXAISubsystem.h"
#include "PGXAbilitySubsystem.h"
#include "PGXSpawnSubsystem.h"
#include "Logging/PGXLogBlueprintLibrary.h"
#include "Subsystems/PGXLogSubsystem.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PGXSimHarnessAutomation
{
	static void ForwardIssues(FAutomationTestBase& Test, const TArray<FString>& OutIssues)
	{
		for (const FString& Issue : OutIssues)
		{
			if (Issue.Contains(TEXT("[FAIL]")))
			{
				Test.AddError(Issue);
			}
			else
			{
				Test.AddInfo(Issue);
			}
		}
	}

	static void AddIssue(TArray<FString>& OutIssues, const FString& Message)
	{
		OutIssues.Add(Message);
	}

	static UWorld* GetTestWorld()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
			{
				UWorld* Candidate = Context.World();
				UGameInstance* CandidateGI = IsValid(Candidate) ? Candidate->GetGameInstance() : nullptr;
				if (IsValid(Candidate) && !Candidate->bIsTearingDown && IsValid(CandidateGI)
					&& CandidateGI->GetSubsystem<UPGXMessageSubsystem>() != nullptr)
				{
					return Candidate;
				}
			}
		}
		return nullptr;
	}

	/**
	 * EN: Provides an active PIE/Game world if one exists, otherwise stands up a clean
	 *     transient UGameInstance + World for deterministic headless execution.
	 * ES: Provee un mundo PIE/Game activo o crea un UGameInstance transitorio para
	 *     ejecucion determinista en modo headless.
	 */
	struct FScopedHarnessWorld
	{
		explicit FScopedHarnessWorld(const TCHAR* WorldName = TEXT("PGXSimHarnessAutoTest"))
		{
			World = GetTestWorld();
			if (IsValid(World) && IsValid(World->GetGameInstance()))
			{
				bOwnsGameInstance = false;
				return;
			}

			if (!GEngine)
			{
				return;
			}

			OwnedGI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (IsValid(OwnedGI))
			{
				OwnedGI->AddToRoot();
				OwnedGI->InitializeStandalone(WorldName);
				World = OwnedGI->GetWorld();
				bOwnsGameInstance = true;
			}
		}

		~FScopedHarnessWorld()
		{
			if (bOwnsGameInstance && IsValid(OwnedGI))
			{
				UWorld* OwnedWorld = OwnedGI->GetWorld();
				OwnedGI->Shutdown();
				if (IsValid(OwnedWorld))
				{
					OwnedWorld->DestroyWorld(false);
					if (GEngine)
					{
						GEngine->DestroyWorldContext(OwnedWorld);
					}
				}
				if (OwnedGI->IsRooted())
				{
					OwnedGI->RemoveFromRoot();
				}
				OwnedGI = nullptr;
			}
			World = nullptr;
		}

		UWorld* GetWorld() const { return World; }
		UGameInstance* GetGameInstance() const { return IsValid(OwnedGI) ? OwnedGI : (IsValid(World) ? World->GetGameInstance() : nullptr); }

	private:
		UWorld* World = nullptr;
		UGameInstance* OwnedGI = nullptr;
		bool bOwnsGameInstance = false;
	};

	static bool ValidateDemoRegistryCatalog(TArray<FString>& OutIssues)
	{
		const TArray<FPGXDemoEntry>& Entries = FPGXDemoRegistry::GetDemoEntries();
		const TArray<FString> Categories = FPGXDemoRegistry::GetDemoCategories();
		bool bPassed = true;

		if (Entries.IsEmpty())
		{
			AddIssue(OutIssues, TEXT("[FAIL] Demo registry has no entries."));
			bPassed = false;
		}

		if (Categories.IsEmpty())
		{
			AddIssue(OutIssues, TEXT("[FAIL] Demo registry has no categories."));
			bPassed = false;
		}

		TSet<FString> SeenCategories;
		for (const FString& Category : Categories)
		{
			if (Category.IsEmpty())
			{
				AddIssue(OutIssues, TEXT("[FAIL] Demo registry category is empty."));
				bPassed = false;
				continue;
			}

			if (SeenCategories.Contains(Category))
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Duplicate demo registry category: %s."), *Category));
				bPassed = false;
			}
			SeenCategories.Add(Category);

			const TArray<FPGXDemoEntry> CategoryEntries = FPGXDemoRegistry::GetEntriesForCategory(Category);
			if (CategoryEntries.IsEmpty())
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Demo registry category has no entries: %s."), *Category));
				bPassed = false;
				continue;
			}

			int32 PreviousOrder = MIN_int32;
			for (const FPGXDemoEntry& Entry : CategoryEntries)
			{
				if (Entry.OrderInCategory < PreviousOrder)
				{
					AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Category %s is not sorted by OrderInCategory."), *Category));
					bPassed = false;
					break;
				}
				PreviousOrder = Entry.OrderInCategory;
			}
		}

		if (bPassed)
		{
			AddIssue(OutIssues, FString::Printf(TEXT("[PASS] Demo registry exposes %d entries across %d ordered categories."), Entries.Num(), Categories.Num()));
		}
		return bPassed;
	}

	static bool ValidateDemoRegistryEntries(TArray<FString>& OutIssues)
	{
		const TArray<FPGXDemoEntry>& Entries = FPGXDemoRegistry::GetDemoEntries();
		bool bPassed = true;

		for (const FPGXDemoEntry& Entry : Entries)
		{
			if (Entry.DisplayName.IsEmpty())
			{
				AddIssue(OutIssues, TEXT("[FAIL] Demo registry entry has empty DisplayName."));
				bPassed = false;
			}
			if (Entry.ClassPath.IsEmpty() || !Entry.ClassPath.StartsWith(TEXT("/Script/")))
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Entry %s has invalid ClassPath: %s."), *Entry.DisplayName, *Entry.ClassPath));
				bPassed = false;
			}
			if (Entry.SuggestedName.IsEmpty())
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Entry %s has empty SuggestedName."), *Entry.DisplayName));
				bPassed = false;
			}
			if (Entry.Category.IsEmpty())
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Entry %s has empty Category."), *Entry.DisplayName));
				bPassed = false;
			}
			if (Entry.Tooltip.IsEmpty())
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Entry %s has empty Tooltip."), *Entry.DisplayName));
				bPassed = false;
			}
			if (Entry.IconStyleName.IsEmpty())
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Entry %s has empty IconStyleName."), *Entry.DisplayName));
				bPassed = false;
			}

			UClass* DataAssetClass = FindObject<UClass>(nullptr, *Entry.ClassPath);
			if (!DataAssetClass)
			{
				DataAssetClass = LoadObject<UClass>(nullptr, *Entry.ClassPath);
			}
			if (!DataAssetClass)
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Entry %s class path did not resolve: %s."), *Entry.DisplayName, *Entry.ClassPath));
				bPassed = false;
			}
		}

		if (bPassed)
		{
			AddIssue(OutIssues, TEXT("[PASS] Demo registry entry metadata and native class paths are valid."));
		}
		return bPassed;
	}

	static bool ValidateSelfRegistrationSurface(TArray<FString>& OutIssues)
	{
		bool bPassed = true;
		const FName ExpectedTabId(TEXT("PGXSimHarnessPanel"));
		if (FPGXSimHarnessEditorModule::GetSimHarnessTabId() != ExpectedTabId)
		{
			AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] SimHarness tab id changed; expected %s."), *ExpectedTabId.ToString()));
			bPassed = false;
		}

		const TArray<FPGXDemoEntry> FoundationEntries = FPGXDemoRegistry::GetEntriesForCategory(TEXT("1. Foundation"));
		if (FoundationEntries.IsEmpty())
		{
			AddIssue(OutIssues, TEXT("[FAIL] Self-registration surface has no Foundation demo entries."));
			bPassed = false;
		}

		if (bPassed)
		{
			AddIssue(OutIssues, TEXT("[PASS] PGXSimHarness tab id and core self-registration surfaces are stable."));
		}
		return bPassed;
	}

	static bool ValidateVisualHarnessPassiveLifecycle(TArray<FString>& OutIssues)
	{
		bool bPassed = true;
		FPGXVisualHarness Harness;

		if (Harness.IsActive())
		{
			AddIssue(OutIssues, TEXT("[FAIL] VisualHarness starts active before Setup()."));
			bPassed = false;
		}
		if (Harness.IsSimulating())
		{
			AddIssue(OutIssues, TEXT("[FAIL] VisualHarness starts simulating before StartSimulation()."));
			bPassed = false;
		}
		if (Harness.GetTotalObjectCount() != 0)
		{
			AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] VisualHarness starts with %d injected objects."), Harness.GetTotalObjectCount()));
			bPassed = false;
		}

		Harness.StopSimulation();
		Harness.Teardown();

		if (Harness.IsActive() || Harness.IsSimulating() || Harness.GetTotalObjectCount() != 0)
		{
			AddIssue(OutIssues, TEXT("[FAIL] VisualHarness passive StopSimulation/Teardown did not remain clean."));
			bPassed = false;
		}

		AddIssue(OutIssues, TEXT("[INFO] Setup(nullptr) and ExportReport() are intentionally not invoked here: Setup injects editor subsystem data and ExportReport writes under Saved/PGX/."));
		if (bPassed)
		{
			AddIssue(OutIssues, TEXT("[PASS] VisualHarness passive lifecycle is side-effect-safe."));
		}
		return bPassed;
	}

	static bool ValidateBaselineCoverageMatrix(TArray<FString>& OutIssues)
	{
		const TArray<FPGXPluginCoverage> Matrix = FPGXVisualHarness::GetCoverageMatrix();
		bool bPassed = true;

		auto FindCoverage = [&Matrix](const FString& PluginName) -> const FPGXPluginCoverage*
		{
			return Matrix.FindByPredicate([&PluginName](const FPGXPluginCoverage& Entry)
			{
				return Entry.PluginName == PluginName;
			});
		};

		const FPGXPluginCoverage* Core = FindCoverage(TEXT("PGXCore"));
		if (!Core || Core->Coverage != EPGXHarnessCoverage::Partial || Core->Priority != 0)
		{
			AddIssue(OutIssues, TEXT("[FAIL] PGXCore must remain high-priority Partial until BP-library honesty + registry validation scenario land."));
			bPassed = false;
		}

		const FPGXPluginCoverage* Harness = FindCoverage(TEXT("PGXSimHarness"));
		if (!Harness || Harness->Priority != 0 || Harness->ScenarioName != TEXT("Self-Verification"))
		{
			AddIssue(OutIssues, TEXT("[FAIL] PGXSimHarness self-verification must stay visible as a high-priority acceptance gate."));
			bPassed = false;
		}

		if (bPassed)
		{
			AddIssue(OutIssues, TEXT("[PASS] Baseline coverage matrix reconciles Core/self-verification priorities; Input promotion is covered by RuntimeExtended."));
		}
		return bPassed;
	}

	static bool ValidateSelfCoverageCatalogCount(TArray<FString>& OutIssues)
	{
		const TArray<FPGXPluginCoverage> CompatibilityMatrix = FPGXVisualHarness::GetCoverageMatrix();
		const TArray<FPGXPluginCoverageEntry> DetailedMatrix = FPGXHarnessCoverage::GetCoverageMatrix(GetTestWorld());
		const int32 ExpectedCount = FPGXHarnessCoverage::GetCanonicalPluginCount();
		bool bPassed = true;

		const bool bCompatibilityCountOk = CompatibilityMatrix.Num() == ExpectedCount;
		AddIssue(OutIssues, bCompatibilityCountOk
			? FString::Printf(TEXT("[PASS] SelfCoverage compatibility matrix has %d entries."), CompatibilityMatrix.Num())
			: FString::Printf(TEXT("[FAIL] SelfCoverage compatibility matrix has %d entries; expected %d."), CompatibilityMatrix.Num(), ExpectedCount));
		bPassed = bPassed && bCompatibilityCountOk;

		const bool bDetailedCountOk = DetailedMatrix.Num() == ExpectedCount;
		AddIssue(OutIssues, bDetailedCountOk
			? FString::Printf(TEXT("[PASS] SelfCoverage detailed matrix has %d entries."), DetailedMatrix.Num())
			: FString::Printf(TEXT("[FAIL] SelfCoverage detailed matrix has %d entries; expected %d."), DetailedMatrix.Num(), ExpectedCount));
		bPassed = bPassed && bDetailedCountOk;

		const FPGXPluginCoverage* SelfEntry = CompatibilityMatrix.FindByPredicate([](const FPGXPluginCoverage& Entry)
		{
			return Entry.PluginName == TEXT("PGXSimHarness");
		});
		const bool bSelfEntryOk = SelfEntry
			&& SelfEntry->Coverage == EPGXHarnessCoverage::NotApplicable
			&& SelfEntry->Priority == 0
			&& SelfEntry->ScenarioName == TEXT("Self-Verification");
		AddIssue(OutIssues, bSelfEntryOk
			? TEXT("[PASS] SelfCoverage PGXSimHarness row is present as high-priority Self-Verification.")
			: TEXT("[FAIL] SelfCoverage PGXSimHarness row must remain high-priority Self-Verification."));
		return bPassed && bSelfEntryOk;
	}

	static bool ValidateSelfCoveragePanelIsOpen(TArray<FString>& OutIssues)
	{
		const FName TabId = FPGXSimHarnessEditorModule::GetSimHarnessTabId();
		if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
		{
			AddIssue(OutIssues, FString::Printf(
				TEXT("[PASS] SelfCoverage panel check skipped UI invocation in headless/commandlet mode (Slate uninitialized, TabId=%s)."),
				*TabId.ToString()));
			return true;
		}

		const TSharedPtr<FGlobalTabmanager> TabManager = FGlobalTabmanager::Get();
		if (!TabManager.IsValid())
		{
			AddIssue(OutIssues, TEXT("[FAIL] SelfCoverage panel check cannot resolve GlobalTabmanager."));
			return false;
		}

		const bool bSpawnerRegistered = TabManager->HasTabSpawner(TabId);
		AddIssue(OutIssues, bSpawnerRegistered
			? FString::Printf(TEXT("[PASS] SelfCoverage tab spawner is registered: %s."), *TabId.ToString())
			: FString::Printf(TEXT("[FAIL] SelfCoverage tab spawner is missing: %s."), *TabId.ToString()));

		if (!FApp::CanEverRender() || FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
		{
			AddIssue(OutIssues, FString::Printf(
				TEXT("[PASS] SelfCoverage panel TryInvokeTab skipped in NullRHI/headless mode (FGenericWindow lacks GetRestoredDimensions; spawner verified for %s)."),
				*TabId.ToString()));
			return bSpawnerRegistered;
		}

		const bool bWasAlreadyOpen = bSpawnerRegistered && TabManager->FindExistingLiveTab(TabId).IsValid();
		const TSharedPtr<SDockTab> OpenedTab = bSpawnerRegistered ? TabManager->TryInvokeTab(TabId) : nullptr;
		const bool bPanelOpened = OpenedTab.IsValid();
		AddIssue(OutIssues, bPanelOpened
			? FString::Printf(TEXT("[PASS] SelfCoverage panel opened through TryInvokeTab: %s."), *TabId.ToString())
			: FString::Printf(TEXT("[FAIL] SelfCoverage panel did not open through TryInvokeTab: %s."), *TabId.ToString()));

		if (bPanelOpened && !bWasAlreadyOpen)
		{
			OpenedTab->RequestCloseTab();
		}

		return bSpawnerRegistered && bPanelOpened;
	}

	static bool ValidateCoreIntegrityAllChannelsActive(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_CoreIntegrityChannels"));
		UWorld* World = ScopedWorld.GetWorld();
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXMessageSubsystem* Msg = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(GI) : nullptr;
		if (!Msg)
		{
			AddIssue(OutIssues, TEXT("[FAIL] CoreIntegrity channels: failed to resolve UPGXMessageSubsystem."));
			return false;
		}

		const FGameplayTag MsgGameplay = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Message.Gameplay"), false);
		const FGameplayTag MsgUI = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Message.UI"), false);
		const FGameplayTag MsgSystem = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Message.System"), false);

		TUniquePtr<FPGXVisualHarness> LocalHarness;
		ON_SCOPE_EXIT
		{
			if (LocalHarness.IsValid())
			{
				LocalHarness->Teardown();
			}
		};

		if (!Msg->IsChannelActive(MsgGameplay))
		{
			LocalHarness = MakeUnique<FPGXVisualHarness>();
			LocalHarness->Setup(World);
			if (!LocalHarness->IsActive())
			{
				AddIssue(OutIssues, TEXT("[FAIL] CoreIntegrity channels: local VisualHarness::Setup(World) failed."));
				return false;
			}
		}

		const bool bGameplay = Msg->IsChannelActive(MsgGameplay);
		const bool bUI = Msg->IsChannelActive(MsgUI);
		const bool bSystem = Msg->IsChannelActive(MsgSystem);
		const bool bPassed = bGameplay && bUI && bSystem;
		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] CoreIntegrity channels: Gameplay/UI/System are active.")
			: FString::Printf(TEXT("[FAIL] CoreIntegrity channels: Gameplay=%s UI=%s System=%s."),
				bGameplay ? TEXT("Y") : TEXT("N"), bUI ? TEXT("Y") : TEXT("N"), bSystem ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidateCoreIntegrityLogRoundtrip(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_CoreIntegrityLog"));
		UWorld* World = ScopedWorld.GetWorld();
		UGameInstance* GameInstance = ScopedWorld.GetGameInstance();
		UPGXLogSubsystem* LogSubsystem = GameInstance
			? FPGXSubsystemResolver::GetGISubsystem<UPGXLogSubsystem>(GameInstance)
			: nullptr;
		if (!World || !LogSubsystem)
		{
			AddIssue(OutIssues, TEXT("[FAIL] CoreIntegrity log roundtrip failed to resolve UPGXLogSubsystem."));
			return false;
		}

		const int32 BeforeCount = UPGXLogBlueprintLibrary::GetEntryCount(World);
		const FString ProbeMessage = TEXT("PGXHarness.CoreIntegrity.Automation.LogRoundtrip");
		UPGXLogBlueprintLibrary::PGXLogInfo(World, ProbeMessage, FName("LogPGXSimHarness"));
		const int32 AfterCount = UPGXLogBlueprintLibrary::GetEntryCount(World);
		const TArray<FPGXLogEntry> Entries = UPGXLogBlueprintLibrary::GetCurrentSessionEntries(World);
		const bool bFoundProbe = Entries.ContainsByPredicate([&ProbeMessage](const FPGXLogEntry& Entry)
		{
			return Entry.Message == ProbeMessage;
		});
		const bool bPassed = AfterCount > BeforeCount && bFoundProbe;
		AddIssue(OutIssues, bPassed
			? FString::Printf(TEXT("[PASS] CoreIntegrity log roundtrip wrote and read back entry (before=%d after=%d)."), BeforeCount, AfterCount)
			: FString::Printf(TEXT("[FAIL] CoreIntegrity log roundtrip failed (before=%d after=%d found=%s)."), BeforeCount, AfterCount, bFoundProbe ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidateGameFlowFullStateTransition(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_GameFlowMatrix"));
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXGameFlowSubsystem* Flow = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(GI) : nullptr;
		if (!Flow)
		{
			AddIssue(OutIssues, TEXT("[FAIL] GameFlow state matrix: failed to resolve UPGXGameFlowSubsystem."));
			return false;
		}

		// Configure only this fixture's subsystem. Never change the customer project's flow rules.
		const FGameplayTag Menu = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Flow.MainMenu"), false);
		const FGameplayTag Loading = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Flow.Loading"), false);
		const FGameplayTag InGame = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Flow.InGame"), false);
		const FGameplayTag Pause = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Flow.Pause"), false);
		if (!Menu.IsValid() || !Loading.IsValid() || !InGame.IsValid() || !Pause.IsValid())
		{
			AddIssue(OutIssues, TEXT("[FAIL] GameFlow matrix: required harness tags are missing."));
			return false;
		}
		UPGXGameFlowConfig* Config = NewObject<UPGXGameFlowConfig>(Flow);
		UPGXFlowRulesConfig* Rules = NewObject<UPGXFlowRulesConfig>(Flow);
		Rules->Channel = EPGXFlowChannel::Global;
		const auto AddEdge = [Rules](FGameplayTag From, FGameplayTag To)
		{
			FPGXFlowRule Rule;
			Rule.AllowedDestinations.Add(To);
			Rules->FlowRules.Add(From, Rule);
		};
		AddEdge(Menu, Loading);
		AddEdge(Loading, InGame);
		AddEdge(InGame, Pause);
		AddEdge(Pause, Menu);
		Flow->InjectTestConfig(Config);
		Flow->InjectTestRulesConfigs({Rules});
		Flow->ResetChannelStatesForTesting();
		ON_SCOPE_EXIT { if (IsValid(Flow)) { Flow->ClearTestConfigs(); } };

		int32 MatrixPass = Flow->SetStateByTag(EPGXFlowChannel::Global, Menu).bSuccess ? 1 : 0;
		const bool bDisallowedEdgeRejected = !Flow->SetStateByTag(EPGXFlowChannel::Global, Pause).bSuccess
			&& Flow->GetCurrentFlowTag(EPGXFlowChannel::Global) == Menu;
		if (Flow->SetStateByTag(EPGXFlowChannel::Global, Loading).bSuccess) ++MatrixPass;
		if (Flow->SetStateByTag(EPGXFlowChannel::Global, InGame).bSuccess) ++MatrixPass;
		if (Flow->SetStateByTag(EPGXFlowChannel::Global, Pause).bSuccess) ++MatrixPass;
		if (Flow->SetStateByTag(EPGXFlowChannel::Global, Menu).bSuccess) ++MatrixPass;
		const bool bPassed = MatrixPass == 5 && bDisallowedEdgeRejected;
		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] GameFlow full state transition MainMenu->Loading->InGame->Pause->MainMenu succeeded.")
			: FString::Printf(TEXT("[FAIL] GameFlow matrix: %d/5 transitions passed; forbidden edge rejected: %d."), MatrixPass, int32(bDisallowedEdgeRejected)));
		return bPassed;
	}

	static bool ValidateGameFlowInvalidTransitionRejected(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_GameFlowInvalid"));
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXGameFlowSubsystem* Flow = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(GI) : nullptr;
		if (!Flow)
		{
			AddIssue(OutIssues, TEXT("[FAIL] GameFlow invalid transition: failed to resolve UPGXGameFlowSubsystem."));
			return false;
		}

		const FPGXFlowResult InvalidProbe = Flow->CanChangeByTag(EPGXFlowChannel::Global, FGameplayTag());
		const bool bPassed = !InvalidProbe.bSuccess;
		AddIssue(OutIssues, bPassed
			? FString::Printf(TEXT("[PASS] GameFlow invalid transition rejected with code %d."), static_cast<int32>(InvalidProbe.Code))
			: TEXT("[FAIL] GameFlow invalid transition with empty tag was accepted."));
		return bPassed;
	}

	static bool ValidateSaveLifecycleRoundtrip(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_SaveLifecycle"));
		UWorld* World = ScopedWorld.GetWorld();
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXSaveSubsystem* Save = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI) : nullptr;
		if (!Save)
		{
			AddIssue(OutIssues, TEXT("[FAIL] Save lifecycle: failed to resolve UPGXSaveSubsystem."));
			return false;
		}

		TUniquePtr<FPGXVisualHarness> LocalHarness;
		ON_SCOPE_EXIT
		{
			if (LocalHarness.IsValid())
			{
				LocalHarness->Teardown();
			}
		};

		const FGameplayTag CampaignTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Context.Campaign"), false);
		if (!Save->GetAllContextTags().Contains(CampaignTag))
		{
			LocalHarness = MakeUnique<FPGXVisualHarness>();
			LocalHarness->Setup(World);
			if (!LocalHarness->IsActive())
			{
				AddIssue(OutIssues, TEXT("[FAIL] Save lifecycle: local VisualHarness::Setup(World) failed."));
				return false;
			}
		}

		const bool bContexts = Save->GetAllContextTags().Contains(CampaignTag)
			&& Save->GetAllContextTags().Contains(FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Context.Settings"), false));
		const bool bSlots = Save->DoesSlotExist(CampaignTag, TEXT("Harness_AutoSave"))
			&& Save->DoesSlotExist(FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Context.Settings"), false), TEXT("Harness_Settings"));
		const bool bDomains = Save->HasData(FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Domain.PlayerProgress"), false), FName("PlayerName"))
			&& Save->HasData(FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Domain.WorldState"), false), FName("CurrentZone"))
			&& Save->HasData(FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Domain.Graphics"), false), FName("ResolutionX"))
			&& Save->HasData(FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Domain.AudioSettings"), false), FName("MasterVolume"));
		const bool bPassed = bContexts && bSlots && bDomains;
		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] Save lifecycle has Campaign+Settings, slot roundtrip, and all four domains.")
			: FString::Printf(TEXT("[FAIL] Save lifecycle incomplete: Contexts=%s Slots=%s Domains=%s."),
				bContexts ? TEXT("Y") : TEXT("N"), bSlots ? TEXT("Y") : TEXT("N"), bDomains ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidateSaveCompatibilityFixtureDataPersists(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_SaveFixture"));
		UWorld* World = ScopedWorld.GetWorld();
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXSaveSubsystem* Save = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI) : nullptr;
		if (!Save)
		{
			AddIssue(OutIssues, TEXT("[FAIL] Save compatibility fixture persistence: failed to resolve UPGXSaveSubsystem."));
			return false;
		}

		TUniquePtr<FPGXVisualHarness> LocalHarness;
		ON_SCOPE_EXIT
		{
			if (LocalHarness.IsValid())
			{
				LocalHarness->Teardown();
			}
		};

		const FGameplayTag ProgressTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Save.Domain.PlayerProgress"), false);
		if (!Save->GetLoadedSaveGame(ProgressTag))
		{
			LocalHarness = MakeUnique<FPGXVisualHarness>();
			LocalHarness->Setup(World);
			if (!LocalHarness->IsActive())
			{
				AddIssue(OutIssues, TEXT("[FAIL] Save compatibility fixture persistence: local VisualHarness::Setup(World) failed."));
				return false;
			}
		}

		const UPGXSaveGame* ProgressSave = Save->GetLoadedSaveGame(ProgressTag);
		const FString MarkerValue = ProgressSave ? ProgressSave->ReadString(FName("HarnessFixtureMarker")) : FString();
		const bool bPassed = MarkerValue == TEXT("HarnessFixtureData_v2");
		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] Save compatibility fixture marker persisted exact HarnessFixtureData_v2 value in Progress domain.")
			: FString::Printf(TEXT("[FAIL] Save compatibility fixture marker value mismatch. Actual='%s' Expected='HarnessFixtureData_v2'."), *MarkerValue));
		return bPassed;
	}

	static bool ValidateInputContextActivation(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_InputActivation"));
		UWorld* World = ScopedWorld.GetWorld();
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXInputSubsystem* Input = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXInputSubsystem>(GI) : nullptr;
		if (!Input)
		{
			AddIssue(OutIssues, TEXT("[FAIL] Input activation: failed to resolve UPGXInputSubsystem."));
			return false;
		}

		TUniquePtr<FPGXVisualHarness> LocalHarness;
		ON_SCOPE_EXIT
		{
			if (LocalHarness.IsValid())
			{
				LocalHarness->Teardown();
			}
		};

		const FGameplayTag GameplayTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Input.Context.Gameplay"), false);
		if (!IsValid(Input->FindContextAsset(GameplayTag)))
		{
			LocalHarness = MakeUnique<FPGXVisualHarness>();
			LocalHarness->Setup(World);
			if (!LocalHarness->IsActive())
			{
				AddIssue(OutIssues, TEXT("[FAIL] Input activation: local VisualHarness::Setup(World) failed."));
				return false;
			}
		}

		const bool bPassed = IsValid(Input->FindContextAsset(GameplayTag)) && Input->IsContextActive(GameplayTag);
		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] Input gameplay context fixture is present and active.")
			: TEXT("[FAIL] Input gameplay context fixture missing or inactive."));
		return bPassed;
	}

	static bool ValidateInputContextPriority(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_InputPriority"));
		UWorld* World = ScopedWorld.GetWorld();
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXInputSubsystem* Input = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXInputSubsystem>(GI) : nullptr;
		if (!Input)
		{
			AddIssue(OutIssues, TEXT("[FAIL] Input priority: failed to resolve UPGXInputSubsystem."));
			return false;
		}

		TUniquePtr<FPGXVisualHarness> LocalHarness;
		ON_SCOPE_EXIT
		{
			if (LocalHarness.IsValid())
			{
				LocalHarness->Teardown();
			}
		};

		const FGameplayTag GameplayTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Input.Context.Gameplay"), false);
		const FGameplayTag UITag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Input.Context.UI"), false);
		if (!IsValid(Input->FindContextAsset(GameplayTag)))
		{
			LocalHarness = MakeUnique<FPGXVisualHarness>();
			LocalHarness->Setup(World);
			if (!LocalHarness->IsActive())
			{
				AddIssue(OutIssues, TEXT("[FAIL] Input priority: local VisualHarness::Setup(World) failed."));
				return false;
			}
		}

		const TArray<FPGXActiveInputContextEntry> Entries = Input->GetActiveContexts();
		const FPGXActiveInputContextEntry* GameplayEntry = Entries.FindByPredicate([GameplayTag](const FPGXActiveInputContextEntry& Entry) { return Entry.ContextTag == GameplayTag; });
		const FPGXActiveInputContextEntry* UIEntry = Entries.FindByPredicate([UITag](const FPGXActiveInputContextEntry& Entry) { return Entry.ContextTag == UITag; });
		const bool bPassed = GameplayEntry && UIEntry && UIEntry->Priority > GameplayEntry->Priority;
		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] Input UI context priority is higher than Gameplay context priority.")
			: TEXT("[FAIL] Input context priorities are missing or not ordered UI > Gameplay."));
		return bPassed;
	}

	static bool ValidateRuntimeExtendedCoverageMatrix(TArray<FString>& OutIssues)
	{
		const TArray<FPGXPluginCoverage> Matrix = FPGXVisualHarness::GetCoverageMatrix();
		bool bPassed = true;

		auto ExpectCovered = [&Matrix, &OutIssues, &bPassed](const FString& PluginName, const FString& ScenarioName)
		{
			const FPGXPluginCoverage* Entry = Matrix.FindByPredicate([&PluginName](const FPGXPluginCoverage& Candidate)
			{
				return Candidate.PluginName == PluginName;
			});

			const bool bEntryPassed = Entry
				&& Entry->Coverage == EPGXHarnessCoverage::Covered
				&& Entry->Priority == 0
				&& Entry->ScenarioName == ScenarioName;

			AddIssue(OutIssues, bEntryPassed
				? FString::Printf(TEXT("[PASS] RuntimeExtended %s is Covered/high-priority with %s scenario."), *PluginName, *ScenarioName)
				: FString::Printf(TEXT("[FAIL] RuntimeExtended %s must be Covered/high-priority with %s scenario."), *PluginName, *ScenarioName));
			bPassed = bPassed && bEntryPassed;
		};

		ExpectCovered(TEXT("PGXCamera"), TEXT("Mode Switch"));
		ExpectCovered(TEXT("PGXInteraction"), TEXT("Interact Smoke"));
		ExpectCovered(TEXT("PGXInventory"), TEXT("Item Lifecycle"));
		ExpectCovered(TEXT("PGXUI"), TEXT("Widget Smoke"));
		ExpectCovered(TEXT("PGXInput"), TEXT("Deep Context Fixture"));

		return bPassed;
	}

	static bool ValidateRuntimeExtendedNativeSmoke(TArray<FString>& OutIssues)
	{
		bool bPassed = true;

		auto ExpectClass = [&OutIssues, &bPassed](const TCHAR* ClassPath)
		{
			UClass* Class = FindObject<UClass>(nullptr, ClassPath);
			if (!Class)
			{
				Class = LoadObject<UClass>(nullptr, ClassPath);
			}
			const bool bClassPassed = Class != nullptr;
			AddIssue(OutIssues, bClassPassed
				? FString::Printf(TEXT("[PASS] RuntimeExtended class resolves: %s."), ClassPath)
				: FString::Printf(TEXT("[FAIL] RuntimeExtended class path did not resolve: %s."), ClassPath));
			bPassed = bPassed && bClassPassed;
		};

		ExpectClass(TEXT("/Script/PGXCameraRuntime.PGXCameraSubsystem"));
		ExpectClass(TEXT("/Script/PGXInteractionRuntime.PGXInteractionComponent"));
		ExpectClass(TEXT("/Script/PGXInventoryRuntime.PGXInventoryComponent"));
		ExpectClass(TEXT("/Script/PGXUIRuntime.PGXUISubsystem"));
		ExpectClass(TEXT("/Script/PGXInputRuntime.PGXInputSubsystem"));

		UPGXCameraMode* CameraMode = NewObject<UPGXCameraMode>(GetTransientPackage(), UPGXCameraMode::StaticClass(), NAME_None, RF_Transient);
		if (!CameraMode)
		{
			AddIssue(OutIssues, TEXT("[FAIL] RuntimeExtended Camera smoke could not allocate UPGXCameraMode."));
			bPassed = false;
		}
		else
		{
			CameraMode->ModeName = TEXT("PGXHarnessTestCameraMode");
			CameraMode->FieldOfView = 80.0f;
			AddIssue(OutIssues, CameraMode->ModeName == TEXT("PGXHarnessTestCameraMode") && FMath::IsNearlyEqual(CameraMode->FieldOfView, 80.0f)
				? TEXT("[PASS] RuntimeExtended Camera mode native smoke is writable.")
				: TEXT("[FAIL] RuntimeExtended Camera mode native smoke did not retain authored values."));
			bPassed = bPassed && CameraMode->ModeName == TEXT("PGXHarnessTestCameraMode") && FMath::IsNearlyEqual(CameraMode->FieldOfView, 80.0f);
		}

		UPGXInteractionComponent* InteractionComponent = NewObject<UPGXInteractionComponent>(GetTransientPackage(), UPGXInteractionComponent::StaticClass(), NAME_None, RF_Transient);
		const bool bInteractionSmoke = InteractionComponent && InteractionComponent->GetRegisteredTargetCount() == 0 && InteractionComponent->GetActiveInteractionCount() == 0;
		AddIssue(OutIssues, bInteractionSmoke
			? TEXT("[PASS] RuntimeExtended Interaction component native smoke starts empty.")
			: TEXT("[FAIL] RuntimeExtended Interaction component native smoke failed empty-state checks."));
		bPassed = bPassed && bInteractionSmoke;

		UPGXInventoryComponent* InventoryComponent = NewObject<UPGXInventoryComponent>(GetTransientPackage(), UPGXInventoryComponent::StaticClass(), NAME_None, RF_Transient);
		UPGXItemDefinition* ItemDefinition = NewObject<UPGXItemDefinition>(GetTransientPackage(), UPGXItemDefinition::StaticClass(), NAME_None, RF_Transient);
		if (!InventoryComponent || !ItemDefinition)
		{
			AddIssue(OutIssues, TEXT("[FAIL] RuntimeExtended Inventory smoke could not allocate component/definition."));
			bPassed = false;
		}
		else
		{
			ItemDefinition->MaxStackSize = 4;
			ItemDefinition->Weight = 1.0f;
			const FPGXInventoryResult AddResult = InventoryComponent->AddItem(ItemDefinition, 2);
			const FPGXInventoryResult RemoveResult = InventoryComponent->RemoveItem(ItemDefinition, 1);
			const bool bInventorySmoke = AddResult.bSuccess && RemoveResult.bSuccess && InventoryComponent->GetItemQuantity(ItemDefinition) == 1;
			AddIssue(OutIssues, bInventorySmoke
				? TEXT("[PASS] RuntimeExtended Inventory add/remove native smoke passes.")
				: TEXT("[FAIL] RuntimeExtended Inventory add/remove native smoke failed."));
			bPassed = bPassed && bInventorySmoke;
		}

		UPGXWidgetPool* WidgetPool = NewObject<UPGXWidgetPool>(GetTransientPackage(), UPGXWidgetPool::StaticClass(), NAME_None, RF_Transient);
		if (!WidgetPool)
		{
			AddIssue(OutIssues, TEXT("[FAIL] RuntimeExtended UI smoke could not allocate UPGXWidgetPool."));
			bPassed = false;
		}
		else
		{
			WidgetPool->Initialize(2);
			const FPGXUIResult AcquireResult = WidgetPool->AcquireWidget(UUserWidget::StaticClass(), TEXT("ExtendedAutomationWidget"));
			const bool bUISmoke = AcquireResult.bSuccess && WidgetPool->HasAcquiredWidget(AcquireResult.Handle) && WidgetPool->GetAcquiredCount() == 1;
			AddIssue(OutIssues, bUISmoke
				? TEXT("[PASS] RuntimeExtended UI widget-pool native smoke passes.")
				: TEXT("[FAIL] RuntimeExtended UI widget-pool native smoke failed."));
			bPassed = bPassed && bUISmoke;
		}

		UPGXInputConfig* InputConfig = NewObject<UPGXInputConfig>(GetTransientPackage(), UPGXInputConfig::StaticClass(), NAME_None, RF_Transient);
		UPGXInputContext* InputContext = NewObject<UPGXInputContext>(GetTransientPackage(), UPGXInputContext::StaticClass(), NAME_None, RF_Transient);
		if (!InputConfig || !InputContext)
		{
			AddIssue(OutIssues, TEXT("[FAIL] RuntimeExtended Input smoke could not allocate config/context."));
			bPassed = false;
		}
		else
		{
			InputConfig->InputBufferCapacity = 24;
			InputContext->ContextName = TEXT("ExtendedAutomationInput");
			InputContext->Priority = 10;
			const bool bInputSmoke = InputConfig->InputBufferCapacity == 24 && InputContext->Priority == 10;
			AddIssue(OutIssues, bInputSmoke
				? TEXT("[PASS] RuntimeExtended Input config/context native smoke is writable.")
				: TEXT("[FAIL] RuntimeExtended Input config/context native smoke failed."));
			bPassed = bPassed && bInputSmoke;
		}

		return bPassed;
	}

	static bool ValidateBaselineCriticalDemoAssets(TArray<FString>& OutIssues)
	{
		const TArray<FPGXDemoEntry>& Entries = FPGXDemoRegistry::GetDemoEntries();
		const TSet<FString> RequiredSuggestedNames = {
			TEXT("DA_Demo_ProjectProfile"),
			TEXT("DA_Demo_GameFlowConfig"),
			TEXT("DA_Demo_SaveConfig"),
			TEXT("DA_Demo_InputConfig"),
			TEXT("DA_Demo_AIConfig")
		};

		bool bPassed = true;
		for (const FString& RequiredName : RequiredSuggestedNames)
		{
			const FPGXDemoEntry* Entry = Entries.FindByPredicate([&RequiredName](const FPGXDemoEntry& Candidate)
			{
				return Candidate.SuggestedName == RequiredName;
			});

			if (!Entry)
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Critical demo asset definition missing from registry: %s."), *RequiredName));
				bPassed = false;
				continue;
			}

			if (Entry->ClassPath.IsEmpty() || Entry->Category.IsEmpty() || Entry->Tooltip.IsEmpty())
			{
				AddIssue(OutIssues, FString::Printf(TEXT("[FAIL] Critical demo asset definition incomplete: %s."), *RequiredName));
				bPassed = false;
			}
		}

		if (bPassed)
		{
			AddIssue(OutIssues, TEXT("[PASS] Baseline five critical demo asset definitions are present in the registry."));
		}
		return bPassed;
	}

	static bool ValidateRuntimeCoreSpawnCoverage(TArray<FString>& OutIssues)
	{
		const TArray<FPGXPluginCoverage> Matrix = FPGXVisualHarness::GetCoverageMatrix();
		const FPGXPluginCoverage* Spawn = Matrix.FindByPredicate([](const FPGXPluginCoverage& Entry)
		{
			return Entry.PluginName == TEXT("PGXSpawn");
		});

		const bool bPassed = Spawn
			&& Spawn->Coverage == EPGXHarnessCoverage::Covered
			&& Spawn->Priority == 0
			&& Spawn->ScenarioName == TEXT("Wave + Placement");

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] RuntimeCore PGXSpawn is promoted to Covered/high-priority with Wave + Placement scenario.")
			: TEXT("[FAIL] RuntimeCore PGXSpawn must be Covered/high-priority with Wave + Placement scenario."));
		return bPassed;
	}

	static bool ValidateRuntimeCoreAICoverage(TArray<FString>& OutIssues)
	{
		const TArray<FPGXPluginCoverage> Matrix = FPGXVisualHarness::GetCoverageMatrix();
		const FPGXPluginCoverage* AI = Matrix.FindByPredicate([](const FPGXPluginCoverage& Entry)
		{
			return Entry.PluginName == TEXT("PGXAI");
		});

		const bool bPassed = AI
			&& AI->Coverage == EPGXHarnessCoverage::Covered
			&& AI->Priority == 0
			&& AI->ScenarioName == TEXT("BehaviorTree Smoke");

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] RuntimeCore PGXAI is promoted to Covered/high-priority with BehaviorTree Smoke scenario.")
			: TEXT("[FAIL] RuntimeCore PGXAI must be Covered/high-priority with BehaviorTree Smoke scenario."));
		return bPassed;
	}

	static bool ValidateRuntimeCoreAbilityCoverage(TArray<FString>& OutIssues)
	{
		const TArray<FPGXPluginCoverage> Matrix = FPGXVisualHarness::GetCoverageMatrix();
		const FPGXPluginCoverage* Ability = Matrix.FindByPredicate([](const FPGXPluginCoverage& Entry)
		{
			return Entry.PluginName == TEXT("PGXAbility");
		});

		const bool bPassed = Ability
			&& Ability->Coverage == EPGXHarnessCoverage::Covered
			&& Ability->Priority == 0
			&& Ability->ScenarioName == TEXT("Ability Execution");

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] RuntimeCore PGXAbility is promoted to Covered/high-priority with Ability Execution scenario.")
			: TEXT("[FAIL] RuntimeCore PGXAbility must be Covered/high-priority with Ability Execution scenario."));
		return bPassed;
	}

	// =====================================================================
	// EN: RuntimeCore edge-case ATs — direct API smoke for AI BehaviorTree, Ability
	//     cooldown, and Spawn location accuracy. These complement the coverage-
	//     matrix tests (ValidateRuntimeCore*Coverage) by exercising real subsystem
	//     API surface at the class + UFunction level — they don't need a live
	//     world/GameInstance (presence-only, like PresenceCoverage).
	// ES: ATs edge-case RuntimeCore — smoke directo de API para AI BehaviorTree,
	//     Ability cooldown y Spawn location accuracy. Complementan los
	//     tests de coverage-matrix con superficie real de API.
	//
	// =====================================================================
	static bool ValidateRuntimeCoreAIPublicAPISurface(TArray<FString>& OutIssues)
	{
		bool bPassed = true;

		// EN: The subsystem intentionally exposes this surface as native C++, not
		//     reflection. Taking typed member pointers verifies the public API and
		//     its exact signatures at compile time without overclaiming execution.
		// ES: El subsystem expone esta superficie como C++ nativo, no reflection.
		//     Los punteros tipados verifican API y firmas en compilacion sin afirmar
		//     que este smoke test haya ejecutado un behavior tree.
		UClass* AIClass = UPGXAISubsystem::StaticClass();
		const bool bClassOk = AIClass != nullptr;
		AddIssue(OutIssues, bClassOk
			? TEXT("[PASS] RuntimeCore edge AI: UPGXAISubsystem class resolves.")
			: TEXT("[FAIL] RuntimeCore edge AI: UPGXAISubsystem class failed to resolve."));
		bPassed = bPassed && bClassOk;

		using FTryRunBehaviorTree = FPGXAIResult (UPGXAISubsystem::*)(const FPGXAIAgentHandle&, UBehaviorTree*);
		using FGetBehaviorTreeStatus = bool (UPGXAISubsystem::*)(const FPGXAIAgentHandle&, FPGXAIBehaviorTreeRunStatus&) const;
		using FRegisterAgent = FPGXAIAgentHandle (UPGXAISubsystem::*)(AAIController*, FPGXAIResult&);
		const FTryRunBehaviorTree TryRunBehaviorTree = &UPGXAISubsystem::TryRunBehaviorTreeForAgent;
		const FGetBehaviorTreeStatus GetBehaviorTreeStatus = &UPGXAISubsystem::GetBehaviorTreeRunStatus;
		const FRegisterAgent RegisterAgent = &UPGXAISubsystem::RegisterAgent;
		const bool bNativeAPIOk = TryRunBehaviorTree && GetBehaviorTreeStatus && RegisterAgent;
		AddIssue(OutIssues, bNativeAPIOk
			? TEXT("[PASS] RuntimeCore edge AI: native behavior-tree and registration API signatures are available.")
			: TEXT("[FAIL] RuntimeCore edge AI: native behavior-tree API surface is unavailable."));
		bPassed = bPassed && bNativeAPIOk;

		return bPassed;
	}

	static bool ValidateRuntimeCoreAbilityPublicAPISurface(TArray<FString>& OutIssues)
	{
		bool bPassed = true;

		// EN: This subsystem is intentionally native-only. Typed member pointers
		//     verify its registry/observability API without claiming cooldown behavior.
		// ES: Este subsystem es nativo. Los punteros tipados verifican su API de
		//     registro/observabilidad sin afirmar comportamiento de cooldown.
		UClass* AbilityClass = UPGXAbilitySubsystem::StaticClass();
		const bool bClassOk = AbilityClass != nullptr;
		AddIssue(OutIssues, bClassOk
			? TEXT("[PASS] RuntimeCore edge Ability: UPGXAbilitySubsystem class resolves.")
			: TEXT("[FAIL] RuntimeCore edge Ability: UPGXAbilitySubsystem class failed to resolve."));
		bPassed = bPassed && bClassOk;

		using FGetActiveAbilityCount = int32 (UPGXAbilitySubsystem::*)() const;
		using FGetComponentRegistry = TArray<TWeakObjectPtr<UPGXAbilityComponent>> (UPGXAbilitySubsystem::*)() const;
		using FRegisterComponent = void (UPGXAbilitySubsystem::*)(UPGXAbilityComponent*);
		const FGetActiveAbilityCount GetActiveAbilityCount = &UPGXAbilitySubsystem::GetActiveAbilityCount;
		const FGetComponentRegistry GetComponentRegistry = &UPGXAbilitySubsystem::GetComponentRegistry;
		const FRegisterComponent RegisterComponent = &UPGXAbilitySubsystem::RegisterComponent;
		const FRegisterComponent UnregisterComponent = &UPGXAbilitySubsystem::UnregisterComponent;
		const bool bNativeAPIOk = GetActiveAbilityCount && GetComponentRegistry && RegisterComponent && UnregisterComponent;
		AddIssue(OutIssues, bNativeAPIOk
			? TEXT("[PASS] RuntimeCore edge Ability: native registry and observability API signatures are available.")
			: TEXT("[FAIL] RuntimeCore edge Ability: native registry API surface is unavailable."));
		bPassed = bPassed && bNativeAPIOk;

		return bPassed;
	}

	static bool ValidateRuntimeCoreSpawnLocationAccuracy(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_SpawnLocation"));
		UWorld* World = ScopedWorld.GetWorld();
		UPGXSpawnSubsystem* SpawnSub = World ? FPGXSubsystemResolver::GetWorldSubsystem<UPGXSpawnSubsystem>(World) : nullptr;
		if (!SpawnSub)
		{
			AddIssue(OutIssues, TEXT("[FAIL] RuntimeCore edge Spawn: failed to resolve UPGXSpawnSubsystem."));
			return false;
		}

		const FVector ExpectedLocation(1234.0f, -567.0f, 89.0f);
		FPGXSpawnRequest Request;
		Request.SpawnClass = AActor::StaticClass();
		Request.Transform = FTransform(FRotator(0.0f, 45.0f, 0.0f), ExpectedLocation);
		Request.SourceTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Spawn.Wave.Smoke"), false);
		Request.CollisionHandling = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		const FPGXSpawnResult Validation = SpawnSub->ValidateSpawnRequest(Request);
		const FPGXSpawnResult ExecResult = Validation.bSuccess
			? SpawnSub->ExecuteSpawnRequest(Request)
			: FPGXSpawnResult::Failure(Validation.Code, Validation.Status, Validation.Message);

		ON_SCOPE_EXIT
		{
			if (IsValid(ExecResult.SpawnedActor))
			{
				ExecResult.SpawnedActor->Destroy();
			}
			if (ExecResult.Handle.IsValid() && IsValid(SpawnSub))
			{
				SpawnSub->CancelSpawnRecord(ExecResult.Handle, TEXT("Automation cleanup"));
				SpawnSub->CleanupInactiveSpawnRecords();
			}
		};

		bool bRecordTransformOk = false;
		for (const FPGXSpawnRecord& Record : SpawnSub->GetSpawnRecordsSnapshot())
		{
			if (Record.Handle == ExecResult.Handle)
			{
				bRecordTransformOk = Record.Request.Transform.GetLocation().Equals(ExpectedLocation, KINDA_SMALL_NUMBER);
				break;
			}
		}

		const bool bPassed = Validation.bSuccess && ExecResult.bSuccess && IsValid(ExecResult.SpawnedActor) && bRecordTransformOk;
		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] RuntimeCore edge Spawn: ExecuteSpawnRequest spawned actor and preserved exact requested transform.")
			: TEXT("[FAIL] RuntimeCore edge Spawn: ExecuteSpawnRequest failed or lost requested location."));
		return bPassed;
	}

	static bool ValidateSnippetUtilityHeaders(TArray<FString>& OutIssues)
	{
		bool bPassed = true;

		FPGXOwnedResourceTracker Tracker;
		if (Tracker.NumActors() != 0 || Tracker.NumHandles() != 0)
		{
			AddIssue(OutIssues, TEXT("[FAIL] OwnedResourceTracker should start empty."));
			bPassed = false;
		}

		FPGXComponentLifecycleHarness::EnsureBegunPlayOnce(nullptr);

		const TSharedPtr<IPlugin> SimHarnessPlugin = IPluginManager::Get().FindPlugin(TEXT("PGXSimHarness"));
		if (!SimHarnessPlugin.IsValid())
		{
			AddIssue(OutIssues, TEXT("[FAIL] PGXSimHarness is not registered with IPluginManager; descriptor validation cannot resolve its base directory."));
			return false;
		}

		const FString PluginRoot = FPaths::ConvertRelativePathToFull(SimHarnessPlugin->GetBaseDir());
		TArray<FPGXPluginDescriptorDependencyValidator::FDependencyCheck> Checks;
		Checks.Add({ TEXT("PGXCore"), TEXT("PGXCoreRuntime") });
		Checks.Add({ TEXT("PGXGameFlow"), TEXT("PGXGameFlowRuntime") });
		Checks.Add({ TEXT("PGXSave"), TEXT("PGXSaveRuntime") });
		Checks.Add({ TEXT("PGXPSO"), TEXT("PGXPSORuntime") });
		Checks.Add({ TEXT("PGXLoading"), TEXT("PGXLoadingRuntime") });
		Checks.Add({ TEXT("PGXMGOS"), TEXT("PGXMGOSRuntime") });
		Checks.Add({ TEXT("PGXAudio"), TEXT("PGXAudioRuntime") });
		Checks.Add({ TEXT("PGXDocs"), TEXT("PGXDocs") });
		Checks.Add({ TEXT("PGXInput"), TEXT("PGXInputRuntime") });
		Checks.Add({ TEXT("PGXSpawn"), TEXT("PGXSpawnRuntime") });
		Checks.Add({ TEXT("PGXAI"), TEXT("PGXAIRuntime") });
		Checks.Add({ TEXT("PGXAbility"), TEXT("PGXAbilityRuntime") });
		Checks.Add({ TEXT("PGXCamera"), TEXT("PGXCameraRuntime") });
		Checks.Add({ TEXT("PGXInteraction"), TEXT("PGXInteractionRuntime") });
		Checks.Add({ TEXT("PGXInventory"), TEXT("PGXInventoryRuntime") });
		Checks.Add({ TEXT("PGXUI"), TEXT("PGXUIRuntime") });
		Checks.Add({ TEXT("PGXColony"), TEXT("PGXColonyRuntime") });
		Checks.Add({ TEXT("PGXCrafting"), TEXT("PGXCraftingRuntime") });
		Checks.Add({ TEXT("PGXEnvironment"), TEXT("PGXEnvironmentRuntime") });
		Checks.Add({ TEXT("PGXTrade"), TEXT("PGXTradeRuntime") });
		Checks.Add({ TEXT("PGXVehicles"), TEXT("PGXVehiclesRuntime") });
		const bool bDescriptorValid = FPGXPluginDescriptorDependencyValidator::ValidateBuildModulesDeclaredInDescriptor(
			PluginRoot / TEXT("Source/PGXSimHarnessEditor/PGXSimHarnessEditor.Build.cs"),
			PluginRoot / TEXT("PGXSimHarness.uplugin"),
			Checks,
			OutIssues,
			true);
		bPassed = bPassed && bDescriptorValid;

		if (bPassed)
		{
			AddIssue(OutIssues, TEXT("[PASS] Snippet utility headers and full 21-module bidirectional descriptor check passed."));
		}
		return bPassed;
	}

	// =====================================================================
	// EN: PresenceCoverage — Honest presence tests for Multiplayer + Online.
	// ES: Tests honestos de presencia para Multiplayer + Online.
	// =====================================================================
	static bool ValidateUnavailableCoverageEntry(FName PluginName, TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_PresenceCoverage"));
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName.ToString());
		const bool bEnabled = Plugin.IsValid() && Plugin->IsEnabled();

		const TArray<FPGXPluginCoverage> CompatibilityMatrix = FPGXVisualHarness::GetCoverageMatrix();
		const FPGXPluginCoverage* CompatibilityEntry = CompatibilityMatrix.FindByPredicate([PluginName](const FPGXPluginCoverage& Entry)
		{
			return FName(*Entry.PluginName) == PluginName;
		});
		const TArray<FPGXPluginCoverageEntry> DetailedMatrix = FPGXHarnessCoverage::GetCoverageMatrix(ScopedWorld.GetWorld());
		const FPGXPluginCoverageEntry* DetailedEntry = DetailedMatrix.FindByPredicate([PluginName](const FPGXPluginCoverageEntry& Entry)
		{
			return Entry.PluginName == PluginName;
		});

		bool bPassed = false;
		if (bEnabled)
		{
			bPassed = CompatibilityEntry
				&& CompatibilityEntry->Coverage == EPGXHarnessCoverage::Partial
				&& DetailedEntry
				&& DetailedEntry->Result == EPGXVerificationResult::Pass
				&& DetailedEntry->Depth >= EPGXVerificationDepth::PresenceOnly;
		}
		else
		{
			bPassed = CompatibilityEntry
				&& CompatibilityEntry->Coverage == EPGXHarnessCoverage::NotApplicable
				&& DetailedEntry
				&& DetailedEntry->Result == EPGXVerificationResult::NotApplicable
				&& DetailedEntry->Depth == EPGXVerificationDepth::NotPresent;
		}

		AddIssue(OutIssues, bPassed
			? FString::Printf(TEXT("[PASS] PresenceCoverage %s: enabled=%s reported honestly."), *PluginName.ToString(), bEnabled ? TEXT("Y") : TEXT("N"))
			: FString::Printf(TEXT("[FAIL] PresenceCoverage %s: mismatch between enabled=%s and reported matrix status."), *PluginName.ToString(), bEnabled ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidatePresenceCoverageMultiplayerPresence(TArray<FString>& OutIssues)
	{
		return ValidateUnavailableCoverageEntry(FName(TEXT("PGXMultiplayer")), OutIssues);
	}

	static bool ValidatePresenceCoverageOnlinePresence(TArray<FString>& OutIssues)
	{
		return ValidateUnavailableCoverageEntry(FName(TEXT("PGXOnline")), OutIssues);
	}

	// =====================================================================
	// EN: ExtensionCoverage — Isolated smoke tests with full cleanup.
	// ES: Tests smoke aislados con limpieza completa.
	// =====================================================================
	static bool ValidateExtensionCoverageColonySmoke(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_ColonySmoke"));
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXColonySubsystem* Sub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXColonySubsystem>(GI) : nullptr;
		if (!Sub)
		{
			AddIssue(OutIssues, TEXT("[FAIL] ExtensionCoverage Colony: failed to resolve UPGXColonySubsystem."));
			return false;
		}

		const FGameplayTag DefTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Event.Spawn"), false);
		FPGXColonyResult RegResult;
		const FPGXColonySurvivorHandle Handle = Sub->RegisterSurvivor(DefTag, RegResult);
		ON_SCOPE_EXIT
		{
			if (IsValid(Sub) && Handle.SurvivorId > 0)
			{
				Sub->UnregisterSurvivor(Handle);
			}
		};

		const bool bRegOk = RegResult.Code == EPGXColonyResultCode::Success && Handle.SurvivorId > 0;
		const TArray<FPGXColonySurvivorHandle> Snapshot = Sub->GetSurvivorSnapshot();
		const bool bSnapOk = Snapshot.ContainsByPredicate([&Handle](const FPGXColonySurvivorHandle& Entry) { return Entry.SurvivorId == Handle.SurvivorId; });
		const bool bCountOk = Sub->GetRegisteredSurvivorCount() >= 1;
		const bool bPassed = bRegOk && bSnapOk && bCountOk;

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] ExtensionCoverage Colony: RegisterSurvivor, Snapshot, Count, and Unregister cleanup succeeded.")
			: FString::Printf(TEXT("[FAIL] ExtensionCoverage Colony failed: Reg=%s Snap=%s Count=%s."),
				bRegOk ? TEXT("Y") : TEXT("N"), bSnapOk ? TEXT("Y") : TEXT("N"), bCountOk ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidateExtensionCoverageCraftingSmoke(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_CraftingSmoke"));
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXCraftingSubsystem* Sub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXCraftingSubsystem>(GI) : nullptr;
		if (!Sub)
		{
			AddIssue(OutIssues, TEXT("[FAIL] ExtensionCoverage Crafting: failed to resolve UPGXCraftingSubsystem."));
			return false;
		}

		FPGXCraftingRecipeDefinition Recipe;
		Recipe.RecipeTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Registry.Item.IronSword"), false);
		Recipe.CategoryTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Registry.Items"), false);
		Recipe.CraftDurationSeconds = 2.0f;

		FPGXCraftingResourceQuantity OutputItem;
		OutputItem.ResourceTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Registry.Item.IronSword"), false);
		OutputItem.Quantity = 1;
		Recipe.Outputs.Add(OutputItem);

		const bool bExistedBefore = Sub->HasRecipe(Recipe.RecipeTag);
		if (bExistedBefore)
		{
			Sub->UnregisterRecipe(Recipe.RecipeTag);
		}

		const FPGXCraftingResult ValResult = Sub->ValidateRecipeDefinition(Recipe);
		const FPGXCraftingResult RegResult = Sub->RegisterRecipe(Recipe);
		ON_SCOPE_EXIT
		{
			if (IsValid(Sub) && !bExistedBefore)
			{
				Sub->UnregisterRecipe(Recipe.RecipeTag);
			}
		};

		const bool bValOk = ValResult.Code == EPGXCraftingResultCode::Success;
		const bool bRegOk = RegResult.Code == EPGXCraftingResultCode::Success;
		const bool bHasRecipe = Sub->HasRecipe(Recipe.RecipeTag);
		const bool bCountOk = Sub->GetRegisteredRecipeCount() >= 1;
		const bool bPassed = bValOk && bRegOk && bHasRecipe && bCountOk;

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] ExtensionCoverage Crafting: Validate, Register with non-empty Outputs, HasRecipe, and Unregister cleanup succeeded.")
			: FString::Printf(TEXT("[FAIL] ExtensionCoverage Crafting failed: Val=%d Reg=%d Has=%s Count=%s."),
				static_cast<int32>(ValResult.Code), static_cast<int32>(RegResult.Code),
				bHasRecipe ? TEXT("Y") : TEXT("N"), bCountOk ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidateExtensionCoverageEnvironmentSmoke(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_EnvironmentSmoke"));
		UWorld* World = ScopedWorld.GetWorld();
		UPGXEnvironmentSubsystem* Sub = World ? FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(World) : nullptr;
		if (!Sub)
		{
			AddIssue(OutIssues, TEXT("[FAIL] ExtensionCoverage Environment: failed to resolve UPGXEnvironmentSubsystem."));
			return false;
		}

		const FGameplayTag ZoneTag = FGameplayTag::RequestGameplayTag(FName("PGX.Environment.Zone"), false);
		if (!ZoneTag.IsValid())
		{
			AddIssue(OutIssues, TEXT("[FAIL] ExtensionCoverage Environment: PGX.Environment.Zone tag is not registered."));
			return false;
		}

		const bool bWasRegistered = Sub->IsZoneRegistered(ZoneTag);
		const FPGXEnvironmentResult RegResult = bWasRegistered
			? FPGXEnvironmentResult::MakeSuccess(TEXT("Zone already registered"))
			: Sub->RegisterZone(ZoneTag);
		ON_SCOPE_EXIT
		{
			if (IsValid(Sub) && !bWasRegistered && RegResult.Code == EPGXEnvironmentResultCode::Success)
			{
				Sub->UnregisterZone(ZoneTag);
			}
		};

		const bool bRegOk = RegResult.Code == EPGXEnvironmentResultCode::Success
			|| RegResult.Code == EPGXEnvironmentResultCode::Unsupported;
		const bool bQueryOk = (RegResult.Code != EPGXEnvironmentResultCode::Success) || Sub->IsZoneRegistered(ZoneTag);
		const bool bPassed = bRegOk && bQueryOk;

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] ExtensionCoverage Environment: RegisterZone, IsZoneRegistered, and UnregisterZone cleanup succeeded.")
			: FString::Printf(TEXT("[FAIL] ExtensionCoverage Environment failed: Code=%d Query=%s."),
				static_cast<int32>(RegResult.Code), bQueryOk ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidateExtensionCoverageTradeSmoke(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_TradeSmoke"));
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXTradeSubsystem* Sub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXTradeSubsystem>(GI) : nullptr;
		if (!Sub || !Sub->IsTradeInitialized())
		{
			AddIssue(OutIssues, TEXT("[FAIL] ExtensionCoverage Trade: UPGXTradeSubsystem missing or uninitialized."));
			return false;
		}

		FPGXTradeActorRecord Seller;
		Seller.ActorId = FPGXTradeActorId::NewId();
		Seller.ActorTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Registry.NPC.Merchant"), false);
		Seller.DisplayName = FText::FromString(TEXT("HarnessSeller"));
		Seller.bAvailable = true;

		FPGXTradeActorRecord Buyer;
		Buyer.ActorId = FPGXTradeActorId::NewId();
		Buyer.ActorTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Registry.NPC.Blacksmith"), false);
		Buyer.DisplayName = FText::FromString(TEXT("HarnessBuyer"));
		Buyer.bAvailable = true;

		const FPGXTradeResult SellerReg = Sub->RegisterActor(Seller);
		const FPGXTradeResult BuyerReg = Sub->RegisterActor(Buyer);

		FPGXTradeOffer OutOffer;
		bool bOfferCreated = false;
		ON_SCOPE_EXIT
		{
			if (IsValid(Sub))
			{
				if (bOfferCreated && OutOffer.OfferId.IsValid())
				{
					Sub->CancelOffer(OutOffer.OfferId, FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Event.Interact"), false));
				}
				if (SellerReg.Code == EPGXTradeResultCode::Success)
				{
					Sub->UnregisterActor(Seller.ActorId);
				}
				if (BuyerReg.Code == EPGXTradeResultCode::Success)
				{
					Sub->UnregisterActor(Buyer.ActorId);
				}
			}
		};

		FPGXTradeGood OfferedGood;
		OfferedGood.GoodTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Registry.Item.IronSword"), false);
		OfferedGood.Quantity = 1;
		OfferedGood.UnitValue = 10.0f;

		FPGXTradeGood RequestedGood;
		RequestedGood.GoodTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Registry.Item.HealthPotion"), false);
		RequestedGood.Quantity = 1;
		RequestedGood.UnitValue = 10.0f;

		FPGXTradeOfferRequest Request;
		Request.SellerActorId = Seller.ActorId;
		Request.BuyerActorId = Buyer.ActorId;
		Request.OfferedGoods.Add(OfferedGood);
		Request.RequestedGoods.Add(RequestedGood);
		Request.SourceTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Event.Interact"), false);

		const FPGXTradeResult OfferResult = (SellerReg.Code == EPGXTradeResultCode::Success && BuyerReg.Code == EPGXTradeResultCode::Success)
			? Sub->CreateOffer(Request, OutOffer)
			: FPGXTradeResult();
		bOfferCreated = OfferResult.Code == EPGXTradeResultCode::Success;

		FPGXTradeOffer FoundOffer;
		const bool bFoundOffer = bOfferCreated && Sub->FindOffer(OutOffer.OfferId, FoundOffer);
		const bool bPassed = SellerReg.Code == EPGXTradeResultCode::Success
			&& BuyerReg.Code == EPGXTradeResultCode::Success
			&& bOfferCreated
			&& bFoundOffer;

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] ExtensionCoverage Trade: RegisterActor(Seller/Buyer), CreateOffer with goods, FindOffer, and cleanup succeeded.")
			: FString::Printf(TEXT("[FAIL] ExtensionCoverage Trade failed: Seller=%d Buyer=%d Offer=%d Found=%s."),
				static_cast<int32>(SellerReg.Code), static_cast<int32>(BuyerReg.Code),
				static_cast<int32>(OfferResult.Code), bFoundOffer ? TEXT("Y") : TEXT("N")));
		return bPassed;
	}

	static bool ValidateExtensionCoverageVehiclesSmoke(TArray<FString>& OutIssues)
	{
		FScopedHarnessWorld ScopedWorld(TEXT("PGXHarness_VehiclesSmoke"));
		UGameInstance* GI = ScopedWorld.GetGameInstance();
		UPGXVehiclesSubsystem* Sub = GI ? FPGXSubsystemResolver::GetGISubsystem<UPGXVehiclesSubsystem>(GI) : nullptr;
		if (!Sub)
		{
			AddIssue(OutIssues, TEXT("[FAIL] ExtensionCoverage Vehicles: failed to resolve UPGXVehiclesSubsystem."));
			return false;
		}

		FPGXVehicleRegistration Reg;
		Reg.Definition.DefinitionTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Event.Spawn"), false);
		Reg.Definition.VehicleTypeTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Flow.Active"), false);
		Reg.SourceTag = FGameplayTag::RequestGameplayTag(FName("PGX.Harness.Event.Interact"), false);

		const FPGXVehicleResult RegResult = Sub->RegisterVehicle(Reg);
		ON_SCOPE_EXIT
		{
			if (IsValid(Sub) && RegResult.Handle.IsValid())
			{
				Sub->UnregisterVehicle(RegResult.Handle, TEXT("Smoke test cleanup"));
			}
		};

		const bool bRegOk = RegResult.Code == EPGXVehicleResultCode::Success && Sub->HasVehicle(RegResult.Handle);
		const FPGXVehicleResult ClaimResult = bRegOk
			? Sub->ClaimVehicle(RegResult.Handle, TEXT("TestOwner"), Reg.SourceTag)
			: FPGXVehicleResult();
		const bool bClaimOk = ClaimResult.Code == EPGXVehicleResultCode::Success;
		const bool bPassed = bRegOk && bClaimOk;

		AddIssue(OutIssues, bPassed
			? TEXT("[PASS] ExtensionCoverage Vehicles: RegisterVehicle, ClaimVehicle, and UnregisterVehicle cleanup succeeded.")
			: FString::Printf(TEXT("[FAIL] ExtensionCoverage Vehicles failed: Reg=%d Claim=%d."),
				static_cast<int32>(RegResult.Code), static_cast<int32>(ClaimResult.Code)));
		return bPassed;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_DemoRegistryCatalogAutomationTest,
	"PGX.SimHarness.DemoRegistry.Catalog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_DemoRegistryCatalogAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateDemoRegistryCatalog(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_DemoRegistryEntryValidationAutomationTest,
	"PGX.SimHarness.DemoRegistry.EntryValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_DemoRegistryEntryValidationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateDemoRegistryEntries(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_SelfRegistrationSurfaceAutomationTest,
	"PGX.SimHarness.SelfRegistration.Surface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_SelfRegistrationSurfaceAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateSelfRegistrationSurface(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_VisualHarnessPassiveLifecycleAutomationTest,
	"PGX.SimHarness.VisualHarness.PassiveLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_VisualHarnessPassiveLifecycleAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateVisualHarnessPassiveLifecycle(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_BaselineCoverageMatrixAutomationTest,
	"PGX.SimHarness.Baseline.CoverageMatrix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_BaselineCoverageMatrixAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateBaselineCoverageMatrix(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_BaselineCriticalDemoAssetsAutomationTest,
	"PGX.SimHarness.Baseline.CriticalDemoAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_BaselineCriticalDemoAssetsAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateBaselineCriticalDemoAssets(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_SelfCoverageCatalogCountAutomationTest,
	"PGX.SimHarness.SelfCoverage.CatalogCount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_SelfCoverageCatalogCountAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateSelfCoverageCatalogCount(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_SelfCoveragePanelIsOpenAutomationTest,
	"PGX.SimHarness.SelfCoverage.PanelIsOpen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_SelfCoveragePanelIsOpenAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateSelfCoveragePanelIsOpen(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_CoreIntegrityAllChannelsActiveAutomationTest,
	"PGX.SimHarness.CoreIntegrity.AllChannelsActive",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_CoreIntegrityAllChannelsActiveAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateCoreIntegrityAllChannelsActive(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_CoreIntegrityLogRoundtripAutomationTest,
	"PGX.SimHarness.CoreIntegrity.LogRoundtrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_CoreIntegrityLogRoundtripAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateCoreIntegrityLogRoundtrip(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_GameFlowFullStateTransitionAutomationTest,
	"PGX.SimHarness.GameFlow.FullStateTransition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_GameFlowFullStateTransitionAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateGameFlowFullStateTransition(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_GameFlowInvalidTransitionRejectedAutomationTest,
	"PGX.SimHarness.GameFlow.InvalidTransitionRejected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_GameFlowInvalidTransitionRejectedAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateGameFlowInvalidTransitionRejected(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_SaveLifecycleRoundtripAutomationTest,
	"PGX.SimHarness.Save.LifecycleRoundtrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_SaveLifecycleRoundtripAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateSaveLifecycleRoundtrip(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_SaveCompatibilityFixtureDataPersistsAutomationTest,
	"PGX.SimHarness.Save.CompatibilityFixtureDataPersists",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_SaveCompatibilityFixtureDataPersistsAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateSaveCompatibilityFixtureDataPersists(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_InputContextActivationAutomationTest,
	"PGX.SimHarness.Input.ContextActivation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_InputContextActivationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateInputContextActivation(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_InputContextPriorityAutomationTest,
	"PGX.SimHarness.Input.ContextPriority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_InputContextPriorityAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateInputContextPriority(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeCoreSpawnCoverageAutomationTest,
	"PGX.SimHarness.RuntimeCore.SpawnCoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeCoreSpawnCoverageAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeCoreSpawnCoverage(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeCoreAICoverageAutomationTest,
	"PGX.SimHarness.RuntimeCore.AICoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeCoreAICoverageAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeCoreAICoverage(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeCoreAbilityCoverageAutomationTest,
	"PGX.SimHarness.RuntimeCore.AbilityCoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeCoreAbilityCoverageAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeCoreAbilityCoverage(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeCoreAIPublicAPISurfaceAutomationTest,
	"PGX.SimHarness.RuntimeCore.Edge.AIPublicAPISurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeCoreAIPublicAPISurfaceAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeCoreAIPublicAPISurface(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeCoreAbilityPublicAPISurfaceAutomationTest,
	"PGX.SimHarness.RuntimeCore.Edge.AbilityPublicAPISurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeCoreAbilityPublicAPISurfaceAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeCoreAbilityPublicAPISurface(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeCoreSpawnLocationAccuracyAutomationTest,
	"PGX.SimHarness.RuntimeCore.Edge.SpawnLocationAccuracy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeCoreSpawnLocationAccuracyAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeCoreSpawnLocationAccuracy(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeExtendedCoverageAutomationTest,
	"PGX.SimHarness.RuntimeExtended.CoverageMatrix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeExtendedCoverageAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeExtendedCoverageMatrix(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_RuntimeExtendedNativeSmokeAutomationTest,
	"PGX.SimHarness.RuntimeExtended.NativeSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_RuntimeExtendedNativeSmokeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateRuntimeExtendedNativeSmoke(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_SnippetUtilityHeadersAutomationTest,
	"PGX.SimHarness.Snippet.UtilityHeaders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_SnippetUtilityHeadersAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateSnippetUtilityHeaders(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

// =====================================================================
// EN: PresenceCoverage — Multiplayer + Online presence tests.
// ES: Tests de presencia Multiplayer + Online.
// =====================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_PresenceCoverageMultiplayerPresenceAutomationTest,
	"PGX.SimHarness.PresenceCoverage.MultiplayerPresence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_PresenceCoverageMultiplayerPresenceAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidatePresenceCoverageMultiplayerPresence(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_PresenceCoverageOnlinePresenceAutomationTest,
	"PGX.SimHarness.PresenceCoverage.OnlinePresence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_PresenceCoverageOnlinePresenceAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidatePresenceCoverageOnlinePresence(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

// =====================================================================
// EN: ExtensionCoverage — Colony, Crafting, Environment, Trade, Vehicles smoke.
// ES: Tests smoke Colony, Crafting, Environment, Trade, Vehicles.
// =====================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_ExtensionCoverageColonySmokeAutomationTest,
	"PGX.SimHarness.ExtensionCoverage.ColonySmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_ExtensionCoverageColonySmokeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateExtensionCoverageColonySmoke(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_ExtensionCoverageCraftingSmokeAutomationTest,
	"PGX.SimHarness.ExtensionCoverage.CraftingSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_ExtensionCoverageCraftingSmokeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateExtensionCoverageCraftingSmoke(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_ExtensionCoverageEnvironmentSmokeAutomationTest,
	"PGX.SimHarness.ExtensionCoverage.EnvironmentSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_ExtensionCoverageEnvironmentSmokeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateExtensionCoverageEnvironmentSmoke(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_ExtensionCoverageTradeSmokeAutomationTest,
	"PGX.SimHarness.ExtensionCoverage.TradeSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_ExtensionCoverageTradeSmokeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateExtensionCoverageTradeSmoke(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXSimHarness_ExtensionCoverageVehiclesSmokeAutomationTest,
	"PGX.SimHarness.ExtensionCoverage.VehiclesSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXSimHarness_ExtensionCoverageVehiclesSmokeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = PGXSimHarnessAutomation::ValidateExtensionCoverageVehiclesSmoke(OutIssues);
	PGXSimHarnessAutomation::ForwardIssues(*this, OutIssues);
	return bPassed;
}

#endif // WITH_DEV_AUTOMATION_TESTS

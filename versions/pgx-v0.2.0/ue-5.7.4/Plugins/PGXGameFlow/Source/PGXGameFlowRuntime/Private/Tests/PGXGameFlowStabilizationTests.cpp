// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "PGXFlowRulesConfig.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "PGXGameFlowConfig.h"
#include "PGXGameFlowSettings.h"
#include "PGXGameFlowSubsystem.h"
#include "PGXLevelTransitionSubsystem.h"
#include "PGXSessionManager.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/Tags/PGXBridgeTags.h"
#include "Misc/AutomationTest.h"
#include "Tags/PGXGameFlowTags.h"
#include "UObject/Package.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace PGXGameFlowStabilization
{
	struct FScopedGameInstance
	{
		explicit FScopedGameInstance(FAutomationTestBase& InTest, const TCHAR* WorldName)
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("GEngine unavailable for PGXGameFlow stabilization test."));
				return;
			}
			GI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GI)
			{
				Test.AddError(TEXT("Failed to create transient UGameInstance."));
				return;
			}
			GI->AddToRoot();
			GI->InitializeStandalone(WorldName);
		}

		~FScopedGameInstance()
		{
			Shutdown();
		}

		void Shutdown()
		{
			if (GI)
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GI);
				GI->Shutdown();
				if (GI->IsRooted())
				{
					GI->RemoveFromRoot();
				}
				GI = nullptr;
			}
		}

		UGameInstance* Get() const { return GI; }

	private:
		FAutomationTestBase& Test;
		UGameInstance* GI = nullptr;
	};

	struct FScopedSettingsGuard
	{
		FScopedSettingsGuard()
		{
			if (UPGXGameFlowSettings* Settings = GetMutableDefault<UPGXGameFlowSettings>())
			{
				OrigConfig = Settings->ActiveConfig;
				OrigTable = Settings->FlowRulesTable;
				OrigVerbose = Settings->bVerboseConfigResolution;
			}
		}

		~FScopedSettingsGuard()
		{
			if (UPGXGameFlowSettings* Settings = GetMutableDefault<UPGXGameFlowSettings>())
			{
				Settings->ActiveConfig = OrigConfig;
				Settings->FlowRulesTable = OrigTable;
				Settings->bVerboseConfigResolution = OrigVerbose;
			}
		}

		TSoftObjectPtr<UPGXGameFlowConfig> OrigConfig;
		TSoftObjectPtr<UDataTable> OrigTable;
		bool OrigVerbose = false;
	};

	UPGXGameFlowConfig* MakeConfig(const TCHAR* Name, EPGXFlowDuplicateRulesPolicy Policy = EPGXFlowDuplicateRulesPolicy::HighestPriorityWins)
	{
		UPGXGameFlowConfig* Config = NewObject<UPGXGameFlowConfig>(GetTransientPackage(), UPGXGameFlowConfig::StaticClass(), FName(Name), RF_Transient);
		Config->MaxHistoryDepth = 16;
		Config->bLogTransitions = false;
		Config->bVerboseDebug = false;
		Config->bAllowConsoleMutations = true;
		Config->DuplicateRulesPolicy = Policy;
		return Config;
	}

	UPGXFlowRulesConfig* MakeRules(const TCHAR* Name, EPGXFlowChannel Channel, int32 Priority = 0)
	{
		UPGXFlowRulesConfig* Rules = NewObject<UPGXFlowRulesConfig>(GetTransientPackage(), UPGXFlowRulesConfig::StaticClass(), FName(Name), RF_Transient);
		Rules->Channel = Channel;
		Rules->ConflictPriority = Priority;
		return Rules;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXGameFlowStabilizationBridgeRequestTest,
	"PGX.GameFlow.Stabilization.BridgeRequestAndMetadata",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXGameFlowStabilizationBridgeRequestTest::RunTest(const FString& /*Parameters*/)
{
	PGXGameFlowStabilization::FScopedGameInstance Fixture(*this, TEXT("PGXGF_Stab_BridgeWorld"));
	UPGXGameFlowSubsystem* GameFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(Fixture.Get());
	UPGXMessageSubsystem* MessageSS = FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(Fixture.Get());
	if (!TestNotNull(TEXT("GameFlow subsystem resolved"), GameFlow) || !TestNotNull(TEXT("Message subsystem resolved"), MessageSS))
	{
		return false;
	}

	UPGXGameFlowConfig* Config = PGXGameFlowStabilization::MakeConfig(TEXT("PGXGF_BridgeCfg"));
	UPGXFlowRulesConfig* UIRules = PGXGameFlowStabilization::MakeRules(TEXT("PGXGF_BridgeUIRules"), EPGXFlowChannel::UI);
	FPGXFlowRule BootRule;
	BootRule.AllowedDestinations.Add(TAG_PGX_GameFlow_State_MainMenu.GetTag());
	BootRule.ErrorCode = 403;
	UIRules->FlowRules.Add(TAG_PGX_GameFlow_State_Boot.GetTag(), BootRule);

	GameFlow->InjectTestConfig(Config);
	GameFlow->InjectTestRulesConfigs({ UIRules });
	GameFlow->ResetChannelStatesForTesting();

	TestTrue(TEXT("Seed UI to Boot"), GameFlow->SetStateByTag(EPGXFlowChannel::UI, TAG_PGX_GameFlow_State_Boot.GetTag()).bSuccess);

	TArray<FPGXBridgeGameFlowChanged> ReceivedChanged;
	FPGXMessageListenerHandle ChangedHandle = MessageSS->RegisterListener<FPGXBridgeGameFlowChanged>(
		TAG_PGX_Bridge_GameFlow_StateChanged,
		[&ReceivedChanged](FGameplayTag, const FPGXBridgeGameFlowChanged& Payload)
		{
			ReceivedChanged.Add(Payload);
		});

	// 1. Blocked request must NOT emit StateChanged
	{
		FPGXBridgeGameFlowTransitionRequest BlockedReq;
		BlockedReq.TargetState = TAG_PGX_GameFlow_State_InWorld.GetTag();
		BlockedReq.Channel = TAG_PGX_GameFlow_Channel_UI.GetTag();
		BlockedReq.SourceTag = TAG_PGX_GameFlow_TransitionSource_Project.GetTag();
		BlockedReq.RequestId = FGuid::NewGuid();
		MessageSS->BroadcastMessage<FPGXBridgeGameFlowTransitionRequest>(TAG_PGX_Bridge_GameFlow_RequestTransition, BlockedReq);
		TestEqual(TEXT("Blocked bridge transition emits zero StateChanged messages"), ReceivedChanged.Num(), 0);
		TestTrue(TEXT("Blocked bridge transition preserves current UI state"),
			GameFlow->GetCurrentFlowTag(EPGXFlowChannel::UI) == TAG_PGX_GameFlow_State_Boot.GetTag());
	}

	// 2. Valid request must route through RequestTransition and populate full metadata + monotonic Timestamp
	{
		const FGuid ExpectedReqId = FGuid::NewGuid();
		FPGXBridgeGameFlowTransitionRequest ValidReq;
		ValidReq.TargetState = TAG_PGX_GameFlow_State_MainMenu.GetTag();
		ValidReq.Channel = TAG_PGX_GameFlow_Channel_UI.GetTag();
		ValidReq.SourceTag = TAG_PGX_GameFlow_TransitionSource_Player.GetTag();
		ValidReq.RequestId = ExpectedReqId;
		MessageSS->BroadcastMessage<FPGXBridgeGameFlowTransitionRequest>(TAG_PGX_Bridge_GameFlow_RequestTransition, ValidReq);

		TestEqual(TEXT("Valid bridge request emits exactly one StateChanged"), ReceivedChanged.Num(), 1);
		if (ReceivedChanged.Num() == 1)
		{
			const FPGXBridgeGameFlowChanged& Msg = ReceivedChanged[0];
			TestTrue(TEXT("Bridge OldState == Boot"), Msg.OldState == TAG_PGX_GameFlow_State_Boot.GetTag());
			TestTrue(TEXT("Bridge NewState == MainMenu"), Msg.NewState == TAG_PGX_GameFlow_State_MainMenu.GetTag());
			TestTrue(TEXT("Bridge Channel == PGX.GameFlow.Channel.UI"), Msg.Channel == TAG_PGX_GameFlow_Channel_UI.GetTag());
			TestTrue(TEXT("Bridge TransitionSourceTag == Player"), Msg.TransitionSourceTag == TAG_PGX_GameFlow_TransitionSource_Player.GetTag());
			TestTrue(TEXT("Bridge RequestId matches upstream request"), Msg.RequestId == ExpectedReqId);
			TestTrue(TEXT("Bridge Timestamp uses monotonic clock (> 0)"), Msg.Timestamp > 0.0);
		}
	}

	// 3. IsInBranch rejects two empty tags (never returns true on empty == empty)
	TestFalse(TEXT("IsInBranch rejects two empty tags"),
		UPGXGameFlowSubsystem::DoesTagMatchBranchForTesting(FGameplayTag::EmptyTag, FGameplayTag::EmptyTag));

	ChangedHandle.Unregister();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXGameFlowStabilizationReentrancyTest,
	"PGX.GameFlow.Stabilization.ReentrancyFIFOAndBatch",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXGameFlowStabilizationReentrancyTest::RunTest(const FString& /*Parameters*/)
{
	PGXGameFlowStabilization::FScopedGameInstance Fixture(*this, TEXT("PGXGF_Stab_ReentrancyWorld"));
	UPGXGameFlowSubsystem* GameFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(Fixture.Get());
	if (!TestNotNull(TEXT("GameFlow subsystem resolved"), GameFlow))
	{
		return false;
	}

	UPGXGameFlowConfig* Config = PGXGameFlowStabilization::MakeConfig(TEXT("PGXGF_ReentrancyCfg"));
	GameFlow->InjectTestConfig(Config);
	GameFlow->InjectTestRulesConfigs({});
	GameFlow->ResetChannelStatesForTesting();

	TestTrue(TEXT("Seed Global to Boot"), GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_Boot.GetTag()).bSuccess);

	TArray<FGameplayTag> ObservedOrder;
	TArray<FGameplayTag> ObservedCurrentDuringCallback;
	bool bQueuedNested = false;
	FPGXFlowResult Nested1Result;
	FPGXFlowResult Nested2Result;

	FDelegateHandle NativeHandle = GameFlow->OnFlowStateChangedNative.AddLambda(
		[&](EPGXFlowChannel Channel, const FGameplayTag& NewTag, UObject*)
		{
			if (Channel != EPGXFlowChannel::Global)
			{
				return;
			}
			ObservedOrder.Add(NewTag);
			ObservedCurrentDuringCallback.Add(GameFlow->GetCurrentFlowTag(EPGXFlowChannel::Global));

			if (!bQueuedNested && NewTag == TAG_PGX_GameFlow_State_MainMenu.GetTag())
			{
				bQueuedNested = true;
				Nested1Result = GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_Loading.GetTag());
				Nested2Result = GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_InWorld.GetTag());
			}
		});

	TestTrue(TEXT("Trigger transition with nested re-entrant transitions"),
		GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_MainMenu.GetTag()).bSuccess);
	GameFlow->OnFlowStateChangedNative.Remove(NativeHandle);

	TestTrue(TEXT("First nested transition accepted"), Nested1Result.bSuccess);
	TestTrue(TEXT("Second nested transition accepted"), Nested2Result.bSuccess);
	TestEqual(TEXT("Three transitions delivered in FIFO order"), ObservedOrder.Num(), 3);
	if (ObservedOrder.Num() == 3)
	{
		TestTrue(TEXT("FIFO[0] == MainMenu"), ObservedOrder[0] == TAG_PGX_GameFlow_State_MainMenu.GetTag());
		TestTrue(TEXT("FIFO[1] == Loading"), ObservedOrder[1] == TAG_PGX_GameFlow_State_Loading.GetTag());
		TestTrue(TEXT("FIFO[2] == InWorld"), ObservedOrder[2] == TAG_PGX_GameFlow_State_InWorld.GetTag());
		TestTrue(TEXT("CurrentTag during callback[0] matches MainMenu"), ObservedCurrentDuringCallback[0] == TAG_PGX_GameFlow_State_MainMenu.GetTag());
		TestTrue(TEXT("CurrentTag during callback[1] matches Loading"), ObservedCurrentDuringCallback[1] == TAG_PGX_GameFlow_State_Loading.GetTag());
		TestTrue(TEXT("CurrentTag during callback[2] matches InWorld"), ObservedCurrentDuringCallback[2] == TAG_PGX_GameFlow_State_InWorld.GetTag());
	}

	// Verify mid-batch rule mutation re-validation stops disallowed subsequent step
	GameFlow->ResetChannelStatesForTesting();
	TestTrue(TEXT("Seed UI to Boot"), GameFlow->SetStateByTag(EPGXFlowChannel::UI, TAG_PGX_GameFlow_State_Boot.GetTag()).bSuccess);

	UPGXFlowRulesConfig* RestrictiveRule = PGXGameFlowStabilization::MakeRules(TEXT("PGXGF_RestrictMidBatch"), EPGXFlowChannel::UI);
	FPGXFlowRule MainMenuVetoRule;
	MainMenuVetoRule.DisallowedTagQueries.Add(TAG_PGX_GameFlow_State_InWorld.GetTag());
	MainMenuVetoRule.ErrorCode = 909;
	RestrictiveRule->FlowRules.Add(TAG_PGX_GameFlow_State_MainMenu.GetTag(), MainMenuVetoRule);

	FDelegateHandle MutateHandle = GameFlow->OnFlowStateChangedNative.AddLambda(
		[&](EPGXFlowChannel Channel, const FGameplayTag& NewTag, UObject*)
		{
			if (Channel == EPGXFlowChannel::UI && NewTag == TAG_PGX_GameFlow_State_MainMenu.GetTag())
			{
				GameFlow->InjectTestRulesConfigs({ RestrictiveRule });
			}
		});

	const FPGXFlowResult BatchResult = GameFlow->SetBatchSequentialStateByTag(
		EPGXFlowChannel::UI,
		{ TAG_PGX_GameFlow_State_MainMenu.GetTag(), TAG_PGX_GameFlow_State_InWorld.GetTag() });
	GameFlow->OnFlowStateChangedNative.Remove(MutateHandle);

	TestFalse(TEXT("Mid-batch rule mutation rejects second step on re-validation"), BatchResult.bSuccess);
	TestTrue(TEXT("Batch aborted at MainMenu before applying vetoed InWorld"),
		GameFlow->GetCurrentFlowTag(EPGXFlowChannel::UI) == TAG_PGX_GameFlow_State_MainMenu.GetTag());
	TestEqual(TEXT("Custom ErrorCode propagated from veto rule"), BatchResult.ErrorCode, 909);

	// Verify Deinitialize mid-dispatch safely cancels queued transitions and subsequent queries return NotInitialized
	GameFlow->InjectTestRulesConfigs({});
	GameFlow->ResetChannelStatesForTesting();
	TestTrue(TEXT("Seed Actors to Boot"), GameFlow->SetStateByTag(EPGXFlowChannel::Actors, TAG_PGX_GameFlow_State_Boot.GetTag()).bSuccess);

	bool bSawSecondAfterDeinit = false;
	FDelegateHandle DeinitHandle = GameFlow->OnFlowStateChangedNative.AddLambda(
		[&](EPGXFlowChannel Channel, const FGameplayTag& NewTag, UObject*)
		{
			if (Channel == EPGXFlowChannel::Actors && NewTag == TAG_PGX_GameFlow_State_MainMenu.GetTag())
			{
				GameFlow->SetStateByTag(EPGXFlowChannel::Actors, TAG_PGX_GameFlow_State_Loading.GetTag());
				GameFlow->Deinitialize();
			}
			else if (Channel == EPGXFlowChannel::Actors && NewTag == TAG_PGX_GameFlow_State_Loading.GetTag())
			{
				bSawSecondAfterDeinit = true;
			}
		});

	const FPGXFlowResult DeinitTransitionResult = GameFlow->SetStateByTag(EPGXFlowChannel::Actors, TAG_PGX_GameFlow_State_MainMenu.GetTag());
	GameFlow->OnFlowStateChangedNative.Remove(DeinitHandle);
	TestFalse(TEXT("Transition aborted cleanly when Deinitialize ran in listener"), DeinitTransitionResult.bSuccess);
	TestFalse(TEXT("Queued step did not fire after Deinitialize"), bSawSecondAfterDeinit);
	TestFalse(TEXT("Subsystem reports IsInitialized() == false after Deinitialize"), GameFlow->IsInitialized());
	TestTrue(TEXT("Post-Deinitialize mutation returns NotInitialized"),
		GameFlow->SetStateByTag(EPGXFlowChannel::Actors, TAG_PGX_GameFlow_State_Boot.GetTag()).Code == EPGXFlowResultCode::NotInitialized);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXGameFlowStabilizationRulesRevertAndPriorityTest,
	"PGX.GameFlow.Stabilization.RulesRevertStackAndPriority",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXGameFlowStabilizationRulesRevertAndPriorityTest::RunTest(const FString& /*Parameters*/)
{
	PGXGameFlowStabilization::FScopedGameInstance Fixture(*this, TEXT("PGXGF_Stab_RulesRevertWorld"));
	UPGXGameFlowSubsystem* GameFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(Fixture.Get());
	if (!TestNotNull(TEXT("GameFlow subsystem resolved"), GameFlow))
	{
		return false;
	}

	UPGXGameFlowConfig* Config = PGXGameFlowStabilization::MakeConfig(TEXT("PGXGF_RulesRevertCfg"));
	GameFlow->InjectTestConfig(Config);

	// 1. Verify FirstWins / LastWins do NOT get overridden by higher ConflictPriority (H-07)
	UPGXFlowRulesConfig* RulesLowA = PGXGameFlowStabilization::MakeRules(TEXT("PGXGF_Rules_A_LowPrio"), EPGXFlowChannel::Cameras, 1);
	UPGXFlowRulesConfig* RulesHighB = PGXGameFlowStabilization::MakeRules(TEXT("PGXGF_Rules_B_HighPrio"), EPGXFlowChannel::Cameras, 99);

	Config->DuplicateRulesPolicy = EPGXFlowDuplicateRulesPolicy::FirstWins;
	GameFlow->InjectTestConfig(Config);
	GameFlow->InjectTestRulesConfigs({ RulesHighB, RulesLowA });
	TestTrue(TEXT("FirstWins chooses alphabetically first asset regardless of higher ConflictPriority on another"),
		GameFlow->GetRulesConfigForTesting(EPGXFlowChannel::Cameras) == RulesLowA);

	Config->DuplicateRulesPolicy = EPGXFlowDuplicateRulesPolicy::LastWins;
	GameFlow->InjectTestConfig(Config);
	GameFlow->InjectTestRulesConfigs({ RulesLowA, RulesHighB });
	TestTrue(TEXT("LastWins chooses last sorted asset independent of ConflictPriority"),
		GameFlow->GetRulesConfigForTesting(EPGXFlowChannel::Cameras) == RulesHighB);

	// 2. Verify RevertStack multi-step unwind without A<->B ping-pong + Disallowed veto on revert target (H-08)
	UPGXFlowRulesConfig* GlobalRules = PGXGameFlowStabilization::MakeRules(TEXT("PGXGF_RevertRules"), EPGXFlowChannel::Global);
	FPGXFlowRule PausedRule;
	PausedRule.bAllowRevert = true;
	PausedRule.DisallowedTagQueries.Add(TAG_PGX_GameFlow_State_Boot.GetTag());
	PausedRule.ErrorCode = 777;
	GlobalRules->FlowRules.Add(TAG_PGX_GameFlow_State_Paused.GetTag(), PausedRule);

	Config->DuplicateRulesPolicy = EPGXFlowDuplicateRulesPolicy::HighestPriorityWins;
	GameFlow->InjectTestConfig(Config);
	GameFlow->InjectTestRulesConfigs({ GlobalRules });
	GameFlow->ResetChannelStatesForTesting();

	TestTrue(TEXT("Step 1: Boot"), GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_Boot.GetTag()).bSuccess);
	TestTrue(TEXT("Step 2: MainMenu"), GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_MainMenu.GetTag()).bSuccess);
	TestTrue(TEXT("Step 3: InWorld"), GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_InWorld.GetTag()).bSuccess);
	TestTrue(TEXT("Step 4: Paused"), GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_Paused.GetTag()).bSuccess);

	TestTrue(TEXT("Can revert from Paused to InWorld (not vetoed)"), GameFlow->CheckCanRevert(EPGXFlowChannel::Global));
	TestTrue(TEXT("Revert 1 -> InWorld"), GameFlow->RevertToPreviousFlow(EPGXFlowChannel::Global).bSuccess);
	TestTrue(TEXT("State == InWorld"), GameFlow->GetCurrentFlowTag(EPGXFlowChannel::Global) == TAG_PGX_GameFlow_State_InWorld.GetTag());

	TestTrue(TEXT("Revert 2 -> MainMenu"), GameFlow->RevertToPreviousFlow(EPGXFlowChannel::Global).bSuccess);
	TestTrue(TEXT("State == MainMenu (no ping-pong back to Paused)"), GameFlow->GetCurrentFlowTag(EPGXFlowChannel::Global) == TAG_PGX_GameFlow_State_MainMenu.GetTag());

	TestTrue(TEXT("Revert 3 -> Boot"), GameFlow->RevertToPreviousFlow(EPGXFlowChannel::Global).bSuccess);
	TestTrue(TEXT("State == Boot"), GameFlow->GetCurrentFlowTag(EPGXFlowChannel::Global) == TAG_PGX_GameFlow_State_Boot.GetTag());

	TestFalse(TEXT("Stack exhausted — CheckCanRevert returns false"), GameFlow->CheckCanRevert(EPGXFlowChannel::Global));
	TestFalse(TEXT("Stack exhausted — 4th revert rejected"), GameFlow->RevertToPreviousFlow(EPGXFlowChannel::Global).bSuccess);

	// Test revert veto when target matches DisallowedTagQueries
	GameFlow->ResetChannelStatesForTesting();
	TestTrue(TEXT("Seed Boot"), GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_Boot.GetTag()).bSuccess);
	TestTrue(TEXT("Go directly to Paused"), GameFlow->SetStateByTag(EPGXFlowChannel::Global, TAG_PGX_GameFlow_State_Paused.GetTag()).bSuccess);
	TestFalse(TEXT("CheckCanRevert rejects reverting to Boot when Boot is in DisallowedTagQueries"),
		GameFlow->CheckCanRevert(EPGXFlowChannel::Global));
	const FPGXFlowResult VetoedRevert = GameFlow->RevertToPreviousFlow(EPGXFlowChannel::Global);
	TestFalse(TEXT("RevertToPreviousFlow rejected by veto"), VetoedRevert.bSuccess);
	TestEqual(TEXT("Vetoed revert preserves Rule ErrorCode"), VetoedRevert.ErrorCode, 777);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXGameFlowStabilizationDiscoveryConsoleAndMultiPIETest,
	"PGX.GameFlow.Stabilization.DiscoveryConsoleAndMultiPIE",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXGameFlowStabilizationDiscoveryConsoleAndMultiPIETest::RunTest(const FString& /*Parameters*/)
{
	PGXGameFlowStabilization::FScopedSettingsGuard SettingsGuard;
	PGXGameFlowStabilization::FScopedGameInstance First(*this, TEXT("PGXGF_Stab_MultiPIE_A"));
	PGXGameFlowStabilization::FScopedGameInstance Second(*this, TEXT("PGXGF_Stab_MultiPIE_B"));

	UPGXGameFlowSubsystem* FlowA = FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(First.Get());
	UPGXGameFlowSubsystem* FlowB = FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(Second.Get());
	if (!TestNotNull(TEXT("FlowA resolved"), FlowA) || !TestNotNull(TEXT("FlowB resolved"), FlowB))
	{
		return false;
	}

	// Verify deferred placeholder subsystems are Abstract and never instantiated
	TestNull(TEXT("Abstract UPGXSessionManager is not instantiated"),
		First.Get()->GetSubsystem<UPGXSessionManager>());
	TestNull(TEXT("Abstract UPGXLevelTransitionSubsystem is not instantiated"),
		First.Get()->GetSubsystem<UPGXLevelTransitionSubsystem>());

	// Multi-PIE CachedInstance safety: shutting down FlowA must NOT clear CachedInstance when FlowB owns it
	TestTrue(TEXT("CachedInstance points to most recently initialized FlowB"),
		UPGXGameFlowSubsystem::GetCachedInstance() == FlowB);
	First.Shutdown();
	TestTrue(TEXT("Shutting down FlowA leaves FlowB CachedInstance intact"),
		UPGXGameFlowSubsystem::GetCachedInstance() == FlowB);

	// Console parser strictness (rejects "UI", "-1", "8")
	UPGXGameFlowConfig* ConsoleCfg = PGXGameFlowStabilization::MakeConfig(TEXT("PGXGF_ConsoleCfg"));
	ConsoleCfg->bAllowConsoleMutations = true;
	FlowB->InjectTestConfig(ConsoleCfg);
	FlowB->InjectTestRulesConfigs({});
	FlowB->ResetChannelStatesForTesting();

	UWorld* WorldB = Second.Get()->GetWorld();
	IConsoleManager& ConsoleMgr = IConsoleManager::Get();
	ConsoleMgr.ProcessUserConsoleInput(TEXT("pgx.gameflow.set UI PGX.GameFlow.State.Boot"), *GLog, WorldB);
	TestFalse(TEXT("Console rejects non-numeric channel 'UI' (does not coerce to Global/0)"),
		FlowB->GetCurrentFlowTag(EPGXFlowChannel::Global).IsValid());

	ConsoleMgr.ProcessUserConsoleInput(TEXT("pgx.gameflow.set -1 PGX.GameFlow.State.Boot"), *GLog, WorldB);
	ConsoleMgr.ProcessUserConsoleInput(TEXT("pgx.gameflow.set 8 PGX.GameFlow.State.Boot"), *GLog, WorldB);
	TestFalse(TEXT("Console rejects out-of-range channel '-1' and '8'"),
		FlowB->GetCurrentFlowTag(EPGXFlowChannel::Global).IsValid());

	ConsoleMgr.ProcessUserConsoleInput(TEXT("pgx.gameflow.set 1 PGX.GameFlow.State.Boot"), *GLog, WorldB);
	TestTrue(TEXT("Console accepts valid numeric channel '1'"),
		FlowB->GetCurrentFlowTag(EPGXFlowChannel::UI) == TAG_PGX_GameFlow_State_Boot.GetTag());

	// DataTable wrong RowStruct discovery error detection + ClearTestConfigs
	UDataTable* WrongTable = NewObject<UDataTable>(GetTransientPackage(), NAME_None, RF_Transient);
	WrongTable->RowStruct = FPGXFlowHistoryEntry::StaticStruct();
	UPGXGameFlowSettings* MutableSettings = GetMutableDefault<UPGXGameFlowSettings>();
	MutableSettings->FlowRulesTable = WrongTable;

	AddExpectedError(TEXT("uses row struct"), EAutomationExpectedErrorFlags::Contains, 1);
	FlowB->ClearTestConfigs();
	TestNull(TEXT("Wrong RowStruct table leaves UI rules unassigned"),
		FlowB->GetRulesConfigForTesting(EPGXFlowChannel::UI));

	// DataTable Row->Channel vs RulesConfig->Channel mismatch without mutating asset
	UPGXFlowRulesConfig* MismatchAsset = PGXGameFlowStabilization::MakeRules(TEXT("PGXGF_MismatchAsset"), EPGXFlowChannel::Global);
	UDataTable* RulesTable = NewObject<UDataTable>(GetTransientPackage(), NAME_None, RF_Transient);
	RulesTable->RowStruct = FPGXFlowRulesRow::StaticStruct();
	FPGXFlowRulesRow Row;
	Row.Channel = EPGXFlowChannel::Cameras;
	Row.RulesRef = MismatchAsset;
	RulesTable->AddRow(TEXT("RowCameras"), Row);
	MutableSettings->FlowRulesTable = RulesTable;

	AddExpectedError(TEXT("mismatches asset"), EAutomationExpectedErrorFlags::Contains, 1);
	FlowB->ClearTestConfigs();
	TestTrue(TEXT("Row channel overrides effective mapping to Cameras"),
		FlowB->GetRulesConfigForTesting(EPGXFlowChannel::Cameras) == MismatchAsset);
	TestTrue(TEXT("Source DataAsset Channel property was NOT mutated"),
		MismatchAsset->Channel == EPGXFlowChannel::Global);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

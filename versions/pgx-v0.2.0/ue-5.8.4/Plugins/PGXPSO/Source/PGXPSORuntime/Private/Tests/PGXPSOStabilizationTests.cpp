// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "CoreMinimal.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessage.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/Tags/PGXBridgeTags.h"
#include "Misc/AutomationTest.h"
#include "PGXPSOSubsystem.h"
#include "PGXPSOWarmUpConfig.h"
#include "Profile/PGXPlatformConfig.h"
#include "Profile/PGXProfileSubsystem.h"
#include "ShaderPipelineCache.h"
#include "Tags/PGXPSOTags.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PGXPSOStabilizationTestInternal
{
	static const TCHAR* DefaultMatPath = TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial");
	static const TCHAR* GridMatPath = TEXT("/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial");

	struct FScopedPSOInstance
	{
		explicit FScopedPSOInstance(FAutomationTestBase& InTest, const TCHAR* WorldName = TEXT("PGXPSOStabilizationWorld"))
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("GEngine unavailable for PSO stabilization test."));
				return;
			}
			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("Failed to create transient GameInstance."));
				return;
			}
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(WorldName);
			PSO = GameInstance->GetSubsystem<UPGXPSOSubsystem>();
			Msg = GameInstance->GetSubsystem<UPGXMessageSubsystem>();
		}

		~FScopedPSOInstance()
		{
			Shutdown();
		}

		void Shutdown()
		{
			if (GameInstance && !bShutdown)
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
				GameInstance->Shutdown();
				bShutdown = true;
				if (GameInstance->IsRooted())
				{
					GameInstance->RemoveFromRoot();
				}
			}
		}

		FAutomationTestBase& Test;
		UGameInstance* GameInstance = nullptr;
		UPGXPSOSubsystem* PSO = nullptr;
		UPGXMessageSubsystem* Msg = nullptr;
		bool bShutdown = false;
	};

	FPGXPSOEntry MakeMaterialEntry(const TCHAR* MatPath, FGameplayTag Context, EPGXVertexFactoryType VF = EPGXVertexFactoryType::StaticMesh, const TCHAR* Label = TEXT("Entry"))
	{
		FPGXPSOEntry Entry;
		Entry.ContextTag = Context;
		Entry.Material = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(MatPath));
		Entry.VertexFactory = VF;
		Entry.Label = Label;
		return Entry;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXPSO_Stabilization_MergeAndContinueAllPaths,
	"PGX.PSO.Stabilization.MergeAndContinueAllPaths",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::ProductFilter)

bool FPGXPSO_Stabilization_MergeAndContinueAllPaths::RunTest(const FString& /*Parameters*/)
{
	PGXPSOStabilizationTestInternal::FScopedPSOInstance Fixture(*this, TEXT("PGXPSOMergeWorld"));
	if (!TestNotNull(TEXT("PSOSubsystem exists"), Fixture.PSO))
	{
		return false;
	}

	UPGXPSOWarmUpConfig* BatchedCfg = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	BatchedCfg->bSaveCacheAfterWarmUp = false;
	BatchedCfg->BatchSize = 1;
	BatchedCfg->BatchDelaySeconds = 0.05f;
	BatchedCfg->ConcurrencyPolicy = EPGXPSOConcurrencyPolicy::MergeAndContinue;
	BatchedCfg->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::DefaultMatPath, TAG_PGX_PSO_Context_Menu.GetTag(), EPGXVertexFactoryType::StaticMesh, TEXT("MenuDefault")));

	UPGXPSOWarmUpConfig* GameplayCfg = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	GameplayCfg->bSaveCacheAfterWarmUp = false;
	GameplayCfg->BatchSize = 1;
	GameplayCfg->BatchDelaySeconds = 0.05f;
	GameplayCfg->ConcurrencyPolicy = EPGXPSOConcurrencyPolicy::MergeAndContinue;
	GameplayCfg->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::GridMatPath, TAG_PGX_PSO_Context_Gameplay.GetTag(), EPGXVertexFactoryType::StaticMesh, TEXT("GameplayGrid")));

	Fixture.PSO->InjectTestConfigForTesting(BatchedCfg);
	Fixture.PSO->InjectTestConfigForTesting(GameplayCfg);

	// 1. Paused + BatchSize > 0 merge
	TestTrue(TEXT("Start batched Menu warm-up"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));
	Fixture.PSO->PauseWarmUp();
	TestEqual(TEXT("Paused state reached"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Paused);
	TestTrue(TEXT("Merge Gameplay while Paused"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Gameplay.GetTag()));
	Fixture.PSO->ResumeWarmUp();
	for (int32 Step = 0; Step < 8 && Fixture.PSO->GetWarmUpState() != EPGXPSOWarmUpState::Complete; ++Step)
	{
		FTSTicker::GetCoreTicker().Tick(0.15f);
	}
	TestEqual(TEXT("Batched + Paused merge reaches Complete"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Complete);
	TestTrue(TEXT("CompletedEntries <= TotalEntries"), Fixture.PSO->GetWarmUpProgress().CompletedEntries <= Fixture.PSO->GetWarmUpProgress().TotalEntries);

	// 2. Compiling + BatchSize == 0 & Paused + BatchSize == 0 merge
	BatchedCfg->BatchSize = 0;
	GameplayCfg->BatchSize = 0;
	TestTrue(TEXT("Start unbatched Menu warm-up"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));
	TestEqual(TEXT("Unbatched immediately enters Compiling"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Compiling);
	TestTrue(TEXT("Merge Gameplay while Compiling"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Gameplay.GetTag()));
	Fixture.PSO->PauseWarmUp();

	UPGXPSOWarmUpConfig* ExtraCfg = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	ExtraCfg->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::DefaultMatPath, TAG_PGX_PSO_Context_Global.GetTag(), EPGXVertexFactoryType::SkeletalMesh, TEXT("GlobalSkel")));
	Fixture.PSO->InjectTestConfigForTesting(ExtraCfg);
	TestTrue(TEXT("Merge Global while Paused with BatchSize==0"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Global.GetTag()));

	Fixture.PSO->ResumeWarmUp();
	for (int32 Step = 0; Step < 5 && Fixture.PSO->GetWarmUpState() != EPGXPSOWarmUpState::Complete; ++Step)
	{
		FTSTicker::GetCoreTicker().Tick(0.15f);
	}
	TestEqual(TEXT("Unbatched Paused merge completes after Resume"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Complete);
	TestEqual(TEXT("All 3 unique entries completed"), Fixture.PSO->GetWarmUpProgress().CompletedEntries, 3);
	TestEqual(TEXT("PercentComplete reaches 1.0"), Fixture.PSO->GetWarmUpProgress().PercentComplete, 1.0f);

	Fixture.PSO->CancelWarmUp();
	TestEqual(TEXT("Cancel resets Progress.TotalEntries"), Fixture.PSO->GetWarmUpProgress().TotalEntries, 0);
	TestEqual(TEXT("Cancel resets Progress.CompletedEntries"), Fixture.PSO->GetWarmUpProgress().CompletedEntries, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXPSO_Stabilization_ReentrantCancelAndRestart,
	"PGX.PSO.Stabilization.ReentrantCancelAndRestart",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::ProductFilter)

bool FPGXPSO_Stabilization_ReentrantCancelAndRestart::RunTest(const FString& /*Parameters*/)
{
	PGXPSOStabilizationTestInternal::FScopedPSOInstance Fixture(*this, TEXT("PGXPSOReentrantWorld"));
	if (!TestNotNull(TEXT("PSOSubsystem exists"), Fixture.PSO))
	{
		return false;
	}

	UPGXPSOWarmUpConfig* Config = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	Config->bSaveCacheAfterWarmUp = false;
	Config->BatchSize = 1;
	Config->BatchDelaySeconds = 0.01f;
	Config->ConcurrencyPolicy = EPGXPSOConcurrencyPolicy::CancelAndRestart;
	Config->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::DefaultMatPath, TAG_PGX_PSO_Context_Menu.GetTag(), EPGXVertexFactoryType::StaticMesh, TEXT("E1")));
	Config->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::GridMatPath, TAG_PGX_PSO_Context_Menu.GetTag(), EPGXVertexFactoryType::StaticMesh, TEXT("E2")));
	Fixture.PSO->InjectTestConfigForTesting(Config);

	int32 SpuriousCompleteCount = 0;
	FDelegateHandle CompleteHandle = Fixture.PSO->OnWarmUpCompleteNative.AddLambda([&SpuriousCompleteCount]()
	{
		SpuriousCompleteCount++;
	});

	// Cancel reentrantly inside OnWarmUpProgressNative
	FDelegateHandle ProgressCancelHandle = Fixture.PSO->OnWarmUpProgressNative.AddLambda([PSO = Fixture.PSO](int32, int32, float)
	{
		PSO->CancelWarmUp();
	});

	TestTrue(TEXT("Start batched warm-up for progress cancel"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));
	FTSTicker::GetCoreTicker().Tick(0.05f);
	TestEqual(TEXT("Reentrant cancel inside progress keeps Idle"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Idle);
	TestEqual(TEXT("No spurious OnWarmUpComplete after reentrant cancel"), SpuriousCompleteCount, 0);

	Fixture.PSO->OnWarmUpProgressNative.Remove(ProgressCancelHandle);

	// Test CancelAndRestart concurrency without recursion overflow
	TestTrue(TEXT("Start first CancelAndRestart run"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));
	TestTrue(TEXT("Restart cleanly while active"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));
	TestEqual(TEXT("Restarted pipeline is active Loading"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Loading);

	Fixture.PSO->OnWarmUpCompleteNative.Remove(CompleteHandle);
	Fixture.PSO->CancelWarmUp();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXPSO_Stabilization_FailedStateAndRetryKeys,
	"PGX.PSO.Stabilization.FailedStateAndRetryKeys",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::ProductFilter)

bool FPGXPSO_Stabilization_FailedStateAndRetryKeys::RunTest(const FString& /*Parameters*/)
{
	PGXPSOStabilizationTestInternal::FScopedPSOInstance Fixture(*this, TEXT("PGXPSOFailWorld"));
	if (!TestNotNull(TEXT("PSOSubsystem exists"), Fixture.PSO) || !TestNotNull(TEXT("MessageSubsystem exists"), Fixture.Msg))
	{
		return false;
	}

	UPGXPSOWarmUpConfig* BadConfig = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	BadConfig->bSaveCacheAfterWarmUp = false;
	BadConfig->BatchSize = 0;

	FPGXPSOEntry BadEntry;
	BadEntry.ContextTag = TAG_PGX_PSO_Context_Menu.GetTag();
	BadEntry.Label = TEXT("BrokenNullMaterial");
	BadEntry.bKeepLoadedAfterPrecache = true;
	BadConfig->Entries.Add(BadEntry);

	FPGXPSOEntry BadVFEntry = PGXPSOStabilizationTestInternal::MakeMaterialEntry(
		PGXPSOStabilizationTestInternal::DefaultMatPath,
		TAG_PGX_PSO_Context_Menu.GetTag(),
		EPGXVertexFactoryType::Custom,
		TEXT("BrokenCustomVF"));
	BadVFEntry.CustomVertexFactoryName = FName(TEXT("FNonExistentPGXVertexFactory_Invalid"));
	BadVFEntry.bKeepLoadedAfterPrecache = true;
	BadConfig->Entries.Add(BadVFEntry);

	Fixture.PSO->InjectTestConfigForTesting(BadConfig);

	int32 CompleteCalls = 0;
	Fixture.PSO->OnWarmUpCompleteNative.AddLambda([&CompleteCalls]() { CompleteCalls++; });

	bool bSawBridgeInactive = false;
	FPGXMessageListenerHandle BridgeHandle = Fixture.Msg->RegisterListener<FPGXBridgeLoadingState>(
		FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Loading.PSO.State")), false),
		[&bSawBridgeInactive](FGameplayTag, const FPGXBridgeLoadingState& Payload)
		{
			if (!Payload.bIsLoading)
			{
				bSawBridgeInactive = true;
			}
		});

	TestTrue(TEXT("Request warm-up with 100% invalid entries returns started"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));
	TestEqual(TEXT("100% failed catalog reaches Failed state instead of Complete"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Failed);
	TestEqual(TEXT("Failed catalog does NOT fire OnWarmUpComplete"), CompleteCalls, 0);
	TestEqual(TEXT("Failed catalog records FailedEntries == 2"), Fixture.PSO->GetWarmUpProgress().FailedEntries, 2);
	TestTrue(TEXT("Bridge reports bIsLoading == false when PSO fails"), bSawBridgeInactive);

	Fixture.Msg->UnregisterListener(BridgeHandle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXPSO_Stabilization_GCSafetyAndObservableRoundTrip,
	"PGX.PSO.Stabilization.GCSafetyAndObservableRoundTrip",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::ProductFilter)

bool FPGXPSO_Stabilization_GCSafetyAndObservableRoundTrip::RunTest(const FString& /*Parameters*/)
{
	PGXPSOStabilizationTestInternal::FScopedPSOInstance Fixture(*this, TEXT("PGXPSOGCWorld"));
	if (!TestNotNull(TEXT("PSOSubsystem exists"), Fixture.PSO))
	{
		return false;
	}

	UPGXPSOWarmUpConfig* TransientCfg = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	TransientCfg->bSaveCacheAfterWarmUp = false;
	TransientCfg->BatchSize = 1;
	TransientCfg->BatchDelaySeconds = 0.05f;
	TransientCfg->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::DefaultMatPath, TAG_PGX_PSO_Context_Gameplay.GetTag(), EPGXVertexFactoryType::StaticMesh, TEXT("GCDefault")));

	Fixture.PSO->InjectTestConfigForTesting(TransientCfg);
	TestTrue(TEXT("Start warm-up holding transient ActiveWarmUpConfig"), Fixture.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Gameplay.GetTag()));

	// Clear from DiscoveredConfigs while still referenced as ActiveWarmUpConfig, then run GC
	Fixture.PSO->ClearTestConfigsForTesting();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

	bool bDirtyWasTrueInsideComplete = false;
	Fixture.PSO->OnWarmUpCompleteNative.AddLambda([PSO = Fixture.PSO, &bDirtyWasTrueInsideComplete]()
	{
		bDirtyWasTrueInsideComplete = PSO->IsCacheDirty();
	});

	for (int32 Step = 0; Step < 6 && Fixture.PSO->GetWarmUpState() != EPGXPSOWarmUpState::Complete; ++Step)
	{
		FTSTicker::GetCoreTicker().Tick(0.15f);
	}
	TestEqual(TEXT("Warm-up survives GC and completes"), Fixture.PSO->GetWarmUpState(), EPGXPSOWarmUpState::Complete);
	TestTrue(TEXT("IsCacheDirty is already true inside OnWarmUpComplete"), bDirtyWasTrueInsideComplete);

	// IPGXObservable JSON serialization + deserialization round-trip
	UPGXPSOWarmUpConfig* Src = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	Src->BatchSize = 7;
	Src->bSaveCacheAfterWarmUp = false;
	const FPGXJsonValue Json = Src->ToJson();

	UPGXPSOWarmUpConfig* Dst = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	Dst->BatchSize = 1;
	Dst->bSaveCacheAfterWarmUp = true;
	const FPGXValidationResult Res = Dst->FromJson(Json);
	TestTrue(TEXT("Valid JSON round-trip succeeds"), Res.bValid);
	TestEqual(TEXT("Round-trip preserves BatchSize"), Dst->BatchSize, 7);
	TestFalse(TEXT("Round-trip preserves bSaveCacheAfterWarmUp"), Dst->bSaveCacheAfterWarmUp);

	FPGXJsonValue Malformed;
	Malformed.JsonString = TEXT("{broken");
	TestFalse(TEXT("Malformed JSON rejected"), Dst->FromJson(Malformed).bValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXPSO_Stabilization_MultiPIEPauseAndRecordingSafety,
	"PGX.PSO.Stabilization.MultiPIEPauseAndRecordingSafety",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::ProductFilter)

bool FPGXPSO_Stabilization_MultiPIEPauseAndRecordingSafety::RunTest(const FString& /*Parameters*/)
{
	PGXPSOStabilizationTestInternal::FScopedPSOInstance ClientA(*this, TEXT("PGXPSOClientA"));
	PGXPSOStabilizationTestInternal::FScopedPSOInstance ClientB(*this, TEXT("PGXPSOClientB"));
	if (!TestNotNull(TEXT("ClientA PSO"), ClientA.PSO) || !TestNotNull(TEXT("ClientB PSO"), ClientB.PSO))
	{
		return false;
	}

	UPGXPSOWarmUpConfig* CfgA = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	CfgA->bSaveCacheAfterWarmUp = false;
	CfgA->BatchSize = 1;
	CfgA->BatchDelaySeconds = 10.0f;
	CfgA->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::DefaultMatPath, TAG_PGX_PSO_Context_Menu.GetTag()));
	ClientA.PSO->InjectTestConfigForTesting(CfgA);

	UPGXPSOWarmUpConfig* CfgB = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	CfgB->bSaveCacheAfterWarmUp = false;
	CfgB->BatchSize = 1;
	CfgB->BatchDelaySeconds = 10.0f;
	CfgB->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::GridMatPath, TAG_PGX_PSO_Context_Menu.GetTag()));
	ClientB.PSO->InjectTestConfigForTesting(CfgB);

	TestTrue(TEXT("ClientA starts"), ClientA.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));
	TestTrue(TEXT("ClientB starts"), ClientB.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Menu.GetTag()));

	ClientA.PSO->PauseWarmUp();
	TestTrue(TEXT("Batching is paused after ClientA pause"), FShaderPipelineCache::IsBatchingPaused());

	// Cancelling ClientB must NOT unpause ClientA's shader cache pause
	ClientB.PSO->CancelWarmUp();
	TestTrue(TEXT("ClientB cancel preserves ClientA batching pause"), FShaderPipelineCache::IsBatchingPaused());

	ClientA.PSO->ResumeWarmUp();
	ClientA.PSO->CancelWarmUp();

#if WITH_EDITOR
	ClientA.PSO->StartRecording(TEXT("Multi../VF:Audit"));
	UPGXPSOWarmUpConfig* MultiVFCfg = NewObject<UPGXPSOWarmUpConfig>(GetTransientPackage(), UPGXPSOWarmUpConfig::StaticClass(), NAME_None, RF_Transient);
	MultiVFCfg->bSaveCacheAfterWarmUp = false;
	MultiVFCfg->BatchSize = 0;
	MultiVFCfg->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::DefaultMatPath, TAG_PGX_PSO_Context_Gameplay.GetTag(), EPGXVertexFactoryType::StaticMesh, TEXT("VF_Static")));
	MultiVFCfg->Entries.Add(PGXPSOStabilizationTestInternal::MakeMaterialEntry(PGXPSOStabilizationTestInternal::DefaultMatPath, TAG_PGX_PSO_Context_Gameplay.GetTag(), EPGXVertexFactoryType::SkeletalMesh, TEXT("VF_Skel")));
	ClientA.PSO->InjectTestConfigForTesting(MultiVFCfg);

	TestTrue(TEXT("Start multi-VF recording warm-up"), ClientA.PSO->RequestWarmUp(TAG_PGX_PSO_Context_Gameplay.GetTag()));
	for (int32 Step = 0; Step < 5 && ClientA.PSO->GetWarmUpState() != EPGXPSOWarmUpState::Complete; ++Step)
	{
		FTSTicker::GetCoreTicker().Tick(0.15f);
	}
	ClientA.PSO->StopRecording();

	const TArray<FPGXPSOEntry> Converted = ClientA.PSO->ConvertRecordingToCatalogEntries(TAG_PGX_PSO_Context_Gameplay.GetTag());
	TestEqual(TEXT("ConvertRecordingToCatalogEntries preserves distinct VertexFactory variants for same material"), Converted.Num(), 2);

	AddExpectedError(TEXT("Rejected path outside ProjectSavedDir"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("ExportRecordingToJson rejects path traversal outside ProjectSavedDir"),
		ClientA.PSO->ExportRecordingToJson(TEXT("../../../../OutsideTraversal.json")));

	TestTrue(TEXT("ExportRecordingToJson accepts sanitized default session path inside Saved"),
		ClientA.PSO->ExportRecordingToJson(TEXT("")));
	ClientA.PSO->ClearRecording();
#endif
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

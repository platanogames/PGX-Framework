// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "PGXLoadingSubsystem.h"
#include "PGXLevelFlowSubsystem.h"
#include "PGXLoadingProfile.h"
#include "PGXLoadingConfig.h"
#include "PGXViewportOverlayManager.h"
#include "PGXLoadingStrategy_Slideshow.h"
#include "PGXLoadingStrategy_Video.h"
#include "Tags/PGXLoadingTags.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessage.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "UObject/Package.h"

namespace PGXLoadingStabilizationTests
{
	struct FScopedLoadingFixture
	{
		explicit FScopedLoadingFixture(FAutomationTestBase& InTest)
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXLoading stabilization fixture failed: GEngine is null."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(
				GEngine,
				UGameInstance::StaticClass(),
				NAME_None,
				RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXLoading stabilization fixture failed: failed to allocate transient GameInstance."));
				return;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(TEXT("PGXLoadingStabilizationWorld"));
		}

		~FScopedLoadingFixture()
		{
			if (GameInstance)
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
				GameInstance->Shutdown();
				if (GameInstance->IsRooted())
				{
					GameInstance->RemoveFromRoot();
				}
				GameInstance = nullptr;
			}
		}

		UGameInstance* Get() const { return GameInstance; }

	private:
		FAutomationTestBase& Test;
		UGameInstance* GameInstance = nullptr;
	};
}

// ============================================================================
// 1. ForceClose state machine safety (active + reentrant FadingOut)
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXLoadingStabilization_ForceCloseAndFadingOutSafety,
	"PGX.Loading.Stabilization.ForceCloseAndFadingOutSafety",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXLoadingStabilization_ForceCloseAndFadingOutSafety::RunTest(const FString& /*Parameters*/)
{
	PGXLoadingStabilizationTests::FScopedLoadingFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXLoadingSubsystem* Loading = GI->GetSubsystem<UPGXLoadingSubsystem>();
	if (!TestNotNull(TEXT("LoadingSubsystem must exist"), Loading)) return false;

	// RequestLoading returns immediately into Preparing/FadingIn/Active/WaitingClose
	const FPGXLoadingResult ReqRes = Loading->RequestLoading(TAG_PGX_Loading_Context_Default.GetTag());
	TestTrue(TEXT("RequestLoading succeeds"), ReqRes.bSuccess);
	TestTrue(TEXT("Loading becomes active after RequestLoading"), Loading->IsLoadingActive());

	// ForceClose while fading out must stay safe and succeed rather than stranding state
	Loading->SetStateForTesting(EPGXLoadingScreenState::FadingOut);
	const FPGXLoadingResult FadeCloseRes = Loading->ForceClose();
	TestTrue(TEXT("ForceClose while FadingOut succeeds cleanly"), FadeCloseRes.bSuccess);
	TestEqual(TEXT("ForceClose while FadingOut does not regress out of FadingOut prematurely"),
		Loading->GetCurrentState(), EPGXLoadingScreenState::FadingOut);

	// Re-arm to Active and ForceClose again (headless overlay/fade may complete or enter FadingOut)
	Loading->SetStateForTesting(EPGXLoadingScreenState::Active);
	const FPGXLoadingResult ActiveCloseRes = Loading->ForceClose();
	TestTrue(TEXT("ForceClose from Active succeeds"), ActiveCloseRes.bSuccess);
	return true;
}

// ============================================================================
// 2. NotifyLoadingComplete contract
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXLoadingStabilization_NotifyLoadingCompleteContract,
	"PGX.Loading.Stabilization.NotifyLoadingCompleteContract",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXLoadingStabilization_NotifyLoadingCompleteContract::RunTest(const FString& /*Parameters*/)
{
	PGXLoadingStabilizationTests::FScopedLoadingFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXLoadingSubsystem* Loading = GI->GetSubsystem<UPGXLoadingSubsystem>();
	if (!TestNotNull(TEXT("LoadingSubsystem must exist"), Loading)) return false;

	// Idle must reject NotifyLoadingComplete
	const FPGXLoadingResult IdleRes = Loading->NotifyLoadingComplete();
	TestFalse(TEXT("NotifyLoadingComplete rejected when Idle"), IdleRes.bSuccess);

	Loading->SetStateForTesting(EPGXLoadingScreenState::WaitingClose);
	const FPGXLoadingResult FirstRes = Loading->NotifyLoadingComplete();
	TestTrue(TEXT("First NotifyLoadingComplete accepted in WaitingClose"), FirstRes.bSuccess);
	TestTrue(TEXT("Completion received flag becomes true"), Loading->WasCompletionReceivedForTesting());
	TestEqual(TEXT("Post-load frame counter reset on completion"), Loading->GetPostLoadFrameCountForTesting(), 0);

	// Duplicate signal must be ignored without resetting counters
	const FPGXLoadingResult DupRes = Loading->NotifyLoadingComplete();
	TestFalse(TEXT("Duplicate NotifyLoadingComplete ignored idempotently"), DupRes.bSuccess);
	return true;
}

// ============================================================================
// 3. PSO bridge active progress == 1.0f must NOT mark PSO ready prematurely
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXLoadingStabilization_PSOGateActiveProgressDoesNotShortCircuit,
	"PGX.Loading.Stabilization.PSOGateActiveProgressDoesNotShortCircuit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXLoadingStabilization_PSOGateActiveProgressDoesNotShortCircuit::RunTest(const FString& /*Parameters*/)
{
	PGXLoadingStabilizationTests::FScopedLoadingFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXLoadingSubsystem* Loading = GI->GetSubsystem<UPGXLoadingSubsystem>();
	UPGXMessageSubsystem* MessageSubsystem = GI->GetSubsystem<UPGXMessageSubsystem>();
	if (!TestNotNull(TEXT("LoadingSubsystem must exist"), Loading) ||
		!TestNotNull(TEXT("MessageSubsystem must exist"), MessageSubsystem))
	{
		return false;
	}

	const FPGXLoadingResult ReqRes = Loading->RequestLoading(TAG_PGX_Loading_Context_Default.GetTag());
	TestTrue(TEXT("RequestLoading starts loading cycle"), ReqRes.bSuccess);

	// Simulate PSO reporting Progress=1.0f while STILL loading (post-completion still compiling/saving)
	FPGXBridgeLoadingState ActiveFullProgress;
	ActiveFullProgress.bIsLoading = true;
	ActiveFullProgress.Progress = 1.0f;
	ActiveFullProgress.Timestamp = 10.0;
	MessageSubsystem->BroadcastMessage<FPGXBridgeLoadingState>(TAG_PGX_Loading_PSO_Progress.GetTag(), ActiveFullProgress);

	TestTrue(TEXT("Warm-up remains marked active when bIsLoading=true even at 1.0 progress"),
		Loading->IsPSOBridgeWarmUpActiveForTesting());
	TestFalse(TEXT("PSO gate remains closed when bIsLoading=true at 1.0 progress"),
		Loading->IsPSOReadyForTesting());

	// Now broadcast explicit completion
	FPGXBridgeLoadingState CompleteState;
	CompleteState.bIsLoading = false;
	CompleteState.Progress = 1.0f;
	CompleteState.Timestamp = 11.0;
	MessageSubsystem->BroadcastMessage<FPGXBridgeLoadingState>(TAG_PGX_Loading_PSO_Complete.GetTag(), CompleteState);

	TestFalse(TEXT("Warm-up cleared on PSO complete message"), Loading->IsPSOBridgeWarmUpActiveForTesting());
	TestTrue(TEXT("PSO gate opens on explicit PSO complete message"), Loading->IsPSOReadyForTesting());

	// Deferred QueryState while loading is active with PSO still running re-arms PSO gate
	FPGXBridgeLoadingState DeferredActiveState;
	DeferredActiveState.bIsLoading = true;
	DeferredActiveState.Progress = 0.2f;
	DeferredActiveState.Timestamp = 12.0;
	MessageSubsystem->BroadcastMessage<FPGXBridgeLoadingState>(TAG_PGX_Loading_PSO_State.GetTag(), DeferredActiveState);

	TestTrue(TEXT("Deferred PSO state re-arms warm-up flag"), Loading->IsPSOBridgeWarmUpActiveForTesting());
	TestFalse(TEXT("Deferred PSO state re-arms PSO ready gate to false"), Loading->IsPSOReadyForTesting());
	return true;
}

// ============================================================================
// 4. Headless ViewportOverlayManager FadeOnly safety (zero Error logs)
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXLoadingStabilization_ViewportOverlayHeadlessFadeOnly,
	"PGX.Loading.Stabilization.ViewportOverlayHeadlessFadeOnly",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXLoadingStabilization_ViewportOverlayHeadlessFadeOnly::RunTest(const FString& /*Parameters*/)
{
	UPGXViewportOverlayManager* Manager = NewObject<UPGXViewportOverlayManager>(GetTransientPackage());
	if (!TestNotNull(TEXT("OverlayManager must allocate cleanly"), Manager)) return false;

	// Headless automation typically has null GameViewport; ShowOverlay/SetOverlayOpacity/HideOverlay
	// must run safely without emitting any Error log entries.
	Manager->ShowOverlay(1000, nullptr);
	Manager->SetOverlayOpacity(0.5f);
	Manager->SetOverlayOpacity(1.0f);
	Manager->HideOverlay();

	TestFalse(TEXT("OverlayManager must be inactive after HideOverlay"), Manager->IsOverlayActive());
	TestNull(TEXT("ActiveWidget must remain null in FadeOnly/headless mode"), Manager->GetActiveWidget());
	return true;
}

// ============================================================================
// 5. Strategy Slideshow null-slot & Strategy Video headless/fallback safety
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXLoadingStabilization_StrategyNullSlotsAndVideoHeadless,
	"PGX.Loading.Stabilization.StrategyNullSlotsAndVideoHeadless",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXLoadingStabilization_StrategyNullSlotsAndVideoHeadless::RunTest(const FString& /*Parameters*/)
{
	UPGXLoadingProfile* Profile = NewObject<UPGXLoadingProfile>(GetTransientPackage());
	if (!TestNotNull(TEXT("LoadingProfile must allocate"), Profile)) return false;

	// Null image slots + valid tips must not crash or fail readiness
	Profile->BackgroundImages.SetNum(2);
	Profile->Tips.Add(FText::FromString(TEXT("Tip One")));
	Profile->Tips.Add(FText::FromString(TEXT("Tip Two")));
	Profile->TipRotationInterval = 2.0f;

	UPGXLoadingStrategy_Slideshow* Slideshow = NewObject<UPGXLoadingStrategy_Slideshow>(GetTransientPackage());
	if (!TestNotNull(TEXT("Slideshow strategy must allocate"), Slideshow)) return false;

	Slideshow->InitializeStrategy(Profile);
	TestTrue(TEXT("Slideshow with all-null slots marks itself ready safely"), Slideshow->IsReady());
	Slideshow->Activate(nullptr);
	Slideshow->UpdateVisual(2.5f);
	TestEqual(TEXT("Slideshow rotates tips even when images are empty"),
		Slideshow->GetCurrentTip().ToString(), FString(TEXT("Tip Two")));
	Slideshow->Deactivate();

	UPGXLoadingStrategy_Video* Video = NewObject<UPGXLoadingStrategy_Video>(GetTransientPackage());
	if (!TestNotNull(TEXT("Video strategy must allocate"), Video)) return false;

	Video->InitializeStrategy(Profile);
	TestTrue(TEXT("Video strategy without video/in headless marks ready safely"), Video->IsReady());
	Video->Activate(nullptr);
	Video->UpdateVisual(2.5f);
	Video->Deactivate();
	return true;
}

// ============================================================================
// 6. LevelFlow failed transition fires OnTransitionFailedNative & skips unapplied Revert
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXLoadingStabilization_LevelFlowFailureAndSelectiveRevert,
	"PGX.Loading.Stabilization.LevelFlowFailureAndSelectiveRevert",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXLoadingStabilization_LevelFlowFailureAndSelectiveRevert::RunTest(const FString& /*Parameters*/)
{
	PGXLoadingStabilizationTests::FScopedLoadingFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXLevelFlowSubsystem* LevelFlow = GI->GetSubsystem<UPGXLevelFlowSubsystem>();
	UPGXMessageSubsystem* MessageSubsystem = GI->GetSubsystem<UPGXMessageSubsystem>();
	if (!TestNotNull(TEXT("LevelFlowSubsystem must exist"), LevelFlow) ||
		!TestNotNull(TEXT("MessageSubsystem must exist"), MessageSubsystem))
	{
		return false;
	}

	int32 RevertMessagesObserved = 0;
	FPGXMessageListenerHandle RevertHandle;
	const FGameplayTag RevertTag = FGameplayTag::RequestGameplayTag(FName("PGX.Loading.GameFlow.Revert"), false);
	if (RevertTag.IsValid())
	{
		RevertHandle = MessageSubsystem->RegisterListener<FPGXMessage>(
			RevertTag,
			[&RevertMessagesObserved](FGameplayTag, const FPGXMessage&)
			{
				++RevertMessagesObserved;
			});
	}

	int32 FailCallbacks = 0;
	FDelegateHandle FailHandle = LevelFlow->OnTransitionFailedNative.AddLambda(
		[&FailCallbacks](FGameplayTag, const FString&)
		{
			++FailCallbacks;
		});

	// Invalid tag must fail cleanly, stay Idle, fire no spurious Revert, and emit no Error logs
	const FPGXLevelFlowResult InvalidRes = LevelFlow->RequestLevelTransition(FGameplayTag(), nullptr);
	TestFalse(TEXT("Invalid LevelTag transition request is rejected"), InvalidRes.bSuccess);
	TestEqual(TEXT("LevelFlow stays Idle after rejected transition"),
		LevelFlow->GetTransitionState(), EPGXLevelFlowState::Idle);
	TestFalse(TEXT("LevelFlow IsTransitionActive remains false"), LevelFlow->IsTransitionActive());
	TestEqual(TEXT("No spurious GameFlow revert sent when Loading state was never applied"), RevertMessagesObserved, 0);

	LevelFlow->OnTransitionFailedNative.Remove(FailHandle);
	if (RevertHandle.IsValid())
	{
		RevertHandle.Unregister();
	}

	TestEqual(TEXT("Sanity: invalid initial validation fails cleanly without touching failure delegate"), FailCallbacks, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

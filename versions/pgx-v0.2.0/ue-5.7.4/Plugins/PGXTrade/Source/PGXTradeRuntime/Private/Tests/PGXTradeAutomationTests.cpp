// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Observability/PGXObservable.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXTradeBlueprintLibrary.h"
#include "PGXTradeConfig.h"
#include "PGXTradeSettings.h"
#include "PGXTradeSubsystem.h"
#include "PGXTradeTestUtility.h"
#include "Tags/PGXTradeTags.h"

namespace PGXTradeAutomationTestsInternal
{
#define PGX_TRADE_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	struct FScopedGameInstanceFixture
	{
		explicit FScopedGameInstanceFixture(FAutomationTestBase& InTest, const TCHAR* WorldName = TEXT("PGXTradeAutomationWorld"))
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXTrade automation setup failed: engine is unavailable."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXTrade automation setup failed: could not create transient GameInstance."));
				return;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(WorldName);
			if (!GameInstance->GetWorld())
			{
				Test.AddError(TEXT("PGXTrade automation setup failed: standalone GameInstance has no World."));
			}
		}

		~FScopedGameInstanceFixture()
		{
			Shutdown();
		}

		void Shutdown()
		{
			if (!GameInstance || bShutdown)
			{
				return;
			}

			const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
			GameInstance->Shutdown();
			bShutdown = true;
			if (GameInstance->IsRooted())
			{
				GameInstance->RemoveFromRoot();
			}
			GameInstance = nullptr;
		}

		FScopedGameInstanceFixture(const FScopedGameInstanceFixture&) = delete;
		FScopedGameInstanceFixture& operator=(const FScopedGameInstanceFixture&) = delete;

		UWorld* GetWorld() const { return GameInstance ? GameInstance->GetWorld() : nullptr; }

	private:
		FAutomationTestBase& Test;
		UGameInstance* GameInstance = nullptr;
		bool bShutdown = false;
	};

	static void ForwardIssues(FAutomationTestBase& Test, const TArray<FString>& OutIssues)
	{
		for (const FString& Issue : OutIssues)
		{
			if (Issue.StartsWith(TEXT("[FAIL]")) || Issue.Contains(TEXT("FAIL:")))
			{
				Test.AddError(Issue);
			}
			else
			{
				Test.AddInfo(Issue);
			}
		}
	}

	template <typename FuncType>
	static bool RunWorldBackedTest(FAutomationTestBase& Test, FuncType Func)
	{
		FScopedGameInstanceFixture Fixture(Test);
		UWorld* World = Fixture.GetWorld();
		if (!World)
		{
			return false;
		}
		TArray<FString> OutIssues;
		const bool bPassed = Func(World, OutIssues);
		ForwardIssues(Test, OutIssues);
		return bPassed;
	}

	static FPGXTradeOfferRequest MakeValidRequest(FPGXTradeActorId Seller, FPGXTradeActorId Buyer, float OfferedUnit = 10.0f, int32 OfferedQty = 2, float RequestedUnit = 20.0f, int32 RequestedQty = 1)
	{
		FPGXTradeOfferRequest Req;
		Req.SellerActorId = Seller;
		Req.BuyerActorId = Buyer;
		Req.SourceTag = TAG_PGX_Trade_Source_Automation.GetTag();
		Req.ExpirationSeconds = 30.0f;

		FPGXTradeGood Off;
		Off.GoodTag = TAG_PGX_Trade_Good_Item.GetTag();
		Off.Quantity = OfferedQty;
		Off.UnitValue = OfferedUnit;
		Req.OfferedGoods.Add(Off);

		FPGXTradeGood Want;
		Want.GoodTag = TAG_PGX_Trade_Good_Information.GetTag();
		Want.Type = EPGXTradeGoodType::Information;
		Want.Quantity = RequestedQty;
		Want.UnitValue = RequestedUnit;
		Req.RequestedGoods.Add(Want);
		return Req;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_SubsystemInitializeAutomationTest,
	"PGX.Trade.SubsystemInitialize", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_SubsystemInitializeAutomationTest::RunTest(const FString& /*Parameters*/)
{
	return PGXTradeAutomationTestsInternal::RunWorldBackedTest(*this, &UPGXTradeTestUtility::SubsystemInitializeTest);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_ConfigDefaultsAutomationTest,
	"PGX.Trade.ConfigDefaults", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_ConfigDefaultsAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	UObject* Context = GEngine;
	const bool bPassed = UPGXTradeTestUtility::ConfigDefaultsTest(Context, OutIssues);
	PGXTradeAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_ActorRegistrationAutomationTest,
	"PGX.Trade.ActorRegistration", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_ActorRegistrationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	return PGXTradeAutomationTestsInternal::RunWorldBackedTest(*this, &UPGXTradeTestUtility::ActorRegistrationTest);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_OfferLifecycleAutomationTest,
	"PGX.Trade.OfferLifecycle", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_OfferLifecycleAutomationTest::RunTest(const FString& /*Parameters*/)
{
	return PGXTradeAutomationTestsInternal::RunWorldBackedTest(*this, &UPGXTradeTestUtility::OfferLifecycleTest);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_ReputationReasonGuardAutomationTest,
	"PGX.Trade.ReputationReasonGuard", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_ReputationReasonGuardAutomationTest::RunTest(const FString& /*Parameters*/)
{
	return PGXTradeAutomationTestsInternal::RunWorldBackedTest(*this, &UPGXTradeTestUtility::ReputationReasonGuardTest);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_InformationFreshnessAutomationTest,
	"PGX.Trade.InformationFreshness", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_InformationFreshnessAutomationTest::RunTest(const FString& /*Parameters*/)
{
	return PGXTradeAutomationTestsInternal::RunWorldBackedTest(*this, &UPGXTradeTestUtility::InformationFreshnessTest);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_NativeTagsRegisteredAutomationTest,
	"PGX.Trade.NativeTagsRegistered", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_NativeTagsRegisteredAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	UObject* Context = GEngine;
	const bool bPassed = UPGXTradeTestUtility::NativeTagsRegisteredTest(Context, OutIssues);
	PGXTradeAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_ObservableConfigSchemaAutomationTest,
	"PGX.Trade.ObservableConfigSchema", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_ObservableConfigSchemaAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	UObject* Context = GEngine;
	const bool bPassed = UPGXTradeTestUtility::ObservableConfigSchemaTest(Context, OutIssues);
	PGXTradeAutomationTestsInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_ValidateAllAutomationTest,
	"PGX.Trade.ValidateAll", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_ValidateAllAutomationTest::RunTest(const FString& /*Parameters*/)
{
	return PGXTradeAutomationTestsInternal::RunWorldBackedTest(*this, &UPGXTradeTestUtility::ValidateAll);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_StabilizationOfferTransitionsAndIdsTest,
	"PGX.Trade.Stabilization.OfferTransitionsAndIds", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_StabilizationOfferTransitionsAndIdsTest::RunTest(const FString& /*Parameters*/)
{
	PGXTradeAutomationTestsInternal::FScopedGameInstanceFixture Fixture(*this, TEXT("PGXTrade_TransitionsWorld"));
	UWorld* World = Fixture.GetWorld();
	UPGXTradeSubsystem* Trade = World ? UPGXTradeBlueprintLibrary::GetTradeSubsystem(World) : nullptr;
	if (!World || !Trade)
	{
		return false;
	}

	// RegisterActor with empty ID must populate Result.ActorId
	FPGXTradeActorRecord SellerIn;
	SellerIn.ActorTag = TAG_PGX_Trade_Actor_Project.GetTag();
	SellerIn.DisplayName = FText::FromString(TEXT("Seller"));
	FPGXTradeActorRecord BuyerIn;
	BuyerIn.ActorTag = TAG_PGX_Trade_Actor_Individual.GetTag();
	BuyerIn.DisplayName = FText::FromString(TEXT("Buyer"));

	const FPGXTradeResult RegSeller = Trade->RegisterActor(SellerIn);
	const FPGXTradeResult RegBuyer = Trade->RegisterActor(BuyerIn);
	TestTrue(TEXT("Auto-generated Seller ActorId returned in Result.ActorId"), RegSeller.bSuccess && RegSeller.ActorId.IsValid());
	TestTrue(TEXT("Auto-generated Buyer ActorId returned in Result.ActorId"), RegBuyer.bSuccess && RegBuyer.ActorId.IsValid());

	// OutOffer reset cleanly on failure
	FPGXTradeOffer PollutedOffer;
	PollutedOffer.OfferId = FPGXTradeOfferId::NewId();
	FPGXTradeOfferRequest BadReq;
	const FPGXTradeResult FailCreate = Trade->CreateOffer(BadReq, PollutedOffer);
	TestFalse(TEXT("Invalid CreateOffer fails"), FailCreate.bSuccess);
	TestFalse(TEXT("CreateOffer resets OutOffer on failure"), PollutedOffer.OfferId.IsValid());

	// RejectOffer & ExpireOffer & CancelOffer return bSuccess == true with valid TransactionId
	const FPGXTradeOfferRequest ValidReq = PGXTradeAutomationTestsInternal::MakeValidRequest(RegSeller.ActorId, RegBuyer.ActorId);
	FPGXTradeOffer OfferA, OfferB, OfferC;
	TestTrue(TEXT("OfferA created"), Trade->CreateOffer(ValidReq, OfferA).bSuccess);
	TestTrue(TEXT("OfferB created"), Trade->CreateOffer(ValidReq, OfferB).bSuccess);
	TestTrue(TEXT("OfferC created"), Trade->CreateOffer(ValidReq, OfferC).bSuccess);

	const FPGXTradeResult RejectRes = Trade->RejectOffer(OfferA.OfferId, TAG_PGX_Trade_Source_Automation.GetTag());
	TestTrue(TEXT("RejectOffer succeeds with bSuccess=true"), RejectRes.bSuccess);
	TestTrue(TEXT("RejectOffer returns valid TransactionId"), RejectRes.TransactionId.IsValid());
	FPGXTradeOffer AfterReject;
	TestTrue(TEXT("OfferA found"), Trade->FindOffer(OfferA.OfferId, AfterReject) && AfterReject.State == EPGXTradeOfferState::Rejected);
	const FPGXTradeResult SecondReject = Trade->RejectOffer(OfferA.OfferId, TAG_PGX_Trade_Source_Automation.GetTag());
	TestFalse(TEXT("Second RejectOffer fails"), SecondReject.bSuccess);
	TestTrue(TEXT("Second RejectOffer returns InvalidState"), SecondReject.Code == EPGXTradeResultCode::InvalidState);

	const FPGXTradeResult ExpireRes = Trade->ExpireOffer(OfferB.OfferId, TAG_PGX_Trade_Reason_Expired.GetTag());
	TestTrue(TEXT("ExpireOffer succeeds with bSuccess=true"), ExpireRes.bSuccess && ExpireRes.TransactionId.IsValid());
	const FPGXTradeResult CancelRes = Trade->CancelOffer(OfferC.OfferId, TAG_PGX_Trade_Reason_Cancelled.GetTag());
	TestTrue(TEXT("CancelOffer succeeds with bSuccess=true"), CancelRes.bSuccess && CancelRes.TransactionId.IsValid());
	TestEqual(TEXT("All 3 terminal transitions recorded"), Trade->GetTransactionCount(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_StabilizationClockExpirationAndAvailabilityTest,
	"PGX.Trade.Stabilization.ClockExpirationAndAvailability", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_StabilizationClockExpirationAndAvailabilityTest::RunTest(const FString& /*Parameters*/)
{
	PGXTradeAutomationTestsInternal::FScopedGameInstanceFixture Fixture(*this, TEXT("PGXTrade_ClockWorld"));
	UWorld* World = Fixture.GetWorld();
	UPGXTradeSubsystem* Trade = World ? UPGXTradeBlueprintLibrary::GetTradeSubsystem(World) : nullptr;
	if (!World || !Trade)
	{
		return false;
	}

	FPGXTradeActorRecord Seller, Buyer;
	Seller.ActorTag = TAG_PGX_Trade_Actor_Project.GetTag();
	Buyer.ActorTag = TAG_PGX_Trade_Actor_Individual.GetTag();
	const FPGXTradeResult SRes = Trade->RegisterActor(Seller);
	const FPGXTradeResult BRes = Trade->RegisterActor(Buyer);

	FPGXTradeOfferRequest Req = PGXTradeAutomationTestsInternal::MakeValidRequest(SRes.ActorId, BRes.ActorId);
	Req.ExpirationSeconds = 10.0f;

	FPGXTradeOffer Offer;
	TestTrue(TEXT("Expiring offer created"), Trade->CreateOffer(Req, Offer).bSuccess);
	TestTrue(TEXT("Offer accepted before expiration"), Trade->AcceptOffer(Offer.OfferId, TAG_PGX_Trade_Source_Automation.GetTag()).bSuccess);

	// Advance monotonic clock past expiration
	Trade->AdvanceClockForTesting(15.0);
	const FPGXTradeResult LateComplete = Trade->CompleteOffer(Offer.OfferId, TAG_PGX_Trade_Reason_Completed.GetTag());
	TestFalse(TEXT("CompleteOffer fails after expiration"), LateComplete.bSuccess);
	TestTrue(TEXT("Late CompleteOffer reports Expired"), LateComplete.Code == EPGXTradeResultCode::Expired);
	TestTrue(TEXT("Late CompleteOffer records expiration TransactionId"), LateComplete.TransactionId.IsValid());

	// Actor availability guard & UnregisterActor cancellation
	FPGXTradeOffer PendingOffer;
	TestTrue(TEXT("Pending offer created"), Trade->CreateOffer(Req, PendingOffer).bSuccess);
	TestTrue(TEXT("Set availability false"), Trade->SetActorAvailability(BRes.ActorId, false).bSuccess);
	TestFalse(TEXT("AcceptOffer blocked while participant unavailable"), Trade->AcceptOffer(PendingOffer.OfferId, TAG_PGX_Trade_Source_Automation.GetTag()).bSuccess);
	TestTrue(TEXT("UnregisterActor cancels open offers cleanly"), Trade->UnregisterActor(BRes.ActorId).bSuccess);
	FPGXTradeOffer PostUnreg;
	TestTrue(TEXT("Offer transitioned to Cancelled after participant unregistered"), Trade->FindOffer(PendingOffer.OfferId, PostUnreg) && PostUnreg.State == EPGXTradeOfferState::Cancelled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_StabilizationArithmeticReputationPromisesTest,
	"PGX.Trade.Stabilization.ArithmeticReputationPromises", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_StabilizationArithmeticReputationPromisesTest::RunTest(const FString& /*Parameters*/)
{
	PGXTradeAutomationTestsInternal::FScopedGameInstanceFixture Fixture(*this, TEXT("PGXTrade_MathWorld"));
	UWorld* World = Fixture.GetWorld();
	UPGXTradeSubsystem* Trade = World ? UPGXTradeBlueprintLibrary::GetTradeSubsystem(World) : nullptr;
	if (!World || !Trade)
	{
		return false;
	}

	FPGXTradeActorRecord Seller, Buyer;
	Seller.ActorTag = TAG_PGX_Trade_Actor_Project.GetTag();
	Buyer.ActorTag = TAG_PGX_Trade_Actor_Individual.GetTag();
	const FPGXTradeResult SRes = Trade->RegisterActor(Seller);
	const FPGXTradeResult BRes = Trade->RegisterActor(Buyer);

	// 0 offered vs 0.25 requested must NOT be marked fair
	FPGXTradeOfferRequest GiftReq = PGXTradeAutomationTestsInternal::MakeValidRequest(SRes.ActorId, BRes.ActorId, 0.0f, 1, 0.25f, 1);
	FPGXTradeValueBreakdown GiftBreakdown;
	TestTrue(TEXT("Gift offer evaluation succeeds"), Trade->EvaluateOffer(GiftReq, GiftBreakdown).bSuccess);
	TestFalse(TEXT("One-sided 0 vs 0.25 is NOT fair"), GiftBreakdown.bIsFair);

	GiftReq.bRequireFairTrade = true;
	FPGXTradeOffer UnusedOffer;
	TestFalse(TEXT("CreateOffer with bRequireFairTrade rejects unfair offer"), Trade->CreateOffer(GiftReq, UnusedOffer).bSuccess);

	// Overflow protection (FLT_MAX * 2)
	FPGXTradeOfferRequest OverflowReq = PGXTradeAutomationTestsInternal::MakeValidRequest(SRes.ActorId, BRes.ActorId, FLT_MAX, 2, 10.0f, 1);
	FPGXTradeValueBreakdown OverflowBreakdown;
	TestFalse(TEXT("EvaluateOffer rejects float overflow"), Trade->EvaluateOffer(OverflowReq, OverflowBreakdown).bSuccess);

	// Wash trade & NaN UnitValue rejection
	FPGXTradeOfferRequest WashReq = PGXTradeAutomationTestsInternal::MakeValidRequest(SRes.ActorId, BRes.ActorId);
	WashReq.RequestedGoods[0].GoodTag = WashReq.OfferedGoods[0].GoodTag;
	TestFalse(TEXT("Wash trade same GoodTag on both sides rejected"), WashReq.IsValid());

	const float NaNVal = FMath::Sqrt(-1.0f);
	TestFalse(TEXT("Self reputation delta rejected"), Trade->ApplyReputationDelta(SRes.ActorId, SRes.ActorId, 5.0f, 5.0f, TAG_PGX_Trade_Source_Automation.GetTag()).bSuccess);
	TestFalse(TEXT("Zero (0,0) reputation delta rejected"), Trade->ApplyReputationDelta(SRes.ActorId, BRes.ActorId, 0.0f, 0.0f, TAG_PGX_Trade_Source_Automation.GetTag()).bSuccess);
	TestFalse(TEXT("NaN reputation delta rejected"), Trade->ApplyReputationDelta(SRes.ActorId, BRes.ActorId, NaNVal, 1.0f, TAG_PGX_Trade_Source_Automation.GetTag()).bSuccess);

	// Information Expired forces freshness to 0.0
	TestTrue(TEXT("Acquire Expired information succeeds"), Trade->AcquireInformation(TAG_PGX_Trade_Information_Test.GetTag(), EPGXInformationReliability::Expired, 1.0f, TAG_PGX_Trade_Source_Automation.GetTag()).bSuccess);
	FPGXTradeInformationState InfoState;
	TestTrue(TEXT("Expired information freshness clamped to 0"), Trade->GetInformationState(TAG_PGX_Trade_Information_Test.GetTag(), InfoState) && FMath::IsNearlyEqual(InfoState.Freshness, 0.0f));

	// Promise validation & transitions
	FPGXTradePromise Promise;
	Promise.PromiseId = FGuid::NewGuid();
	Promise.OwingActorId = SRes.ActorId;
	Promise.OwedActorId = BRes.ActorId;
	Promise.PromiseTag = TAG_PGX_Trade_Promise_Generic.GetTag();
	Promise.State = EPGXTradePromiseState::Broken;
	TestFalse(TEXT("Non-Pending initial promise rejected"), Trade->RegisterPromise(Promise).bSuccess);

	Promise.State = EPGXTradePromiseState::Pending;
	TestTrue(TEXT("Valid Pending promise registered"), Trade->RegisterPromise(Promise).bSuccess);
	TestFalse(TEXT("Duplicate PromiseId rejected"), Trade->RegisterPromise(Promise).bSuccess);
	TestTrue(TEXT("ResolvePromise Pending->Honored succeeds"), Trade->ResolvePromise(Promise.PromiseId, EPGXTradePromiseState::Honored, TAG_PGX_Trade_Reason_Completed.GetTag()).bSuccess);
	TestFalse(TEXT("Double ResolvePromise fails"), Trade->ResolvePromise(Promise.PromiseId, EPGXTradePromiseState::Broken, TAG_PGX_Trade_Source_Automation.GetTag()).bSuccess);

	// Deinitialize sets NotInitialized on all mutators
	Trade->Deinitialize();
	const FPGXTradeResult PostDeinit = Trade->AcquireInformation(TAG_PGX_Trade_Information_Test.GetTag(), EPGXInformationReliability::Trusted, 1.0f, TAG_PGX_Trade_Source_Automation.GetTag());
	TestFalse(TEXT("Post-Deinitialize AcquireInformation fails"), PostDeinit.bSuccess);
	TestTrue(TEXT("Post-Deinitialize AcquireInformation returns NotInitialized"), PostDeinit.Code == EPGXTradeResultCode::NotInitialized);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXTrade_StabilizationObservabilityAndValidationBridgeTest,
	"PGX.Trade.Stabilization.ObservabilityAndValidationBridge", PGX_TRADE_AUTOMATION_FLAGS)
bool FPGXTrade_StabilizationObservabilityAndValidationBridgeTest::RunTest(const FString& /*Parameters*/)
{
	// Registry check
	TestEqual(TEXT("UPGXTradeConfig registered in FPGXObservabilityRegistry"),
		FPGXObservabilityRegistry::FindClassByTypeName(TEXT("PGXTradeConfig")), UPGXTradeConfig::StaticClass());
	TestTrue(TEXT("UPGXTradeSettings implements IPGXObservable"),
		UPGXTradeSettings::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	TestTrue(TEXT("UPGXTradeSubsystem implements IPGXObservable"),
		UPGXTradeSubsystem::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	TestTrue(TEXT("UPGXTradeSubsystem inherits UPGXGameInstanceSubsystem"),
		UPGXTradeSubsystem::StaticClass()->GetSuperClass() && UPGXTradeSubsystem::StaticClass()->GetSuperClass()->GetName() == TEXT("PGXGameInstanceSubsystem"));

	UPGXTradeConfig* Config = NewObject<UPGXTradeConfig>(GetTransientPackage(), UPGXTradeConfig::StaticClass(), NAME_None, RF_Transient);
	Config->FairTradeTolerance = 0.4f;
	Config->MinReputation = -80.0f;
	Config->MaxReputation = 90.0f;
	const FPGXJsonValue Json = Config->ToJson();

	UPGXTradeConfig* Restored = NewObject<UPGXTradeConfig>(GetTransientPackage(), UPGXTradeConfig::StaticClass(), NAME_None, RF_Transient);
	const FPGXValidationResult Ok = Restored->FromJson(Json);
	TestTrue(TEXT("Config FromJson applies valid changes"), Ok.bValid && FMath::IsNearlyEqual(Restored->FairTradeTolerance, 0.4f) && FMath::IsNearlyEqual(Restored->MaxReputation, 90.0f));

	FPGXJsonValue BrokenJson;
	BrokenJson.JsonString = TEXT("{broken");
	TestFalse(TEXT("Malformed JSON rejected"), Restored->FromJson(BrokenJson).bValid);

	FPGXJsonValue BadRangeJson;
	BadRangeJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXTradeConfig\",\"version\":\"1.0\"},\"data\":{\"MinReputation\":50,\"MaxReputation\":-50}}");
	TestFalse(TEXT("Inverted MinReputation>MaxReputation rejected in FromJson"), Restored->FromJson(BadRangeJson).bValid);

	// ToValidationResult clean enum name check
	const FPGXTradeResult ErrRes = FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Not ready"));
	const FPGXValidationResult ValRes = UPGXTradeBlueprintLibrary::ResultToValidationResult(ErrRes);
	TestFalse(TEXT("Mapped validation failure is invalid"), ValRes.bValid);
	TestTrue(TEXT("Validation error code has no EPGXTradeResultCode:: prefix"),
		ValRes.Errors.Num() == 1 && ValRes.Errors[0].Code == FName(TEXT("NotInitialized")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

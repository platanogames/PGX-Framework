// Copyright PGX Framework. All Rights Reserved.

#include "PGXTradeSubsystem.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Logging/PGXLogMacros.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Observability/PGXCoreObservability.h"
#include "PGXTradeConfig.h"
#include "PGXTradeRuntime.h"
#include "PGXTradeSettings.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Tags/PGXTradeTags.h"
#include "Utils/PGXConfigResolution.h"

void UPGXTradeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UPGXMessageSubsystem>();

	SessionStartMonotonicSeconds = FPlatformTime::Seconds();
	TestClockOffsetSeconds = 0.0;
	bInitialized = true;

	const UPGXTradeSettings* Settings = GetDefault<UPGXTradeSettings>();
	UPGXTradeConfig* CandidateConfig = Settings
		? PGX::ResolveSingleConfig<UPGXTradeConfig>(Settings->ActiveConfig, TEXT("Trade"))
		: nullptr;
	if (CandidateConfig && !CandidateConfig->IsPolicyValid())
	{
		UE_LOG(LogPGXTrade, Warning, TEXT("UPGXTradeSubsystem: Resolved config '%s' failed IsPolicyValid(); falling back to defaults."),
			*CandidateConfig->GetName());
		ResolvedConfig = nullptr;
	}
	else
	{
		ResolvedConfig = CandidateConfig;
	}

	PGX_LOG_INFO(LogPGXTrade, TEXT("UPGXTradeSubsystem: Initialized. Actors=%d Offers=%d Config=%s"),
		Actors.Num(), Offers.Num(), ResolvedConfig ? *ResolvedConfig->GetName() : TEXT("(none)"));
}

void UPGXTradeSubsystem::Deinitialize()
{
	ResetRuntimeState();
	ResolvedConfig = nullptr;
	bInitialized = false;
	UE_LOG(LogPGXTrade, Log, TEXT("UPGXTradeSubsystem: Deinitialized."));
	Super::Deinitialize();
}

void UPGXTradeSubsystem::ResetRuntimeState()
{
	Actors.Reset();
	Offers.Reset();
	Transactions.Reset();
	ReputationStates.Reset();
	InformationStates.Reset();
	Promises.Reset();
	TestClockOffsetSeconds = 0.0;
}

bool UPGXTradeSubsystem::HasMutationAuthority() const
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UWorld* World = GI->GetWorld())
		{
			return World->GetNetMode() != NM_Client;
		}
	}
	return true;
}

bool UPGXTradeSubsystem::IsVerboseLoggingEnabled() const
{
	const UPGXTradeSettings* Settings = GetDefault<UPGXTradeSettings>();
	return Settings && Settings->bVerboseLogging;
}

FPGXTradeResult UPGXTradeSubsystem::RegisterActor(FPGXTradeActorRecord Actor)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to register trade actor."));
	}
	if (!Actor.ActorId.IsValid())
	{
		Actor.ActorId = FPGXTradeActorId::NewId();
	}
	if (!Actor.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Trade actor requires valid id and actor tag."));
	}
	if (HasActor(Actor.ActorId))
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::DuplicateActor, TEXT("Trade actor id already registered."));
	}

	Actors.Add(Actor);
	BroadcastTradeBusEvent(TEXT("ActorRegistered"), Actor.ActorId, FPGXTradeOfferId(), FPGXTradeTransactionId(), EPGXTradeResultCode::Success, Actor.ActorTag);
	return FPGXTradeResult::Success(TEXT("Trade actor registered."), FPGXTradeOfferId(), FPGXTradeTransactionId(), Actor.ActorId);
}

FPGXTradeResult UPGXTradeSubsystem::UnregisterActor(FPGXTradeActorId ActorId)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to unregister trade actor."));
	}
	if (!ActorId.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Invalid actor id."));
	}

	const int32 Removed = Actors.RemoveAll([ActorId](const FPGXTradeActorRecord& Actor)
	{
		return Actor.ActorId == ActorId;
	});
	if (Removed <= 0)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::ActorNotFound, TEXT("Trade actor not found."));
	}

	for (FPGXTradeOffer& Offer : Offers)
	{
		if ((Offer.State == EPGXTradeOfferState::Pending || Offer.State == EPGXTradeOfferState::Accepted)
			&& (Offer.Request.SellerActorId == ActorId || Offer.Request.BuyerActorId == ActorId))
		{
			ResolveOfferToTransaction(Offer, EPGXTradeResultCode::Success, TAG_PGX_Trade_Reason_Cancelled.GetTag(), EPGXTradeOfferState::Cancelled, true);
		}
	}

	BroadcastTradeBusEvent(TEXT("ActorUnregistered"), ActorId, FPGXTradeOfferId(), FPGXTradeTransactionId(), EPGXTradeResultCode::Success, FGameplayTag());
	return FPGXTradeResult::Success(TEXT("Trade actor unregistered."), FPGXTradeOfferId(), FPGXTradeTransactionId(), ActorId);
}

FPGXTradeResult UPGXTradeSubsystem::SetActorAvailability(FPGXTradeActorId ActorId, bool bAvailable)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to mutate actor availability."));
	}
	FPGXTradeActorRecord* Actor = FindActorMutable(ActorId);
	if (!Actor)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::ActorNotFound, TEXT("Trade actor not found."));
	}
	Actor->bAvailable = bAvailable;
	BroadcastTradeBusEvent(TEXT("ActorAvailabilityChanged"), ActorId, FPGXTradeOfferId(), FPGXTradeTransactionId(), EPGXTradeResultCode::Success, Actor->ActorTag);
	return FPGXTradeResult::Success(TEXT("Trade actor availability updated."), FPGXTradeOfferId(), FPGXTradeTransactionId(), ActorId);
}

const FPGXTradeActorRecord* UPGXTradeSubsystem::FindActorInternal(FPGXTradeActorId ActorId) const
{
	if (!ActorId.IsValid())
	{
		return nullptr;
	}
	return Actors.FindByPredicate([ActorId](const FPGXTradeActorRecord& Actor)
	{
		return Actor.ActorId == ActorId;
	});
}

FPGXTradeActorRecord* UPGXTradeSubsystem::FindActorMutable(FPGXTradeActorId ActorId)
{
	if (!ActorId.IsValid())
	{
		return nullptr;
	}
	return Actors.FindByPredicate([ActorId](const FPGXTradeActorRecord& Actor)
	{
		return Actor.ActorId == ActorId;
	});
}

bool UPGXTradeSubsystem::HasActor(FPGXTradeActorId ActorId) const
{
	return FindActorInternal(ActorId) != nullptr;
}

bool UPGXTradeSubsystem::FindActor(FPGXTradeActorId ActorId, FPGXTradeActorRecord& OutActor) const
{
	OutActor = FPGXTradeActorRecord();
	if (const FPGXTradeActorRecord* Found = FindActorInternal(ActorId))
	{
		OutActor = *Found;
		return true;
	}
	return false;
}

FPGXTradeResult UPGXTradeSubsystem::EvaluateOffer(const FPGXTradeOfferRequest& Request, FPGXTradeValueBreakdown& OutBreakdown) const
{
	OutBreakdown = FPGXTradeValueBreakdown();
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!Request.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Offer request is structurally invalid."));
	}
	const FPGXTradeActorRecord* Seller = FindActorInternal(Request.SellerActorId);
	const FPGXTradeActorRecord* Buyer = FindActorInternal(Request.BuyerActorId);
	if (!Seller || !Buyer)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::ActorNotFound, TEXT("Offer request references an unknown trade actor."));
	}
	if (!Seller->bAvailable || !Buyer->bAvailable)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("One or more trade participants are currently unavailable."));
	}

	const float Tolerance = GetFairTradeTolerance();
	if (!FMath::IsFinite(Tolerance) || Tolerance < 0.0f)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("FairTradeTolerance configuration is non-finite or negative."));
	}

	double OfferedTotal = 0.0;
	for (const FPGXTradeGood& Good : Request.OfferedGoods)
	{
		const double EntryVal = Good.GetTotalValueDouble();
		if (!FMath::IsFinite(EntryVal) || EntryVal > static_cast<double>(FLT_MAX) || (OfferedTotal + EntryVal) > static_cast<double>(FLT_MAX))
		{
			return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Offered good total value overflows finite range."));
		}
		OfferedTotal += EntryVal;
	}

	double RequestedTotal = 0.0;
	for (const FPGXTradeGood& Good : Request.RequestedGoods)
	{
		const double EntryVal = Good.GetTotalValueDouble();
		if (!FMath::IsFinite(EntryVal) || EntryVal > static_cast<double>(FLT_MAX) || (RequestedTotal + EntryVal) > static_cast<double>(FLT_MAX))
		{
			return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Requested good total value overflows finite range."));
		}
		RequestedTotal += EntryVal;
	}

	const double ValueDelta = OfferedTotal - RequestedTotal;
	OutBreakdown.OfferedValue = static_cast<float>(OfferedTotal);
	OutBreakdown.RequestedValue = static_cast<float>(RequestedTotal);
	OutBreakdown.ValueDelta = static_cast<float>(FMath::Clamp(ValueDelta, -static_cast<double>(FLT_MAX), static_cast<double>(FLT_MAX)));

	if (OfferedTotal <= 0.0 && RequestedTotal <= 0.0)
	{
		OutBreakdown.bIsFair = true;
	}
	else if (OfferedTotal <= 0.0 || RequestedTotal <= 0.0)
	{
		OutBreakdown.bIsFair = false;
	}
	else
	{
		const double Denominator = FMath::Max(OfferedTotal, RequestedTotal);
		OutBreakdown.bIsFair = (FMath::Abs(ValueDelta) / Denominator) <= static_cast<double>(Tolerance);
	}

	OutBreakdown.Explanation = FString::Printf(TEXT("Offered=%.2f Requested=%.2f Delta=%.2f Tolerance=%.2f Fair=%s"),
		OutBreakdown.OfferedValue,
		OutBreakdown.RequestedValue,
		OutBreakdown.ValueDelta,
		Tolerance,
		OutBreakdown.bIsFair ? TEXT("true") : TEXT("false"));
	return FPGXTradeResult::Success(TEXT("Offer evaluated."));
}

FPGXTradeResult UPGXTradeSubsystem::CreateOffer(const FPGXTradeOfferRequest& Request, FPGXTradeOffer& OutOffer)
{
	OutOffer = FPGXTradeOffer();
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to create trade offer."));
	}

	FPGXTradeValueBreakdown Breakdown;
	FPGXTradeResult EvalResult = EvaluateOffer(Request, Breakdown);
	if (!EvalResult.bSuccess)
	{
		return EvalResult;
	}

	if (Request.bRequireFairTrade && !Breakdown.bIsFair)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Offer rejected because bRequireFairTrade is enabled and breakdown is unfair."));
	}

	FPGXTradeOffer Offer;
	Offer.OfferId = FPGXTradeOfferId::NewId();
	Offer.Request = Request;
	Offer.State = EPGXTradeOfferState::Pending;
	Offer.ValueBreakdown = Breakdown;
	Offer.CreatedTimeSeconds = GetNowSeconds();

	if (Request.bNoExpiration)
	{
		Offer.ExpirationTimeSeconds = 0.0;
	}
	else
	{
		const float EffectiveExpiration = Request.ExpirationSeconds > 0.0f ? Request.ExpirationSeconds : GetDefaultOfferExpirationSeconds();
		Offer.ExpirationTimeSeconds = (EffectiveExpiration > 0.0f && FMath::IsFinite(EffectiveExpiration))
			? (Offer.CreatedTimeSeconds + static_cast<double>(EffectiveExpiration))
			: 0.0;
	}

	Offers.Add(Offer);
	OutOffer = Offer;
	OnOfferChanged.Broadcast(Offer);
	BroadcastTradeBusEvent(TEXT("OfferCreated"), Offer.Request.SellerActorId, Offer.OfferId, FPGXTradeTransactionId(), EPGXTradeResultCode::Success, Offer.Request.SourceTag);
	return FPGXTradeResult::Success(TEXT("Offer created."), Offer.OfferId);
}

FPGXTradeResult UPGXTradeSubsystem::AcceptOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."), OfferId);
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to accept trade offer."), OfferId);
	}
	if (!ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("AcceptOffer requires a valid reason tag."), OfferId);
	}

	FPGXTradeOffer* Offer = FindOfferMutable(OfferId);
	if (!Offer)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::OfferNotFound, TEXT("Offer not found."), OfferId);
	}
	if (Offer->State != EPGXTradeOfferState::Pending)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Only pending offers can be accepted."), OfferId);
	}

	const FPGXTradeActorRecord* Seller = FindActorInternal(Offer->Request.SellerActorId);
	const FPGXTradeActorRecord* Buyer = FindActorInternal(Offer->Request.BuyerActorId);
	if (!Seller || !Buyer || !Seller->bAvailable || !Buyer->bAvailable)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Offer participants are missing or unavailable."), OfferId);
	}

	if (Offer->ExpirationTimeSeconds > 0.0 && GetNowSeconds() > Offer->ExpirationTimeSeconds)
	{
		return ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Expired, ReasonTag, EPGXTradeOfferState::Expired, false);
	}

	Offer->State = EPGXTradeOfferState::Accepted;
	const FPGXTradeOffer Snapshot = *Offer;
	OnOfferChanged.Broadcast(Snapshot);
	BroadcastTradeBusEvent(TEXT("OfferAccepted"), Snapshot.Request.BuyerActorId, Snapshot.OfferId, FPGXTradeTransactionId(), EPGXTradeResultCode::Success, ReasonTag);
	return FPGXTradeResult::Success(TEXT("Offer accepted locally; external asset transfer is not performed."), OfferId);
}

FPGXTradeResult UPGXTradeSubsystem::RejectOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."), OfferId);
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to reject trade offer."), OfferId);
	}
	if (!ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("RejectOffer requires a valid reason tag."), OfferId);
	}

	FPGXTradeOffer* Offer = FindOfferMutable(OfferId);
	if (!Offer)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::OfferNotFound, TEXT("Offer not found."), OfferId);
	}
	if (Offer->State != EPGXTradeOfferState::Pending && Offer->State != EPGXTradeOfferState::Accepted)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Offer cannot be rejected from its current state."), OfferId);
	}
	return ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Failed, ReasonTag, EPGXTradeOfferState::Rejected, true);
}

FPGXTradeResult UPGXTradeSubsystem::ExpireOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."), OfferId);
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to expire trade offer."), OfferId);
	}
	if (!ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("ExpireOffer requires a valid reason tag."), OfferId);
	}

	FPGXTradeOffer* Offer = FindOfferMutable(OfferId);
	if (!Offer)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::OfferNotFound, TEXT("Offer not found."), OfferId);
	}
	if (Offer->State != EPGXTradeOfferState::Pending && Offer->State != EPGXTradeOfferState::Accepted)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Offer cannot expire from its current state."), OfferId);
	}
	return ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Expired, ReasonTag, EPGXTradeOfferState::Expired, true);
}

FPGXTradeResult UPGXTradeSubsystem::CompleteOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."), OfferId);
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to complete trade offer."), OfferId);
	}
	if (!ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("CompleteOffer requires a valid reason tag."), OfferId);
	}

	FPGXTradeOffer* Offer = FindOfferMutable(OfferId);
	if (!Offer)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::OfferNotFound, TEXT("Offer not found."), OfferId);
	}
	if (Offer->State != EPGXTradeOfferState::Accepted)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Only accepted offers can be completed."), OfferId);
	}

	const FPGXTradeActorRecord* Seller = FindActorInternal(Offer->Request.SellerActorId);
	const FPGXTradeActorRecord* Buyer = FindActorInternal(Offer->Request.BuyerActorId);
	if (!Seller || !Buyer || !Seller->bAvailable || !Buyer->bAvailable)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Offer participants are missing or unavailable."), OfferId);
	}

	if (Offer->ExpirationTimeSeconds > 0.0 && GetNowSeconds() > Offer->ExpirationTimeSeconds)
	{
		return ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Expired, ReasonTag, EPGXTradeOfferState::Expired, false);
	}

	return ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Success, ReasonTag, EPGXTradeOfferState::Completed, true);
}

FPGXTradeResult UPGXTradeSubsystem::CancelOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."), OfferId);
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to cancel trade offer."), OfferId);
	}
	if (!ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("CancelOffer requires a valid reason tag."), OfferId);
	}

	FPGXTradeOffer* Offer = FindOfferMutable(OfferId);
	if (!Offer)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::OfferNotFound, TEXT("Offer not found."), OfferId);
	}
	if (Offer->State != EPGXTradeOfferState::Draft && Offer->State != EPGXTradeOfferState::Pending && Offer->State != EPGXTradeOfferState::Accepted)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Offer cannot be cancelled from its current state."), OfferId);
	}
	return ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Success, ReasonTag, EPGXTradeOfferState::Cancelled, true);
}

FPGXTradeResult UPGXTradeSubsystem::FailOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."), OfferId);
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to fail trade offer."), OfferId);
	}
	if (!ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("FailOffer requires a valid reason tag."), OfferId);
	}

	FPGXTradeOffer* Offer = FindOfferMutable(OfferId);
	if (!Offer)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::OfferNotFound, TEXT("Offer not found."), OfferId);
	}
	if (Offer->State != EPGXTradeOfferState::Pending && Offer->State != EPGXTradeOfferState::Accepted)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Offer cannot transition to Failed from its current state."), OfferId);
	}
	return ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Failed, ReasonTag, EPGXTradeOfferState::Failed, true);
}

int32 UPGXTradeSubsystem::SweepExpiredOffers(FGameplayTag ReasonTag)
{
	if (!bInitialized || !HasMutationAuthority())
	{
		return 0;
	}

	const FGameplayTag EffectiveReason = ReasonTag.IsValid() ? ReasonTag : TAG_PGX_Trade_Reason_Expired.GetTag();
	const double NowSeconds = GetNowSeconds();
	int32 ExpiredCount = 0;

	TArray<FPGXTradeOfferId> ToExpire;
	for (const FPGXTradeOffer& Offer : Offers)
	{
		if ((Offer.State == EPGXTradeOfferState::Pending || Offer.State == EPGXTradeOfferState::Accepted)
			&& Offer.ExpirationTimeSeconds > 0.0
			&& NowSeconds > Offer.ExpirationTimeSeconds)
		{
			ToExpire.Add(Offer.OfferId);
		}
	}

	for (const FPGXTradeOfferId& Id : ToExpire)
	{
		if (FPGXTradeOffer* Offer = FindOfferMutable(Id))
		{
			ResolveOfferToTransaction(*Offer, EPGXTradeResultCode::Expired, EffectiveReason, EPGXTradeOfferState::Expired, true);
			++ExpiredCount;
		}
	}

	return ExpiredCount;
}

bool UPGXTradeSubsystem::FindOffer(FPGXTradeOfferId OfferId, FPGXTradeOffer& OutOffer) const
{
	OutOffer = FPGXTradeOffer();
	if (const FPGXTradeOffer* Found = FindOfferInternal(OfferId))
	{
		OutOffer = *Found;
		return true;
	}
	return false;
}

FPGXTradeResult UPGXTradeSubsystem::ApplyReputationDelta(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId, float ReputationDelta, float TrustDelta, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to update trade reputation."));
	}
	if (!ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::ReputationReasonMissing, TEXT("Reputation delta requires a reason tag."));
	}
	if (SourceActorId == TargetActorId)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Cannot apply reputation delta to self."));
	}
	if (!FMath::IsFinite(ReputationDelta) || !FMath::IsFinite(TrustDelta))
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("ReputationDelta and TrustDelta must be finite."));
	}
	if (ReputationDelta == 0.0f && TrustDelta == 0.0f)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Zero reputation and trust delta is rejected."));
	}
	if (!HasActor(SourceActorId) || !HasActor(TargetActorId))
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::ActorNotFound, TEXT("Reputation delta references unknown actor."));
	}

	FPGXTradeReputationState* State = FindReputationMutable(SourceActorId, TargetActorId);
	if (!State)
	{
		FPGXTradeReputationState NewState;
		NewState.SourceActorId = SourceActorId;
		NewState.TargetActorId = TargetActorId;
		ReputationStates.Add(NewState);
		State = &ReputationStates.Last();
	}

	const UPGXTradeConfig* Config = (ResolvedConfig && ResolvedConfig->IsPolicyValid()) ? ResolvedConfig.Get() : nullptr;
	const double MinRep = Config ? static_cast<double>(Config->MinReputation) : -100.0;
	const double MaxRep = Config ? static_cast<double>(Config->MaxReputation) : 100.0;
	const double SafeMin = FMath::Min(MinRep, MaxRep);
	const double SafeMax = FMath::Max(MinRep, MaxRep);

	const double NextRep = FMath::Clamp(static_cast<double>(State->Reputation) + static_cast<double>(ReputationDelta), SafeMin, SafeMax);
	const double NextTrust = FMath::Clamp(static_cast<double>(State->Trust) + static_cast<double>(TrustDelta), SafeMin, SafeMax);
	State->Reputation = static_cast<float>(NextRep);
	State->Trust = static_cast<float>(NextTrust);
	State->LastReasonTag = ReasonTag;

	const FPGXTradeReputationState Snapshot = *State;
	OnReputationChanged.Broadcast(Snapshot);
	BroadcastTradeBusEvent(TEXT("ReputationUpdated"), SourceActorId, FPGXTradeOfferId(), FPGXTradeTransactionId(), EPGXTradeResultCode::Success, ReasonTag);
	return FPGXTradeResult::Success(TEXT("Reputation updated."));
}

bool UPGXTradeSubsystem::GetReputation(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId, FPGXTradeReputationState& OutState) const
{
	OutState = FPGXTradeReputationState();
	if (const FPGXTradeReputationState* Found = FindReputationInternal(SourceActorId, TargetActorId))
	{
		OutState = *Found;
		return true;
	}
	return false;
}

FPGXTradeResult UPGXTradeSubsystem::AcquireInformation(FGameplayTag InformationTag, EPGXInformationReliability Reliability, float Freshness, FGameplayTag SourceTag, FPGXTradeActorId OwnerActorId)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to acquire trade information."));
	}
	if (!InformationTag.IsValid() || !SourceTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InformationInvalid, TEXT("Information acquisition requires valid information and source tags."));
	}
	if (!FMath::IsFinite(Freshness))
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InformationInvalid, TEXT("Information freshness must be finite."));
	}
	if (OwnerActorId.IsValid() && !HasActor(OwnerActorId))
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::ActorNotFound, TEXT("Information owner actor not found."));
	}

	float EffectiveFreshness = Freshness;
	if (EffectiveFreshness < 0.0f)
	{
		EffectiveFreshness = ResolvedConfig ? ResolvedConfig->DefaultInformationFreshness : 1.0f;
	}
	if (Reliability == EPGXInformationReliability::Expired)
	{
		EffectiveFreshness = 0.0f;
	}
	else
	{
		EffectiveFreshness = FMath::Clamp(EffectiveFreshness, 0.0f, 1.0f);
	}

	FPGXTradeInformationState* Existing = InformationStates.FindByPredicate([InformationTag, OwnerActorId](const FPGXTradeInformationState& State)
	{
		return State.InformationTag == InformationTag && State.OwnerActorId == OwnerActorId;
	});
	if (!Existing)
	{
		FPGXTradeInformationState NewState;
		NewState.InformationTag = InformationTag;
		NewState.OwnerActorId = OwnerActorId;
		InformationStates.Add(NewState);
		Existing = &InformationStates.Last();
	}

	Existing->Reliability = Reliability;
	Existing->Freshness = EffectiveFreshness;
	Existing->SourceTag = SourceTag;
	Existing->AcquiredTimeSeconds = GetNowSeconds();

	const FPGXTradeInformationState Snapshot = *Existing;
	OnInformationUpdated.Broadcast(Snapshot);
	BroadcastTradeBusEvent(TEXT("InformationUpdated"), OwnerActorId, FPGXTradeOfferId(), FPGXTradeTransactionId(), EPGXTradeResultCode::Success, InformationTag);
	return FPGXTradeResult::Success(TEXT("Information acquired."));
}

bool UPGXTradeSubsystem::GetInformationState(FGameplayTag InformationTag, FPGXTradeInformationState& OutState, FPGXTradeActorId OwnerActorId) const
{
	OutState = FPGXTradeInformationState();
	if (!InformationTag.IsValid())
	{
		return false;
	}
	if (const FPGXTradeInformationState* Found = InformationStates.FindByPredicate([InformationTag, OwnerActorId](const FPGXTradeInformationState& State)
	{
		return State.InformationTag == InformationTag && State.OwnerActorId == OwnerActorId;
	}))
	{
		OutState = *Found;
		return true;
	}
	return false;
}

FPGXTradeResult UPGXTradeSubsystem::RegisterPromise(const FPGXTradePromise& Promise)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to register trade promise."));
	}
	if (!Promise.PromiseId.IsValid() || !Promise.OwingActorId.IsValid() || !Promise.OwedActorId.IsValid() || !Promise.PromiseTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Promise requires valid id, actors and tag."));
	}
	if (Promise.OwingActorId == Promise.OwedActorId)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("Cannot register self-promise."));
	}
	if (!HasActor(Promise.OwingActorId) || !HasActor(Promise.OwedActorId))
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::ActorNotFound, TEXT("Promise references unknown actor."));
	}
	if (FindPromiseMutable(Promise.PromiseId))
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::DuplicatePromise, TEXT("Promise id already registered."));
	}
	if (Promise.State != EPGXTradePromiseState::Pending)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("New promises must start in Pending state."));
	}

	FPGXTradePromise StoredPromise = Promise;
	StoredPromise.CreatedTimeSeconds = GetNowSeconds();
	Promises.Add(StoredPromise);

	OnPromiseChanged.Broadcast(StoredPromise);
	BroadcastTradeBusEvent(TEXT("PromiseRegistered"), StoredPromise.OwingActorId, StoredPromise.OriginOfferId, FPGXTradeTransactionId(), EPGXTradeResultCode::Success, StoredPromise.PromiseTag);
	return FPGXTradeResult::Success(TEXT("Promise registered."));
}

FPGXTradeResult UPGXTradeSubsystem::ResolvePromise(FGuid PromiseId, EPGXTradePromiseState TargetState, FGameplayTag ReasonTag)
{
	if (!bInitialized)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem is not initialized."));
	}
	if (!HasMutationAuthority())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::Unauthorized, TEXT("Client lacks authority to resolve trade promise."));
	}
	if (!PromiseId.IsValid() || !ReasonTag.IsValid())
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidInput, TEXT("ResolvePromise requires valid PromiseId and ReasonTag."));
	}
	if (TargetState == EPGXTradePromiseState::Pending)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Cannot resolve promise to Pending state."));
	}

	FPGXTradePromise* Found = FindPromiseMutable(PromiseId);
	if (!Found)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::PromiseNotFound, TEXT("Promise not found."));
	}
	if (Found->State != EPGXTradePromiseState::Pending)
	{
		return FPGXTradeResult::Failure(EPGXTradeResultCode::InvalidState, TEXT("Promise has already been resolved."));
	}

	Found->State = TargetState;
	Found->LastReasonTag = ReasonTag;

	const FPGXTradePromise Snapshot = *Found;
	OnPromiseChanged.Broadcast(Snapshot);
	BroadcastTradeBusEvent(TEXT("PromiseResolved"), Snapshot.OwingActorId, Snapshot.OriginOfferId, FPGXTradeTransactionId(), EPGXTradeResultCode::Success, ReasonTag);
	return FPGXTradeResult::Success(TEXT("Promise resolved."));
}

bool UPGXTradeSubsystem::FindPromise(FGuid PromiseId, FPGXTradePromise& OutPromise) const
{
	OutPromise = FPGXTradePromise();
	if (!PromiseId.IsValid())
	{
		return false;
	}
	if (const FPGXTradePromise* Found = Promises.FindByPredicate([PromiseId](const FPGXTradePromise& P) { return P.PromiseId == PromiseId; }))
	{
		OutPromise = *Found;
		return true;
	}
	return false;
}

#if WITH_DEV_AUTOMATION_TESTS
void UPGXTradeSubsystem::ClearTradeStateForTesting()
{
	ResetRuntimeState();
}

void UPGXTradeSubsystem::AdvanceClockForTesting(double DeltaSeconds)
{
	if (FMath::IsFinite(DeltaSeconds))
	{
		TestClockOffsetSeconds += DeltaSeconds;
	}
}
#endif

FPGXTradeOffer* UPGXTradeSubsystem::FindOfferMutable(FPGXTradeOfferId OfferId)
{
	if (!OfferId.IsValid())
	{
		return nullptr;
	}
	return Offers.FindByPredicate([OfferId](const FPGXTradeOffer& Offer)
	{
		return Offer.OfferId == OfferId;
	});
}

const FPGXTradeOffer* UPGXTradeSubsystem::FindOfferInternal(FPGXTradeOfferId OfferId) const
{
	if (!OfferId.IsValid())
	{
		return nullptr;
	}
	return Offers.FindByPredicate([OfferId](const FPGXTradeOffer& Offer)
	{
		return Offer.OfferId == OfferId;
	});
}

FPGXTradeReputationState* UPGXTradeSubsystem::FindReputationMutable(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId)
{
	return ReputationStates.FindByPredicate([SourceActorId, TargetActorId](const FPGXTradeReputationState& State)
	{
		return State.SourceActorId == SourceActorId && State.TargetActorId == TargetActorId;
	});
}

const FPGXTradeReputationState* UPGXTradeSubsystem::FindReputationInternal(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId) const
{
	return ReputationStates.FindByPredicate([SourceActorId, TargetActorId](const FPGXTradeReputationState& State)
	{
		return State.SourceActorId == SourceActorId && State.TargetActorId == TargetActorId;
	});
}

FPGXTradePromise* UPGXTradeSubsystem::FindPromiseMutable(FGuid PromiseId)
{
	if (!PromiseId.IsValid())
	{
		return nullptr;
	}
	return Promises.FindByPredicate([PromiseId](const FPGXTradePromise& Promise)
	{
		return Promise.PromiseId == PromiseId;
	});
}

float UPGXTradeSubsystem::GetFairTradeTolerance() const
{
	return ResolvedConfig ? ResolvedConfig->FairTradeTolerance : 0.25f;
}

float UPGXTradeSubsystem::GetDefaultOfferExpirationSeconds() const
{
	return ResolvedConfig ? ResolvedConfig->DefaultOfferExpirationSeconds : 300.0f;
}

double UPGXTradeSubsystem::GetNowSeconds() const
{
	return (FPlatformTime::Seconds() - SessionStartMonotonicSeconds) + TestClockOffsetSeconds;
}

void UPGXTradeSubsystem::EnforceTransactionHistoryLimit()
{
	const int32 Limit = FMath::Max(MaxTransactionHistory, 1);
	if (Transactions.Num() > Limit)
	{
		const int32 Excess = Transactions.Num() - Limit;
		Transactions.RemoveAt(0, Excess);
	}
}

void UPGXTradeSubsystem::BroadcastTradeBusEvent(
	FName EventType,
	FPGXTradeActorId ActorId,
	FPGXTradeOfferId OfferId,
	FPGXTradeTransactionId TransactionId,
	EPGXTradeResultCode ResultCode,
	FGameplayTag ReasonTag) const
{
	if (const UGameInstance* GI = GetGameInstance(); IsValid(GI))
	{
		if (UPGXMessageSubsystem* MessageBus = GI->GetSubsystem<UPGXMessageSubsystem>(); IsValid(MessageBus))
		{
			FPGXTradeEventMessage Msg;
			Msg.EventType = EventType;
			Msg.ActorId = ActorId;
			Msg.OfferId = OfferId;
			Msg.TransactionId = TransactionId;
			Msg.ResultCode = ResultCode;
			Msg.ReasonTag = ReasonTag;
			MessageBus->BroadcastMessage(TAG_PGX_Trade_Event_Changed.GetTag(), Msg);
		}
	}
}

FPGXTradeResult UPGXTradeSubsystem::ResolveOfferToTransaction(
	FPGXTradeOffer& Offer,
	EPGXTradeResultCode RecordCode,
	FGameplayTag ReasonTag,
	EPGXTradeOfferState FinalState,
	bool bReturnOperationSuccess)
{
	Offer.State = FinalState;

	FPGXTradeTransactionRecord Record;
	Record.TransactionId = FPGXTradeTransactionId::NewId();
	Record.OfferId = Offer.OfferId;
	Record.ResultCode = RecordCode;
	Record.ReasonTag = ReasonTag;
	Record.ResolvedTimeSeconds = GetNowSeconds();
	Transactions.Add(Record);
	EnforceTransactionHistoryLimit();

	const FPGXTradeOffer OfferSnapshot = Offer;
	OnOfferChanged.Broadcast(OfferSnapshot);
	OnTransactionRecorded.Broadcast(Record);
	BroadcastTradeBusEvent(TEXT("OfferResolved"), OfferSnapshot.Request.BuyerActorId, OfferSnapshot.OfferId, Record.TransactionId, RecordCode, ReasonTag);

	if (IsVerboseLoggingEnabled())
	{
		UE_LOG(LogPGXTrade, Log, TEXT("UPGXTradeSubsystem: Resolved offer %s -> state=%d tx=%s"),
			*OfferSnapshot.OfferId.Id.ToString(), static_cast<int32>(FinalState), *Record.TransactionId.Id.ToString());
	}

	return bReturnOperationSuccess
		? FPGXTradeResult::Success(TEXT("Offer resolved locally."), OfferSnapshot.OfferId, Record.TransactionId)
		: FPGXTradeResult::Failure(RecordCode, TEXT("Offer expired before transition."), OfferSnapshot.OfferId, Record.TransactionId);
}

FPGXJsonValue UPGXTradeSubsystem::ToJson() const
{
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXTradeRuntime"));
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetBoolField(TEXT("bInitialized"), bInitialized);
	DataObj->SetNumberField(TEXT("ActorCount"), Actors.Num());
	DataObj->SetNumberField(TEXT("OfferCount"), Offers.Num());
	DataObj->SetNumberField(TEXT("TransactionCount"), Transactions.Num());
	DataObj->SetNumberField(TEXT("ReputationEntryCount"), ReputationStates.Num());
	DataObj->SetNumberField(TEXT("InformationCount"), InformationStates.Num());
	DataObj->SetNumberField(TEXT("PromiseCount"), Promises.Num());
	RootObj->SetObjectField(TEXT("data"), DataObj);

	FPGXJsonValue Out;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXTradeSubsystem::FromJson(const FPGXJsonValue& Json)
{
	const FPGXValidationResult EnvelopeCheck = PGXCoreObservability::ValidateJsonEnvelope(Json);
	if (!EnvelopeCheck.bValid)
	{
		return EnvelopeCheck;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MalformedJson"), TEXT("JsonString"), NSLOCTEXT("PGXTrade", "SubMalformedJson", "Malformed JSON payload"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingSchema"), TEXT("schema"), NSLOCTEXT("PGXTrade", "SubMissingSchema", "Missing schema object"));
	}

	FString ParsedType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	if (!ParsedType.IsEmpty() && ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaTypeMismatch"), TEXT("schema.type"), NSLOCTEXT("PGXTrade", "SubTypeMismatch", "Schema type mismatch"));
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXTradeSubsystem::GetSchemaVersion() const
{
	return FName(TEXT("1.0"));
}

FPGXSchemaDescriptor UPGXTradeSubsystem::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

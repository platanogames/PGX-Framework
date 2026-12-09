// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXTradeTypes.h"
#include "PGXTradeBlueprintLibrary.generated.h"

class UPGXTradeSubsystem;

/** EN: Blueprint access surface for PGXTrade baseline APIs. */
UCLASS()
class PGXTRADERUNTIME_API UPGXTradeBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "PGX|Trade", meta = (WorldContext = "WorldContextObject"))
	static UPGXTradeSubsystem* GetTradeSubsystem(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade|Actor")
	static FPGXTradeActorId NewTradeActorId();

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Actor", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult RegisterTradeActor(const UObject* WorldContextObject, const FPGXTradeActorRecord& Actor);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Actor", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult UnregisterTradeActor(const UObject* WorldContextObject, FPGXTradeActorId ActorId);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Actor", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult SetTradeActorAvailability(const UObject* WorldContextObject, FPGXTradeActorId ActorId, bool bAvailable);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade|Actor", meta = (WorldContext = "WorldContextObject"))
	static TArray<FPGXTradeActorRecord> GetTradeActorsSnapshot(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Offer", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult EvaluateTradeOffer(const UObject* WorldContextObject, const FPGXTradeOfferRequest& Request, FPGXTradeValueBreakdown& OutBreakdown);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult CreateTradeOffer(const UObject* WorldContextObject, const FPGXTradeOfferRequest& Request, FPGXTradeOffer& OutOffer);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult AcceptTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Offer", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult RejectTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Offer", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult ExpireTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Offer", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult CompleteTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Offer", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult CancelTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade|Offer", meta = (WorldContext = "WorldContextObject"))
	static TArray<FPGXTradeOffer> GetTradeOffersSnapshot(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade|Offer", meta = (WorldContext = "WorldContextObject"))
	static TArray<FPGXTradeTransactionRecord> GetTradeTransactionsSnapshot(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Reputation", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult ApplyTradeReputationDelta(const UObject* WorldContextObject, FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId, float ReputationDelta, float TrustDelta, FGameplayTag ReasonTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade|Reputation", meta = (WorldContext = "WorldContextObject"))
	static bool GetTradeReputation(const UObject* WorldContextObject, FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId, FPGXTradeReputationState& OutState);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Information", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult AcquireTradeInformation(const UObject* WorldContextObject, FGameplayTag InformationTag, EPGXInformationReliability Reliability, float Freshness, FGameplayTag SourceTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade|Information", meta = (WorldContext = "WorldContextObject"))
	static bool GetTradeInformationState(const UObject* WorldContextObject, FGameplayTag InformationTag, FPGXTradeInformationState& OutState);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Promise", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult RegisterTradePromise(const UObject* WorldContextObject, const FPGXTradePromise& Promise);

	UFUNCTION(BlueprintCallable, Category = "PGX|Trade|Promise", meta = (WorldContext = "WorldContextObject"))
	static FPGXTradeResult ResolveTradePromise(const UObject* WorldContextObject, FGuid PromiseId, EPGXTradePromiseState TargetState, FGameplayTag ReasonTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade|Promise", meta = (WorldContext = "WorldContextObject"))
	static TArray<FPGXTradePromise> GetTradePromisesSnapshot(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "PGX|Trade")
	static FPGXValidationResult ResultToValidationResult(const FPGXTradeResult& Result);
};

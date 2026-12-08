// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "Observability/PGXObservable.h"
#include "PGXTradeTypes.h"
#include "PGXTradeSubsystem.generated.h"

class UPGXTradeConfig;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXTradeOfferEventDelegate, const FPGXTradeOffer&, Offer);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXTradeTransactionEventDelegate, const FPGXTradeTransactionRecord&, Transaction);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXTradeReputationEventDelegate, const FPGXTradeReputationState&, ReputationState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXTradeInformationEventDelegate, const FPGXTradeInformationState&, InformationState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXTradePromiseEventDelegate, const FPGXTradePromise&, Promise);

/**
 * EN: PGXTrade subsystem. Owns generic actors, offers, transactions, reputation,
 *     information freshness, promises, monotonic clock tracking, and message-bus events.
 * ES: Subsistema PGXTrade. Posee actores, ofertas, transacciones, reputacion,
 *     frescura de informacion, promesas, reloj monotonico y eventos en bus.
 */
UCLASS(BlueprintType)
class PGXTRADERUNTIME_API UPGXTradeSubsystem : public UPGXGameInstanceSubsystem, public IPGXObservable
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Trade|Events")
	FPGXTradeOfferEventDelegate OnOfferChanged;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Trade|Events")
	FPGXTradeTransactionEventDelegate OnTransactionRecorded;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Trade|Events")
	FPGXTradeReputationEventDelegate OnReputationChanged;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Trade|Events")
	FPGXTradeInformationEventDelegate OnInformationUpdated;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Trade|Events")
	FPGXTradePromiseEventDelegate OnPromiseChanged;

	bool IsTradeInitialized() const { return bInitialized; }
	const UPGXTradeConfig* GetResolvedConfig() const { return ResolvedConfig.Get(); }

	FPGXTradeResult RegisterActor(FPGXTradeActorRecord Actor);
	FPGXTradeResult UnregisterActor(FPGXTradeActorId ActorId);
	FPGXTradeResult SetActorAvailability(FPGXTradeActorId ActorId, bool bAvailable);
	bool HasActor(FPGXTradeActorId ActorId) const;
	bool FindActor(FPGXTradeActorId ActorId, FPGXTradeActorRecord& OutActor) const;
	int32 GetActorCount() const { return Actors.Num(); }
	TArray<FPGXTradeActorRecord> GetActorsSnapshot() const { return Actors; }

	FPGXTradeResult EvaluateOffer(const FPGXTradeOfferRequest& Request, FPGXTradeValueBreakdown& OutBreakdown) const;
	FPGXTradeResult CreateOffer(const FPGXTradeOfferRequest& Request, FPGXTradeOffer& OutOffer);
	FPGXTradeResult AcceptOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);
	FPGXTradeResult RejectOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);
	FPGXTradeResult ExpireOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);
	FPGXTradeResult CompleteOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);
	FPGXTradeResult CancelOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);
	FPGXTradeResult FailOffer(FPGXTradeOfferId OfferId, FGameplayTag ReasonTag);
	int32 SweepExpiredOffers(FGameplayTag ReasonTag = FGameplayTag());

	bool FindOffer(FPGXTradeOfferId OfferId, FPGXTradeOffer& OutOffer) const;
	int32 GetOfferCount() const { return Offers.Num(); }
	TArray<FPGXTradeOffer> GetOffersSnapshot() const { return Offers; }
	int32 GetTransactionCount() const { return Transactions.Num(); }
	TArray<FPGXTradeTransactionRecord> GetTransactionsSnapshot() const { return Transactions; }

	FPGXTradeResult ApplyReputationDelta(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId, float ReputationDelta, float TrustDelta, FGameplayTag ReasonTag);
	bool GetReputation(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId, FPGXTradeReputationState& OutState) const;
	int32 GetReputationEntryCount() const { return ReputationStates.Num(); }

	FPGXTradeResult AcquireInformation(FGameplayTag InformationTag, EPGXInformationReliability Reliability, float Freshness, FGameplayTag SourceTag, FPGXTradeActorId OwnerActorId = FPGXTradeActorId());
	bool GetInformationState(FGameplayTag InformationTag, FPGXTradeInformationState& OutState, FPGXTradeActorId OwnerActorId = FPGXTradeActorId()) const;
	int32 GetInformationCount() const { return InformationStates.Num(); }

	FPGXTradeResult RegisterPromise(const FPGXTradePromise& Promise);
	FPGXTradeResult ResolvePromise(FGuid PromiseId, EPGXTradePromiseState TargetState, FGameplayTag ReasonTag);
	bool FindPromise(FGuid PromiseId, FPGXTradePromise& OutPromise) const;
	TArray<FPGXTradePromise> GetPromisesSnapshot() const { return Promises; }
	int32 GetPromiseCount() const { return Promises.Num(); }

	// IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;

#if WITH_DEV_AUTOMATION_TESTS
	void ClearTradeStateForTesting();
	void AdvanceClockForTesting(double DeltaSeconds);
#endif

private:
	void ResetRuntimeState();
	bool HasMutationAuthority() const;
	bool IsVerboseLoggingEnabled() const;
	const FPGXTradeActorRecord* FindActorInternal(FPGXTradeActorId ActorId) const;
	FPGXTradeActorRecord* FindActorMutable(FPGXTradeActorId ActorId);
	FPGXTradeOffer* FindOfferMutable(FPGXTradeOfferId OfferId);
	const FPGXTradeOffer* FindOfferInternal(FPGXTradeOfferId OfferId) const;
	FPGXTradeReputationState* FindReputationMutable(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId);
	const FPGXTradeReputationState* FindReputationInternal(FPGXTradeActorId SourceActorId, FPGXTradeActorId TargetActorId) const;
	FPGXTradePromise* FindPromiseMutable(FGuid PromiseId);
	float GetFairTradeTolerance() const;
	float GetDefaultOfferExpirationSeconds() const;
	double GetNowSeconds() const;
	void EnforceTransactionHistoryLimit();
	void BroadcastTradeBusEvent(FName EventType, FPGXTradeActorId ActorId, FPGXTradeOfferId OfferId, FPGXTradeTransactionId TransactionId, EPGXTradeResultCode ResultCode, FGameplayTag ReasonTag) const;
	FPGXTradeResult ResolveOfferToTransaction(FPGXTradeOffer& Offer, EPGXTradeResultCode RecordCode, FGameplayTag ReasonTag, EPGXTradeOfferState FinalState, bool bReturnOperationSuccess);

	UPROPERTY(Transient)
	bool bInitialized = false;

	UPROPERTY(Transient)
	TObjectPtr<UPGXTradeConfig> ResolvedConfig = nullptr;

	UPROPERTY(Transient)
	TArray<FPGXTradeActorRecord> Actors;

	UPROPERTY(Transient)
	TArray<FPGXTradeOffer> Offers;

	UPROPERTY(Transient)
	TArray<FPGXTradeTransactionRecord> Transactions;

	UPROPERTY(Transient)
	TArray<FPGXTradeReputationState> ReputationStates;

	UPROPERTY(Transient)
	TArray<FPGXTradeInformationState> InformationStates;

	UPROPERTY(Transient)
	TArray<FPGXTradePromise> Promises;

	double SessionStartMonotonicSeconds = 0.0;
	double TestClockOffsetSeconds = 0.0;
	int32 MaxTransactionHistory = 512;
};

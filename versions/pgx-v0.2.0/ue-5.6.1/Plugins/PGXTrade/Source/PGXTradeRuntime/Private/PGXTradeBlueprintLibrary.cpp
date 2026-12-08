// Copyright PGX Framework. All Rights Reserved.

#include "PGXTradeBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PGXTradeSubsystem.h"

UPGXTradeSubsystem* UPGXTradeBlueprintLibrary::GetTradeSubsystem(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			return GameInstance->GetSubsystem<UPGXTradeSubsystem>();
		}
	}
	return nullptr;
}

FPGXTradeActorId UPGXTradeBlueprintLibrary::NewTradeActorId()
{
	return FPGXTradeActorId::NewId();
}

FPGXTradeResult UPGXTradeBlueprintLibrary::RegisterTradeActor(const UObject* WorldContextObject, const FPGXTradeActorRecord& Actor)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->RegisterActor(Actor);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

FPGXTradeResult UPGXTradeBlueprintLibrary::UnregisterTradeActor(const UObject* WorldContextObject, FPGXTradeActorId ActorId)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->UnregisterActor(ActorId);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

FPGXTradeResult UPGXTradeBlueprintLibrary::SetTradeActorAvailability(const UObject* WorldContextObject, FPGXTradeActorId ActorId, bool bAvailable)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->SetActorAvailability(ActorId, bAvailable);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

TArray<FPGXTradeActorRecord> UPGXTradeBlueprintLibrary::GetTradeActorsSnapshot(const UObject* WorldContextObject)
{
	const UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject);
	return Trade ? Trade->GetActorsSnapshot() : TArray<FPGXTradeActorRecord>();
}

FPGXTradeResult UPGXTradeBlueprintLibrary::EvaluateTradeOffer(const UObject* WorldContextObject, const FPGXTradeOfferRequest& Request, FPGXTradeValueBreakdown& OutBreakdown)
{
	OutBreakdown = FPGXTradeValueBreakdown();
	if (const UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->EvaluateOffer(Request, OutBreakdown);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

FPGXTradeResult UPGXTradeBlueprintLibrary::CreateTradeOffer(const UObject* WorldContextObject, const FPGXTradeOfferRequest& Request, FPGXTradeOffer& OutOffer)
{
	OutOffer = FPGXTradeOffer();
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->CreateOffer(Request, OutOffer);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

FPGXTradeResult UPGXTradeBlueprintLibrary::AcceptTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->AcceptOffer(OfferId, ReasonTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."), OfferId);
}

FPGXTradeResult UPGXTradeBlueprintLibrary::RejectTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->RejectOffer(OfferId, ReasonTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."), OfferId);
}

FPGXTradeResult UPGXTradeBlueprintLibrary::ExpireTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->ExpireOffer(OfferId, ReasonTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."), OfferId);
}

FPGXTradeResult UPGXTradeBlueprintLibrary::CompleteTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->CompleteOffer(OfferId, ReasonTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."), OfferId);
}

FPGXTradeResult UPGXTradeBlueprintLibrary::CancelTradeOffer(const UObject* WorldContextObject, FPGXTradeOfferId OfferId, FGameplayTag ReasonTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->CancelOffer(OfferId, ReasonTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."), OfferId);
}

TArray<FPGXTradeOffer> UPGXTradeBlueprintLibrary::GetTradeOffersSnapshot(const UObject* WorldContextObject)
{
	const UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject);
	return Trade ? Trade->GetOffersSnapshot() : TArray<FPGXTradeOffer>();
}

TArray<FPGXTradeTransactionRecord> UPGXTradeBlueprintLibrary::GetTradeTransactionsSnapshot(const UObject* WorldContextObject)
{
	const UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject);
	return Trade ? Trade->GetTransactionsSnapshot() : TArray<FPGXTradeTransactionRecord>();
}

FPGXTradeResult UPGXTradeBlueprintLibrary::ApplyTradeReputationDelta(
	const UObject* WorldContextObject,
	FPGXTradeActorId SourceActorId,
	FPGXTradeActorId TargetActorId,
	float ReputationDelta,
	float TrustDelta,
	FGameplayTag ReasonTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->ApplyReputationDelta(SourceActorId, TargetActorId, ReputationDelta, TrustDelta, ReasonTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

bool UPGXTradeBlueprintLibrary::GetTradeReputation(
	const UObject* WorldContextObject,
	FPGXTradeActorId SourceActorId,
	FPGXTradeActorId TargetActorId,
	FPGXTradeReputationState& OutState)
{
	OutState = FPGXTradeReputationState();
	if (const UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->GetReputation(SourceActorId, TargetActorId, OutState);
	}
	return false;
}

FPGXTradeResult UPGXTradeBlueprintLibrary::AcquireTradeInformation(
	const UObject* WorldContextObject,
	FGameplayTag InformationTag,
	EPGXInformationReliability Reliability,
	float Freshness,
	FGameplayTag SourceTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->AcquireInformation(InformationTag, Reliability, Freshness, SourceTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

bool UPGXTradeBlueprintLibrary::GetTradeInformationState(
	const UObject* WorldContextObject,
	FGameplayTag InformationTag,
	FPGXTradeInformationState& OutState)
{
	OutState = FPGXTradeInformationState();
	if (const UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->GetInformationState(InformationTag, OutState);
	}
	return false;
}

FPGXTradeResult UPGXTradeBlueprintLibrary::RegisterTradePromise(const UObject* WorldContextObject, const FPGXTradePromise& Promise)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->RegisterPromise(Promise);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

FPGXTradeResult UPGXTradeBlueprintLibrary::ResolveTradePromise(
	const UObject* WorldContextObject,
	FGuid PromiseId,
	EPGXTradePromiseState TargetState,
	FGameplayTag ReasonTag)
{
	if (UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject))
	{
		return Trade->ResolvePromise(PromiseId, TargetState, ReasonTag);
	}
	return FPGXTradeResult::Failure(EPGXTradeResultCode::NotInitialized, TEXT("Trade subsystem unavailable."));
}

TArray<FPGXTradePromise> UPGXTradeBlueprintLibrary::GetTradePromisesSnapshot(const UObject* WorldContextObject)
{
	const UPGXTradeSubsystem* Trade = GetTradeSubsystem(WorldContextObject);
	return Trade ? Trade->GetPromisesSnapshot() : TArray<FPGXTradePromise>();
}

FPGXValidationResult UPGXTradeBlueprintLibrary::ResultToValidationResult(const FPGXTradeResult& Result)
{
	return Result.ToValidationResult();
}

// Copyright PGX Framework. All Rights Reserved.

#include "PGXTradeTypes.h"

FPGXTradeActorId FPGXTradeActorId::NewId()
{
	FPGXTradeActorId Out;
	Out.Id = FGuid::NewGuid();
	return Out;
}

FPGXTradeOfferId FPGXTradeOfferId::NewId()
{
	FPGXTradeOfferId Out;
	Out.Id = FGuid::NewGuid();
	return Out;
}

FPGXTradeTransactionId FPGXTradeTransactionId::NewId()
{
	FPGXTradeTransactionId Out;
	Out.Id = FGuid::NewGuid();
	return Out;
}

bool FPGXTradeOfferRequest::IsValid() const
{
	if (!SellerActorId.IsValid()
		|| !BuyerActorId.IsValid()
		|| SellerActorId == BuyerActorId
		|| !SourceTag.IsValid()
		|| OfferedGoods.IsEmpty()
		|| RequestedGoods.IsEmpty()
		|| !FMath::IsFinite(ExpirationSeconds)
		|| ExpirationSeconds < 0.0f)
	{
		return false;
	}

	TSet<FGameplayTag> OfferedTags;
	OfferedTags.Reserve(OfferedGoods.Num());
	for (const FPGXTradeGood& Good : OfferedGoods)
	{
		if (!Good.IsValid())
		{
			return false;
		}
		if (OfferedTags.Contains(Good.GoodTag))
		{
			return false;
		}
		OfferedTags.Add(Good.GoodTag);
	}

	TSet<FGameplayTag> RequestedTags;
	RequestedTags.Reserve(RequestedGoods.Num());
	for (const FPGXTradeGood& Good : RequestedGoods)
	{
		if (!Good.IsValid())
		{
			return false;
		}
		if (RequestedTags.Contains(Good.GoodTag) || OfferedTags.Contains(Good.GoodTag))
		{
			return false;
		}
		RequestedTags.Add(Good.GoodTag);
	}
	return true;
}

FPGXTradeResult FPGXTradeResult::Success(FString InMessage, FPGXTradeOfferId InOfferId, FPGXTradeTransactionId InTransactionId, FPGXTradeActorId InActorId)
{
	FPGXTradeResult Result;
	Result.bSuccess = true;
	Result.Code = EPGXTradeResultCode::Success;
	Result.ActorId = InActorId;
	Result.OfferId = InOfferId;
	Result.TransactionId = InTransactionId;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXTradeResult FPGXTradeResult::Failure(EPGXTradeResultCode InCode, FString InMessage, FPGXTradeOfferId InOfferId, FPGXTradeTransactionId InTransactionId)
{
	FPGXTradeResult Result;
	Result.bSuccess = false;
	Result.Code = InCode;
	Result.OfferId = InOfferId;
	Result.TransactionId = InTransactionId;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

uint32 GetTypeHash(const FPGXTradeActorId& ActorId)
{
	return GetTypeHash(ActorId.Id);
}

uint32 GetTypeHash(const FPGXTradeOfferId& OfferId)
{
	return GetTypeHash(OfferId.Id);
}

uint32 GetTypeHash(const FPGXTradeTransactionId& TransactionId)
{
	return GetTypeHash(TransactionId.Id);
}

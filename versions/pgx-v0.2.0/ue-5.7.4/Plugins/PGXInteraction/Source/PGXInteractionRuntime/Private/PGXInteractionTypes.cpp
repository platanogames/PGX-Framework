// Copyright PGX Framework. All Rights Reserved.

#include "PGXInteractionTypes.h"

FPGXInteractionHandle FPGXInteractionHandle::NewHandle()
{
	FPGXInteractionHandle Handle;
	Handle.Id = FGuid::NewGuid();
	return Handle;
}

FPGXInteractionResult FPGXInteractionResult::Success(FPGXInteractionHandle InActionHandle, FPGXInteractionHandle InTargetHandle, EPGXInteractionActionState InState, FString InMessage)
{
	FPGXInteractionResult Result;
	Result.bSuccess = true;
	Result.Code = EPGXInteractionResultCode::Success;
	Result.State = InState;
	Result.ActionHandle = InActionHandle;
	Result.TargetHandle = InTargetHandle;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXInteractionResult FPGXInteractionResult::Failure(EPGXInteractionResultCode InCode, EPGXInteractionActionState InState, FString InMessage, FPGXInteractionHandle InActionHandle, FPGXInteractionHandle InTargetHandle)
{
	FPGXInteractionResult Result;
	Result.bSuccess = false;
	Result.Code = InCode;
	Result.State = InState;
	Result.ActionHandle = InActionHandle;
	Result.TargetHandle = InTargetHandle;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXInteractionQueryResult FPGXInteractionQueryResult::Success(FPGXInteractionPromptSnapshot InPromptSnapshot, FString InMessage)
{
	FPGXInteractionQueryResult Result;
	Result.bSuccess = true;
	Result.Code = EPGXInteractionResultCode::Success;
	Result.PromptSnapshot = MoveTemp(InPromptSnapshot);
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXInteractionQueryResult FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode InCode, FString InMessage, FPGXInteractionHandle InTargetHandle)
{
	FPGXInteractionQueryResult Result;
	Result.bSuccess = false;
	Result.Code = InCode;
	Result.PromptSnapshot.TargetHandle = InTargetHandle;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXValidationResult FPGXInteractionQueryResult::ToValidationResult() const
{
	const UEnum* EnumPtr = StaticEnum<EPGXInteractionResultCode>();
	const FString CodeName = EnumPtr
		? EnumPtr->GetNameStringByValue(static_cast<int64>(Code))
		: FString::Printf(TEXT("%d"), static_cast<int32>(Code));

	return bSuccess
		? FPGXValidationResult::MakeValid()
		: FPGXValidationResult::MakeFailure(FName(*CodeName), TEXT("InteractionQuery"), FText::FromString(Message));
}

FPGXValidationResult FPGXInteractionResult::ToValidationResult() const
{
	const UEnum* EnumPtr = StaticEnum<EPGXInteractionResultCode>();
	const FString CodeName = EnumPtr
		? EnumPtr->GetNameStringByValue(static_cast<int64>(Code))
		: FString::Printf(TEXT("%d"), static_cast<int32>(Code));

	return bSuccess
		? FPGXValidationResult::MakeValid()
		: FPGXValidationResult::MakeFailure(FName(*CodeName), TEXT("Interaction"), FText::FromString(Message));
}

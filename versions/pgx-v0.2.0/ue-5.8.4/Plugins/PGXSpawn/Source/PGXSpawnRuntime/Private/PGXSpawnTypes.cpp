// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnTypes.h"

FPGXSpawnRequestHandle FPGXSpawnRequestHandle::NewHandle()
{
	FPGXSpawnRequestHandle Handle;
	Handle.Id = FGuid::NewGuid();
	return Handle;
}

FPGXSpawnResult FPGXSpawnResult::Success(FPGXSpawnRequestHandle InHandle, EPGXSpawnRequestStatus InStatus, AActor* InSpawnedActor, FString InMessage)
{
	FPGXSpawnResult Result;
	Result.bSuccess = true;
	Result.Code = EPGXSpawnResultCode::Success;
	Result.Status = InStatus;
	Result.Handle = InHandle;
	Result.SpawnedActor = InSpawnedActor;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXSpawnResult FPGXSpawnResult::Failure(EPGXSpawnResultCode InCode, EPGXSpawnRequestStatus InStatus, FString InMessage, FPGXSpawnRequestHandle InHandle)
{
	FPGXSpawnResult Result;
	Result.bSuccess = false;
	Result.Code = InCode;
	Result.Status = InStatus;
	Result.Handle = InHandle;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXValidationResult FPGXSpawnResult::ToValidationResult() const
{
	const UEnum* EnumPtr = StaticEnum<EPGXSpawnResultCode>();
	const FString CodeName = EnumPtr
		? EnumPtr->GetNameStringByValue(static_cast<int64>(Code))
		: FString::Printf(TEXT("%d"), static_cast<int32>(Code));

	return bSuccess
		? FPGXValidationResult::MakeValid()
		: FPGXValidationResult::MakeFailure(FName(*CodeName), TEXT("Spawn"), FText::FromString(Message));
}

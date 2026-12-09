// Copyright PGX Framework. All Rights Reserved.
// Blueprint facade — BlueprintLibrary implementation.

#include "UPGXSpawnBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PGXSpawnSubsystem.h"

UPGXSpawnSubsystem* UPGXSpawnBlueprintLibrary::GetSpawnSubsystem(const UObject* WorldContext)
{
	if (!IsValid(WorldContext) || !GEngine)
	{
		return nullptr;
	}
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	if (!IsValid(World) || !World->GetGameInstance())
	{
		return nullptr;
	}
	return World->GetSubsystem<UPGXSpawnSubsystem>();
}

bool UPGXSpawnBlueprintLibrary::IsValidSpawnRequest(const FPGXSpawnRequest& Request)
{
	UClass* SpawnClass = Request.SpawnClass.Get();
	if (!SpawnClass)
	{
		return false;
	}
	if (!SpawnClass->IsChildOf(AActor::StaticClass()) || SpawnClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return false;
	}
	return UPGXSpawnSubsystem::IsValidSpawnTransform(Request.Transform);
}

FPGXSpawnRequest UPGXSpawnBlueprintLibrary::MakeSpawnRequest(TSubclassOf<AActor> Class, FTransform Transform, FGameplayTag SourceTag, int32 Priority)
{
	FPGXSpawnRequest Request;
	Request.SpawnClass = Class;
	Request.Transform = Transform;
	Request.SourceTag = SourceTag;
	Request.Priority = Priority;
	return Request;
}

FPGXSpawnClassEntry UPGXSpawnBlueprintLibrary::MakeSpawnClassEntry(TSubclassOf<AActor> Class, float Weight, int32 MinCount, int32 MaxCount)
{
	FPGXSpawnClassEntry Entry;
	Entry.Class = Class;
	Entry.Weight = FMath::Max(Weight, 0.0f);
	Entry.MinCount = FMath::Max(MinCount, 0);
	Entry.MaxCount = FMath::Max(MaxCount, 1);
	// Ensure MinCount <= MaxCount
	if (Entry.MinCount > Entry.MaxCount)
	{
		Entry.MinCount = Entry.MaxCount;
	}
	return Entry;
}

FString UPGXSpawnBlueprintLibrary::ResultCodeToString(EPGXSpawnResultCode Code)
{
	switch (Code)
	{
		case EPGXSpawnResultCode::Success:                return TEXT("Success");
		case EPGXSpawnResultCode::InvalidRequest:         return TEXT("Invalid Request");
		case EPGXSpawnResultCode::InvalidSpawnClass:     return TEXT("Invalid Spawn Class");
		case EPGXSpawnResultCode::InvalidTransform:       return TEXT("Invalid Transform");
		case EPGXSpawnResultCode::BudgetExceeded:         return TEXT("Budget Exceeded");
		case EPGXSpawnResultCode::RecordNotFound:         return TEXT("Record Not Found");
		case EPGXSpawnResultCode::AlreadyCompleted:       return TEXT("Already Completed");
		case EPGXSpawnResultCode::InternalError:          return TEXT("Internal Error");
		case EPGXSpawnResultCode::InvalidWorld:           return TEXT("Invalid World");
		case EPGXSpawnResultCode::SpawnActorFailed:      return TEXT("Spawn Actor Failed");
		default:                                          return TEXT("Unknown");
	}
}

FString UPGXSpawnBlueprintLibrary::RequestStatusToString(EPGXSpawnRequestStatus Status)
{
	switch (Status)
	{
		case EPGXSpawnRequestStatus::None:        return TEXT("None");
		case EPGXSpawnRequestStatus::Queued:      return TEXT("Queued");
		case EPGXSpawnRequestStatus::Running:     return TEXT("Running");
		case EPGXSpawnRequestStatus::Completed:   return TEXT("Completed");
		case EPGXSpawnRequestStatus::Failed:      return TEXT("Failed");
		case EPGXSpawnRequestStatus::Cancelled:   return TEXT("Cancelled");
		case EPGXSpawnRequestStatus::Expired:     return TEXT("Expired");
		default:                                  return TEXT("Unknown");
	}
}

TArray<FPGXSpawnRecord> UPGXSpawnBlueprintLibrary::FilterRecordsByStatus(const TArray<FPGXSpawnRecord>& Records, EPGXSpawnRequestStatus Status)
{
	TArray<FPGXSpawnRecord> Result;
	Result.Reserve(Records.Num());
	for (const FPGXSpawnRecord& Record : Records)
	{
		if (Record.Status == Status)
		{
			Result.Add(Record);
		}
	}
	return Result;
}

FPGXSpawnResult UPGXSpawnBlueprintLibrary::ExecuteSpawnRequest(const UObject* WorldContext, const FPGXSpawnRequest& Request)
{
	UPGXSpawnSubsystem* Spawn = GetSpawnSubsystem(WorldContext);
	if (!IsValid(Spawn))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("PGXSpawnSubsystem unavailable for world context."));
	}
	return Spawn->ExecuteSpawnRequest(Request);
}

void UPGXSpawnBlueprintLibrary::ReturnActorToPool(const UObject* WorldContext, AActor* Actor)
{
	if (UPGXSpawnSubsystem* Spawn = GetSpawnSubsystem(WorldContext); IsValid(Spawn))
	{
		Spawn->ReturnActorToPool(Actor);
	}
}

TArray<FPGXSpawnWaveSnapshot> UPGXSpawnBlueprintLibrary::GetActiveWaveStatesSnapshot(const UObject* WorldContext)
{
	const UPGXSpawnSubsystem* Spawn = GetSpawnSubsystem(WorldContext);
	return IsValid(Spawn) ? Spawn->GetActiveWaveStatesSnapshot() : TArray<FPGXSpawnWaveSnapshot>();
}

FPGXValidationResult UPGXSpawnBlueprintLibrary::ResultToValidationResult(const FPGXSpawnResult& Result)
{
	return Result.ToValidationResult();
}

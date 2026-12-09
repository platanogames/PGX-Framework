// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnPoint.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "PGXSpawnSubsystem.h"

APGXSpawnPoint::APGXSpawnPoint()
{
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
}

FPGXSpawnRequest APGXSpawnPoint::BuildSpawnRequest() const
{
	FPGXSpawnRequest Request;
	Request.SpawnClass = SpawnClass;
	Request.Transform = GetActorTransform();
	Request.SourceTag = SpawnPointTag;
	return Request;
}

FPGXSpawnResult APGXSpawnPoint::ValidateSpawnPointPolicy() const
{
	if (!SpawnClass)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidSpawnClass, EPGXSpawnRequestStatus::Failed, TEXT("Spawn point has no spawn class."));
	}
	if (!FMath::IsFinite(RespawnCooldown) || RespawnCooldown < 0.0f || MaxActiveSpawns <= 0)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidRequest, EPGXSpawnRequestStatus::Failed, TEXT("Spawn point policy is invalid."));
	}
	return FPGXSpawnResult::Success(FPGXSpawnRequestHandle(), EPGXSpawnRequestStatus::Queued, nullptr, TEXT("Spawn point policy is valid."));
}

int32 APGXSpawnPoint::GetActivePointSpawnCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AActor>& WeakActor : ActiveSpawnedActors)
	{
		if (const AActor* Actor = WeakActor.Get(); IsValid(Actor) && !Actor->IsActorBeingDestroyed())
		{
			++Count;
		}
	}
	return Count;
}

FPGXSpawnResult APGXSpawnPoint::TriggerSpawn()
{
	const FPGXSpawnResult PolicyResult = ValidateSpawnPointPolicy();
	if (!PolicyResult.bSuccess)
	{
		return PolicyResult;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World) || World->bIsTearingDown)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("Spawn point world is unavailable."));
	}

	UPGXSpawnSubsystem* SpawnSubsystem = World->GetSubsystem<UPGXSpawnSubsystem>();
	if (!IsValid(SpawnSubsystem))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("PGXSpawnSubsystem unavailable."));
	}

	ActiveSpawnedActors.RemoveAll([](const TWeakObjectPtr<AActor>& WeakActor)
	{
		const AActor* Actor = WeakActor.Get();
		return !IsValid(Actor) || Actor->IsActorBeingDestroyed();
	});

	if (ActiveSpawnedActors.Num() >= MaxActiveSpawns)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::BudgetExceeded, EPGXSpawnRequestStatus::Failed, TEXT("Spawn point active cap reached."));
	}

	const double NowWorldTime = World->GetTimeSeconds();
	if (LastTriggerWorldTimeSeconds >= 0.0 && RespawnCooldown > 0.0f && (NowWorldTime - LastTriggerWorldTimeSeconds) < static_cast<double>(RespawnCooldown))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidRequest, EPGXSpawnRequestStatus::Failed, TEXT("Spawn point cooldown active."));
	}

	const FPGXSpawnResult ExecResult = SpawnSubsystem->ExecuteSpawnRequest(BuildSpawnRequest());
	if (ExecResult.bSuccess && IsValid(ExecResult.SpawnedActor))
	{
		ActiveSpawnedActors.Add(ExecResult.SpawnedActor);
		ExecResult.SpawnedActor->OnDestroyed.AddUniqueDynamic(this, &APGXSpawnPoint::HandleSpawnedActorDestroyed);
		LastTriggerWorldTimeSeconds = NowWorldTime;
	}
	return ExecResult;
}

void APGXSpawnPoint::HandleSpawnedActorDestroyed(AActor* DestroyedActor)
{
	ActiveSpawnedActors.RemoveAll([DestroyedActor](const TWeakObjectPtr<AActor>& WeakActor)
	{
		return WeakActor.Get() == DestroyedActor || !WeakActor.IsValid();
	});
}

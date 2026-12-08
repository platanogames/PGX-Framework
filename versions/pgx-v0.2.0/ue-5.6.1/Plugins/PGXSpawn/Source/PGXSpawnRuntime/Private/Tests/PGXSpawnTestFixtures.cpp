// Copyright PGX Framework. All Rights Reserved.

#include "Tests/PGXSpawnTestFixtures.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "PGXSpawnSubsystem.h"
#include "PGXWaveDefinition.h"

APGXSpawnTestPoolableActor::APGXSpawnTestPoolableActor()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = true;
}

void APGXSpawnTestPoolableActor::BeginPlay()
{
	Super::BeginPlay();
	LifecycleSequence.Add(TEXT("BeginPlay"));

	if (bStartWaveOnBeginPlay && IsValid(ReentrantWaveDef))
	{
		bStartWaveOnBeginPlay = false;
		if (UWorld* World = GetWorld())
		{
			if (UPGXSpawnSubsystem* SpawnSub = World->GetSubsystem<UPGXSpawnSubsystem>())
			{
				SpawnSub->StartWave(ReentrantWaveDef);
			}
		}
	}

	if (bDestroyOnBeginPlay)
	{
		Destroy();
	}
}

void APGXSpawnTestPoolableActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bReturnToPoolOnEndPlay)
	{
		if (UWorld* World = GetWorld())
		{
			if (UPGXSpawnSubsystem* SpawnSub = World->GetSubsystem<UPGXSpawnSubsystem>())
			{
				SpawnSub->ReturnActorToPool(this);
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void APGXSpawnTestPoolableActor::ActivateFromPool()
{
	++ActivateCount;
	LifecycleSequence.Add(TEXT("Activate"));
}

void APGXSpawnTestPoolableActor::DeactivateToPool()
{
	++DeactivateCount;
	LifecycleSequence.Add(TEXT("Deactivate"));
}

void APGXSpawnTestPoolableActor::ResetForPool()
{
	++ResetCount;
	LifecycleSequence.Add(TEXT("Reset"));
}

APGXSpawnSelfDestroyTestActor::APGXSpawnSelfDestroyTestActor()
{
	bDestroyOnBeginPlay = true;
}

// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Interfaces/PGXPoolable.h"
#include "PGXSpawnTestFixtures.generated.h"

class UPGXWaveDefinition;

UCLASS(NotPlaceable, NotBlueprintable, Hidden, Transient)
class APGXSpawnTestPoolableActor : public AActor, public IPGXPoolable
{
	GENERATED_BODY()

public:
	APGXSpawnTestPoolableActor();

	UPROPERTY()
	int32 ActivateCount = 0;

	UPROPERTY()
	int32 DeactivateCount = 0;

	UPROPERTY()
	int32 ResetCount = 0;

	UPROPERTY()
	TArray<FString> LifecycleSequence;

	UPROPERTY()
	bool bDestroyOnBeginPlay = false;

	UPROPERTY()
	bool bReturnToPoolOnEndPlay = false;

	UPROPERTY()
	bool bStartWaveOnBeginPlay = false;

	UPROPERTY()
	TObjectPtr<UPGXWaveDefinition> ReentrantWaveDef = nullptr;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void ActivateFromPool() override;
	virtual void DeactivateToPool() override;
	virtual void ResetForPool() override;
};

UCLASS(NotPlaceable, NotBlueprintable, Hidden, Transient)
class APGXSpawnSelfDestroyTestActor : public APGXSpawnTestPoolableActor
{
	GENERATED_BODY()

public:
	APGXSpawnSelfDestroyTestActor();
};

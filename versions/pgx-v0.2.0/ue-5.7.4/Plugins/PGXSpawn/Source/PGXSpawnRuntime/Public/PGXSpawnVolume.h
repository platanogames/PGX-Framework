// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PGXSpawnVolume.generated.h"

class UBoxComponent;

/**
 * EN: Spawn volume that spawns actors at random positions within its bounds.
 * ES: Volumen de spawn que spawnea actores en posiciones aleatorias dentro de sus limites.
 */
UCLASS(BlueprintType, Blueprintable)
class PGXSPAWNRUNTIME_API APGXSpawnVolume : public AActor
{
	GENERATED_BODY()

public:
	APGXSpawnVolume();

	/** EN: Bounds component defining the volume region. / ES: Componente de limites que define la region del volumen. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spawn")
	TObjectPtr<UBoxComponent> VolumeBounds = nullptr;

	/** EN: The actor class to spawn inside this volume. / ES: La clase de actor a spawnear dentro de este volumen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawn")
	TSubclassOf<AActor> SpawnClass;

	/** EN: Maximum number of spawns allowed within this volume. / ES: Numero maximo de spawns permitidos dentro de este volumen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spawn", meta = (ClampMin = "1"))
	int32 MaxSpawnsInVolume = 5;

	UFUNCTION(BlueprintPure, Category = "PGX|Spawn")
	FVector GetRandomPointInVolume() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Spawn")
	bool IsLocationInsideVolume(const FVector& WorldLocation) const;
};

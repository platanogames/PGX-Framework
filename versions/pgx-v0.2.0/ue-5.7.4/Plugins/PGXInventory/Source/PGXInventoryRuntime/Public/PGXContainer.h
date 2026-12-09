// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PGXContainer.generated.h"

class USceneComponent;
class UPGXInventoryComponent;

/**
 * EN: World-placed container actor (chests, shops, loot).
 *     Holds a scene root and an inventory component for item storage.
 *
 * ES: Actor contenedor colocado en mundo (cofres, tiendas, loot).
 *     Contiene un componente raiz y un componente de inventario para almacenamiento de items.
 */
UCLASS(BlueprintType, Blueprintable)
class PGXINVENTORYRUNTIME_API APGXContainer : public AActor
{
	GENERATED_BODY()

public:
	APGXContainer();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container")
	TObjectPtr<USceneComponent> SceneRoot;

	/** EN: Inventory component holding this container's items / ES: Componente de inventario que contiene los items de este contenedor */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container")
	TObjectPtr<UPGXInventoryComponent> Inventory;

	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "Container")
	bool bIsLocked = false;

	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "Container")
	bool bIsOpen = false;
};

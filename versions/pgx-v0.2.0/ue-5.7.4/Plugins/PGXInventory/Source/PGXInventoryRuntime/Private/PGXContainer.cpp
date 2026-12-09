// Copyright PGX Framework. All Rights Reserved.

#include "PGXContainer.h"

#include "Components/SceneComponent.h"
#include "Net/UnrealNetwork.h"
#include "PGXInventoryComponent.h"

APGXContainer::APGXContainer()
{
	bReplicates = true;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// EN: Create inventory subobject for this container / ES: Crear subobjeto de inventario para este contenedor
	Inventory = CreateDefaultSubobject<UPGXInventoryComponent>(TEXT("Inventory"));
}

void APGXContainer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APGXContainer, bIsLocked);
	DOREPLIFETIME(APGXContainer, bIsOpen);
}

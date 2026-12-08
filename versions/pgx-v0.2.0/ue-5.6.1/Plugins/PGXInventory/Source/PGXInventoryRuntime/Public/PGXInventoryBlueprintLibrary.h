// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXInventoryTypes.h"
#include "PGXInventoryBlueprintLibrary.generated.h"

class UPGXInventoryComponent;
class UPGXInventorySubsystem;
class UPGXItemDefinition;

/**
 * EN: Blueprint entry point for PGXInventory subsystem and tag-based inventory operations.
 * ES: Punto de entrada Blueprint para subsistema PGXInventory y operaciones por tag.
 */
UCLASS()
class PGXINVENTORYRUNTIME_API UPGXInventoryBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "PGX|Inventory|Query", meta = (WorldContext = "WorldContextObject"))
	static UPGXInventorySubsystem* GetInventorySubsystem(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory|Advanced", meta = (WorldContext = "WorldContextObject"))
	static FPGXInventoryResult RegisterItemDefinition(const UObject* WorldContextObject, const UPGXItemDefinition* Definition);

	UFUNCTION(BlueprintPure, Category = "PGX|Inventory|Query", meta = (WorldContext = "WorldContextObject"))
	static const UPGXItemDefinition* FindItemDefinitionByTag(const UObject* WorldContextObject, FGameplayTag ItemTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	static FPGXInventoryResult TransferBetweenInventories(
		UPGXInventoryComponent* Source,
		UPGXInventoryComponent* Destination,
		const UPGXItemDefinition* Definition,
		int32 Quantity);

	UFUNCTION(BlueprintPure, Category = "PGX|Inventory|Query", meta = (WorldContext = "WorldContextObject"))
	static int32 GetRegisteredInventoryCount(const UObject* WorldContextObject);
};

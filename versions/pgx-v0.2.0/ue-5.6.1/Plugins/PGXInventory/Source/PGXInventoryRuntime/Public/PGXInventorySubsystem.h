// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "GameplayTagContainer.h"
#include "Interfaces/PGXTaggedRegistry.h"
#include "PGXInventoryTypes.h"
#include "PGXInventorySubsystem.generated.h"

class UPGXInventoryComponent;
class UPGXItemDefinition;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPGXGlobalInventoryChanged, const FPGXInventoryChangeEvent&, Event);

/**
 * EN: Global inventory manager.
 *     Tracks active inventories, maintains a tag-to-definition catalog,
 *     and coordinates tag-addressed and cross-inventory transfers.
 *
 * ES: Manager global de inventarios.
 *     Trackea inventarios activos, mantiene catalogo de definiciones por tag
 *     y coordina transferencias por tag y entre inventarios.
 */
UCLASS(BlueprintType)
class PGXINVENTORYRUNTIME_API UPGXInventorySubsystem : public UPGXGameInstanceSubsystem, public IPGXTaggedRegistry
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem Interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

	//~ Begin IPGXTaggedRegistry
	virtual bool HasEntryByTag(FGameplayTag Tag) const override;
	virtual int32 GetCount() const override;
	virtual void GetSnapshot(TArray<FGameplayTag>& OutTags) const override;
	//~ End IPGXTaggedRegistry

	UPROPERTY(BlueprintAssignable, Category = "PGX|Inventory|Events")
	FOnPGXGlobalInventoryChanged OnGlobalInventoryChanged;

	bool IsInventorySubsystemInitialized() const { return bInitialized; }

	// Inventory tracking
	void RegisterInventory(UPGXInventoryComponent* Inventory);
	void UnregisterInventory(UPGXInventoryComponent* Inventory);
	UPGXInventoryComponent* FindInventoryById(const FGuid& InventoryId) const;
	int32 GetRegisteredInventoryCount() const;
	TArray<UPGXInventoryComponent*> GetRegisteredInventoriesSnapshot() const;

	// Item definition catalog (FGameplayTag -> UPGXItemDefinition*)
	FPGXInventoryResult RegisterItemDefinition(const UPGXItemDefinition* Definition);
	bool UnregisterItemDefinition(FGameplayTag ItemTag);
	const UPGXItemDefinition* FindItemDefinitionByTag(FGameplayTag ItemTag) const;
	TArray<const UPGXItemDefinition*> GetRegisteredItemDefinitionsSnapshot() const;

	// Cross-inventory safe transfer
	FPGXInventoryResult TransferBetweenInventories(
		UPGXInventoryComponent* Source,
		UPGXInventoryComponent* Destination,
		const UPGXItemDefinition* Definition,
		int32 Quantity);

	void NotifyInventoryChanged(const FPGXInventoryChangeEvent& Event);

private:
	void PruneInvalidInventories() const;

	UPROPERTY(Transient)
	bool bInitialized = false;

	UPROPERTY(Transient)
	mutable TArray<TWeakObjectPtr<UPGXInventoryComponent>> RegisteredInventories;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<const UPGXItemDefinition>> ItemDefinitionsByTag;
};

// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "PGXInventoryTypes.h"
#include "PGXInventoryComponent.generated.h"

class AActor;
class UPGXItemDefinition;
class UPGXItemInstance;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPGXInventoryChanged, const FPGXInventoryChangeEvent&, Event);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPGXInventoryChangedNative, const FPGXInventoryChangeEvent&);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnPGXInventoryItemUsed, const UPGXItemDefinition*, Definition, AActor*, Instigator, bool, bConsumed);

/**
 * EN: Inventory component with slots, weight, stack conservation, and tag/batch policies.
 *     Attach to any actor that needs generic item containment.
 *
 * ES: Componente de inventario con enforcement de slots, peso, conservacion y politicas por tag/lote.
 *     Adjuntar a cualquier actor que necesite contencion generica de items.
 */
UCLASS(ClassGroup=(PGX), meta=(BlueprintSpawnableComponent))
class PGXINVENTORYRUNTIME_API UPGXInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPGXInventoryComponent();

	//~ Begin UObject / UActorComponent Interface
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ReadyForReplication() override;
	//~ End UObject / UActorComponent Interface

	/** EN: Stable identifier for subsystem lookup and snapshot persistence / ES: Identificador estable para consulta y snapshots */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "PGX|Inventory")
	FGuid InventoryId;

	/** EN: Maximum number of inventory slots / ES: Numero maximo de slots de inventario */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "PGX|Inventory", meta = (ClampMin = "0"))
	int32 MaxSlots = 20;

	/** EN: Maximum total weight the inventory can hold / ES: Peso total maximo que el inventario puede contener */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "PGX|Inventory", meta = (ClampMin = "0.0"))
	float MaxWeight = 100.0f;

	/** EN: Optional item category allow-list (empty allows all items) / ES: Lista opcional de categorias permitidas (vacia permite todos) */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory", meta = (Categories = "PGX.Inventory.Category"))
	FGameplayTagContainer AllowedCategoryTags;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Inventory|Events")
	FOnPGXInventoryChanged OnInventoryChanged;

	FOnPGXInventoryChangedNative OnInventoryChangedNative;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Inventory|Events")
	FOnPGXInventoryItemUsed OnItemUsed;

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult AddItem(const UPGXItemDefinition* Definition, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult RemoveItem(const UPGXItemDefinition* Definition, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult TransferItemTo(UPGXInventoryComponent* Destination, const UPGXItemDefinition* Definition, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult AddItemByTag(FGameplayTag ItemTag, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult RemoveItemByTag(FGameplayTag ItemTag, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult TransferItemToByTag(UPGXInventoryComponent* Destination, FGameplayTag ItemTag, int32 Quantity);

	/**
	 * EN: Atomically consume Inputs and grant Outputs. Rolls back completely on any failure.
	 * ES: Consume Inputs y otorga Outputs atomicamente. Revierte completamente ante cualquier fallo.
	 */
	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult TryExchangeBatch(const TArray<FPGXInventoryBatchEntry>& InputsToConsume, const TArray<FPGXInventoryBatchEntry>& OutputsToGrant);

	/**
	 * EN: Execute Definition->OnUse(Instigator), enforcing consumable cooldown and bConsumeOnUse policy.
	 * ES: Ejecuta Definition->OnUse(Instigator), aplicando cooldown y politica bConsumeOnUse.
	 */
	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult TryUseItem(const UPGXItemDefinition* Definition, AActor* Instigator = nullptr);

	UFUNCTION(BlueprintPure, Category = "PGX|Inventory")
	int32 GetItemQuantity(const UPGXItemDefinition* Definition) const;

	UFUNCTION(BlueprintPure, Category = "PGX|Inventory")
	bool HasItemQuantity(const UPGXItemDefinition* Definition, int32 Quantity) const;

	UFUNCTION(BlueprintPure, Category = "PGX|Inventory")
	int32 GetUsedSlotCount() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Inventory")
	float GetCurrentWeight() const;

	/**
	 * EN: Returns defensive snapshot copies of live stacks (mutating returned objects never mutates inventory).
	 * ES: Retorna copias defensivas snapshot de los stacks (mutar los objetos devueltos no muta el inventario).
	 */
	UFUNCTION(BlueprintPure, Category = "PGX|Inventory")
	TArray<UPGXItemInstance*> GetItemsSnapshot() const;

	/**
	 * EN: Returns immutable value DTO snapshots of current inventory stacks.
	 * ES: Retorna snapshots DTO inmutables por valor de los stacks actuales.
	 */
	UFUNCTION(BlueprintPure, Category = "PGX|Inventory")
	TArray<FPGXInventoryItemSnapshot> GetItemEntriesSnapshot() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Inventory")
	FPGXInventorySaveSnapshot CaptureInventorySnapshot() const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	FPGXInventoryResult RestoreInventorySnapshot(const FPGXInventorySaveSnapshot& Snapshot);

	UFUNCTION(BlueprintCallable, Category = "PGX|Inventory")
	void ClearInventory();

	const FGuid& GetInventoryId() const { return InventoryId; }

private:
	struct FStackUndoEntry
	{
		TObjectPtr<UPGXItemInstance> Instance = nullptr;
		int32 OriginalIndex = INDEX_NONE;
		int32 PreviousStackCount = 0;
		bool bWasRemoved = false;
	};

	bool HasMutationAuthority() const;
	bool CanAcceptQuantity(const UPGXItemDefinition* Definition, int32 Quantity, EPGXInventoryResultCode& OutFailureCode, FString& OutFailureMessage) const;
	UPGXItemInstance* CreateStack(const UPGXItemDefinition* Definition, int32 Quantity);
	void PruneInvalidStacks();
	int64 GetItemQuantity64(const UPGXItemDefinition* Definition) const;
	int64 GetAvailableStackSpace64(const UPGXItemDefinition* Definition) const;
	int32 GetAvailableStackSpace(const UPGXItemDefinition* Definition) const;
	double GetCurrentWeightDouble() const;
	int32 GetFreeSlotCount() const;
	static int32 GetDefinitionMaxStackSize(const UPGXItemDefinition* Definition);
	static double GetDefinitionUnitWeightDouble(const UPGXItemDefinition* Definition);
	const UPGXItemDefinition* ResolveDefinitionForBatchEntry(const FPGXInventoryBatchEntry& Entry) const;
	double GetCurrentTimeSeconds() const;
	void RegisterWithSubsystem();
	void UnregisterFromSubsystem();
	void EmitChangeEvent(EPGXInventoryChangeOp Operation, const UPGXItemDefinition* Definition, int32 DeltaQuantity, UPGXInventoryComponent* Counterparty = nullptr);
	FPGXInventoryResult RemoveInternalWithUndo(const UPGXItemDefinition* Definition, int32 Quantity, TArray<FStackUndoEntry>& OutUndoEntries);
	void RestoreFromUndoEntries(const TArray<FStackUndoEntry>& UndoEntries);

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "PGX|Inventory", Transient, meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UPGXItemInstance>> Items;

	UPROPERTY(Transient)
	TMap<TObjectPtr<const UPGXItemDefinition>, double> CooldownEndTimes;

	int64 ChangeSequenceCounter = 0;
};

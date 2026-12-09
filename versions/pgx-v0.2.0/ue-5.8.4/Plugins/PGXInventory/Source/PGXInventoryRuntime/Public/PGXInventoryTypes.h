// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Observability/PGXValidationResult.h"
#include "PGXInventoryTypes.generated.h"

class UPGXInventoryComponent;
class UPGXItemDefinition;

/** EN: Typed result codes for inventory operations / ES: Codigos tipados para operaciones de inventario */
UENUM(BlueprintType)
enum class EPGXInventoryResultCode : uint8
{
	Success = 0 UMETA(DisplayName = "Success"),
	InvalidDefinition = 1 UMETA(DisplayName = "Invalid Definition"),
	InvalidQuantity = 2 UMETA(DisplayName = "Invalid Quantity"),
	SourceMissing = 3 UMETA(DisplayName = "Source Missing"),
	DestinationMissing = 4 UMETA(DisplayName = "Destination Missing"),
	InsufficientQuantity = 5 UMETA(DisplayName = "Insufficient Quantity"),
	SlotCapacityExceeded = 6 UMETA(DisplayName = "Slot Capacity Exceeded"),
	WeightCapacityExceeded = 7 UMETA(DisplayName = "Weight Capacity Exceeded"),
	InternalError = 8 UMETA(DisplayName = "Internal Error"),
	Unauthorized = 9 UMETA(DisplayName = "Unauthorized"),
	CooldownActive = 10 UMETA(DisplayName = "Cooldown Active"),
	UseRejected = 11 UMETA(DisplayName = "Use Rejected")
};

/** EN: Inventory mutation operation type / ES: Tipo de operacion de mutacion de inventario */
UENUM(BlueprintType)
enum class EPGXInventoryChangeOp : uint8
{
	Added = 0 UMETA(DisplayName = "Added"),
	Removed = 1 UMETA(DisplayName = "Removed"),
	TransferredOut = 2 UMETA(DisplayName = "Transferred Out"),
	TransferredIn = 3 UMETA(DisplayName = "Transferred In"),
	Cleared = 4 UMETA(DisplayName = "Cleared"),
	Restored = 5 UMETA(DisplayName = "Restored"),
	Used = 6 UMETA(DisplayName = "Used")
};

/** EN: Immutable value snapshot of an inventory stack / ES: Snapshot inmutable por valor de un stack */
USTRUCT(BlueprintType)
struct PGXINVENTORYRUNTIME_API FPGXInventoryItemSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	TObjectPtr<const UPGXItemDefinition> Definition = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory", meta = (Categories = "PGX.Inventory.Item"))
	FGameplayTag ItemTag;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	int32 StackCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	float StackWeight = 0.0f;
};

/** EN: Serializable value record for inventory persistence snapshots / ES: Registro serializable para snapshots de persistencia */
USTRUCT(BlueprintType)
struct PGXINVENTORYRUNTIME_API FPGXInventorySlotSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory", meta = (Categories = "PGX.Inventory.Item"))
	FGameplayTag ItemTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory")
	FSoftObjectPath DefinitionPath;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory", meta = (ClampMin = "1"))
	int32 StackCount = 1;
};

/** EN: Value snapshot of an entire inventory component for save/restore adapters / ES: Snapshot por valor de un componente de inventario */
USTRUCT(BlueprintType)
struct PGXINVENTORYRUNTIME_API FPGXInventorySaveSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory")
	FGuid InventoryId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory")
	int32 MaxSlots = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory")
	float MaxWeight = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory")
	TArray<FPGXInventorySlotSnapshot> Slots;
};

/** EN: Batch exchange line item (supports direct definition or ItemTag lookup) / ES: Linea de intercambio por lote */
USTRUCT(BlueprintType)
struct PGXINVENTORYRUNTIME_API FPGXInventoryBatchEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory")
	TObjectPtr<const UPGXItemDefinition> Definition = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory", meta = (Categories = "PGX.Inventory.Item"))
	FGameplayTag ItemTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Inventory", meta = (ClampMin = "1"))
	int32 Quantity = 1;
};

/** EN: Event payload emitted when inventory contents change / ES: Payload de evento emitido al cambiar el inventario */
USTRUCT(BlueprintType)
struct PGXINVENTORYRUNTIME_API FPGXInventoryChangeEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	int64 SequenceId = 0;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	FGuid InventoryId;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	EPGXInventoryChangeOp Operation = EPGXInventoryChangeOp::Added;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	TObjectPtr<const UPGXItemDefinition> Definition = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory", meta = (Categories = "PGX.Inventory.Item"))
	FGameplayTag ItemTag;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	int32 DeltaQuantity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	int32 NewTotalQuantity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	TWeakObjectPtr<UPGXInventoryComponent> Inventory;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	TWeakObjectPtr<UPGXInventoryComponent> CounterpartyInventory;
};

/** EN: Detailed result for inventory mutations / ES: Resultado detallado para mutaciones de inventario */
USTRUCT(BlueprintType)
struct PGXINVENTORYRUNTIME_API FPGXInventoryResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	EPGXInventoryResultCode Code = EPGXInventoryResultCode::InternalError;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	TObjectPtr<const UPGXItemDefinition> Definition = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	int32 RequestedQuantity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	int32 AffectedQuantity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Inventory")
	FString Message;

	static FPGXInventoryResult Success(const UPGXItemDefinition* InDefinition, int32 InRequestedQuantity, int32 InAffectedQuantity, FString InMessage = FString());
	static FPGXInventoryResult Failure(EPGXInventoryResultCode InCode, const UPGXItemDefinition* InDefinition, int32 InRequestedQuantity, FString InMessage);

	/**
	 * EN: Convert to the canonical FPGXValidationResult for cross-cutting concerns.
	 * ES: Convertir al FPGXValidationResult canonico para concerns transversales.
	 */
	FPGXValidationResult ToValidationResult() const
	{
		if (bSuccess)
		{
			return FPGXValidationResult::MakeValid();
		}
		const FString RawEnumName = StaticEnum<EPGXInventoryResultCode>()->GetNameStringByValue(static_cast<int64>(Code));
		FPGXValidationResult R;
		R.AddError(FName(*RawEnumName), FString(), FText::FromString(Message));
		return R;
	}
};

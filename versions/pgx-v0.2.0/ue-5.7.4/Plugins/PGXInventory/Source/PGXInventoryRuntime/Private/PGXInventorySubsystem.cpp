// Copyright PGX Framework. All Rights Reserved.

#include "PGXInventorySubsystem.h"

#include "Messages/PGXMessageSubsystem.h"
#include "PGXInventoryComponent.h"
#include "PGXInventoryRuntime.h"
#include "PGXItemDefinition.h"

void UPGXInventorySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UPGXMessageSubsystem>();
	RegisteredInventories.Reset();
	ItemDefinitionsByTag.Reset();
	bInitialized = true;
	UE_LOG(LogPGXInventory, Log, TEXT("PGXInventorySubsystem: Initialized."));
}

void UPGXInventorySubsystem::Deinitialize()
{
	RegisteredInventories.Reset();
	ItemDefinitionsByTag.Reset();
	bInitialized = false;
	UE_LOG(LogPGXInventory, Log, TEXT("PGXInventorySubsystem: Deinitialized."));
	Super::Deinitialize();
}

bool UPGXInventorySubsystem::HasEntryByTag(FGameplayTag Tag) const
{
	return Tag.IsValid() && ItemDefinitionsByTag.Contains(Tag);
}

int32 UPGXInventorySubsystem::GetCount() const
{
	return ItemDefinitionsByTag.Num();
}

void UPGXInventorySubsystem::GetSnapshot(TArray<FGameplayTag>& OutTags) const
{
	OutTags.Reset();
	OutTags.Reserve(ItemDefinitionsByTag.Num());
	for (const TPair<FGameplayTag, TObjectPtr<const UPGXItemDefinition>>& Pair : ItemDefinitionsByTag)
	{
		if (Pair.Key.IsValid() && IsValid(Pair.Value))
		{
			OutTags.Add(Pair.Key);
		}
	}
	OutTags.Sort([](const FGameplayTag& A, const FGameplayTag& B)
	{
		return A.GetTagName().LexicalLess(B.GetTagName());
	});
}

void UPGXInventorySubsystem::PruneInvalidInventories() const
{
	RegisteredInventories.RemoveAll([](const TWeakObjectPtr<UPGXInventoryComponent>& WeakInv)
	{
		return !WeakInv.IsValid();
	});
}

void UPGXInventorySubsystem::RegisterInventory(UPGXInventoryComponent* Inventory)
{
	if (!bInitialized || !IsValid(Inventory) || Inventory->HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}

	PruneInvalidInventories();
	const bool bAlreadyRegistered = RegisteredInventories.ContainsByPredicate([Inventory](const TWeakObjectPtr<UPGXInventoryComponent>& WeakInv)
	{
		return WeakInv.Get() == Inventory;
	});
	if (!bAlreadyRegistered)
	{
		RegisteredInventories.Add(Inventory);
	}
}

void UPGXInventorySubsystem::UnregisterInventory(UPGXInventoryComponent* Inventory)
{
	RegisteredInventories.RemoveAll([Inventory](const TWeakObjectPtr<UPGXInventoryComponent>& WeakInv)
	{
		return !WeakInv.IsValid() || WeakInv.Get() == Inventory;
	});
}

UPGXInventoryComponent* UPGXInventorySubsystem::FindInventoryById(const FGuid& InventoryId) const
{
	if (!InventoryId.IsValid())
	{
		return nullptr;
	}

	PruneInvalidInventories();
	for (const TWeakObjectPtr<UPGXInventoryComponent>& WeakInv : RegisteredInventories)
	{
		if (UPGXInventoryComponent* Inv = WeakInv.Get())
		{
			if (IsValid(Inv) && Inv->GetInventoryId() == InventoryId)
			{
				return Inv;
			}
		}
	}
	return nullptr;
}

int32 UPGXInventorySubsystem::GetRegisteredInventoryCount() const
{
	PruneInvalidInventories();
	return RegisteredInventories.Num();
}

TArray<UPGXInventoryComponent*> UPGXInventorySubsystem::GetRegisteredInventoriesSnapshot() const
{
	PruneInvalidInventories();
	TArray<UPGXInventoryComponent*> Snapshot;
	Snapshot.Reserve(RegisteredInventories.Num());
	for (const TWeakObjectPtr<UPGXInventoryComponent>& WeakInv : RegisteredInventories)
	{
		if (UPGXInventoryComponent* Inv = WeakInv.Get())
		{
			if (IsValid(Inv))
			{
				Snapshot.Add(Inv);
			}
		}
	}
	return Snapshot;
}

FPGXInventoryResult UPGXInventorySubsystem::RegisterItemDefinition(const UPGXItemDefinition* Definition)
{
	if (!IsValid(Definition) || Definition->HasAnyFlags(RF_ClassDefaultObject) || !Definition->ItemTag.IsValid())
	{
		return FPGXInventoryResult::Failure(
			EPGXInventoryResultCode::InvalidDefinition,
			Definition,
			0,
			TEXT("Item definition must be valid and carry a valid ItemTag."));
	}

	if (const TObjectPtr<const UPGXItemDefinition>* Existing = ItemDefinitionsByTag.Find(Definition->ItemTag))
	{
		if (*Existing == Definition)
		{
			return FPGXInventoryResult::Success(Definition, 1, 0, TEXT("Item definition already registered."));
		}
		return FPGXInventoryResult::Failure(
			EPGXInventoryResultCode::InvalidDefinition,
			Definition,
			0,
			FString::Printf(TEXT("Duplicate ItemTag '%s' already registered to another definition."), *Definition->ItemTag.ToString()));
	}

	ItemDefinitionsByTag.Add(Definition->ItemTag, Definition);
	return FPGXInventoryResult::Success(Definition, 1, 1, TEXT("Item definition registered."));
}

bool UPGXInventorySubsystem::UnregisterItemDefinition(FGameplayTag ItemTag)
{
	if (!ItemTag.IsValid())
	{
		return false;
	}
	return ItemDefinitionsByTag.Remove(ItemTag) > 0;
}

const UPGXItemDefinition* UPGXInventorySubsystem::FindItemDefinitionByTag(FGameplayTag ItemTag) const
{
	if (!ItemTag.IsValid())
	{
		return nullptr;
	}
	const TObjectPtr<const UPGXItemDefinition>* Found = ItemDefinitionsByTag.Find(ItemTag);
	return (Found && IsValid(*Found)) ? Found->Get() : nullptr;
}

TArray<const UPGXItemDefinition*> UPGXInventorySubsystem::GetRegisteredItemDefinitionsSnapshot() const
{
	TArray<const UPGXItemDefinition*> Snapshot;
	Snapshot.Reserve(ItemDefinitionsByTag.Num());
	for (const TPair<FGameplayTag, TObjectPtr<const UPGXItemDefinition>>& Pair : ItemDefinitionsByTag)
	{
		if (IsValid(Pair.Value))
		{
			Snapshot.Add(Pair.Value.Get());
		}
	}
	Snapshot.Sort([](const UPGXItemDefinition& A, const UPGXItemDefinition& B)
	{
		return A.ItemTag.GetTagName().LexicalLess(B.ItemTag.GetTagName());
	});
	return Snapshot;
}

FPGXInventoryResult UPGXInventorySubsystem::TransferBetweenInventories(
	UPGXInventoryComponent* Source,
	UPGXInventoryComponent* Destination,
	const UPGXItemDefinition* Definition,
	int32 Quantity)
{
	if (!IsValid(Source) || Source->HasAnyFlags(RF_ClassDefaultObject))
	{
		return FPGXInventoryResult::Failure(
			EPGXInventoryResultCode::SourceMissing,
			Definition,
			Quantity,
			TEXT("Source inventory missing."));
	}

	return Source->TransferItemTo(Destination, Definition, Quantity);
}

void UPGXInventorySubsystem::NotifyInventoryChanged(const FPGXInventoryChangeEvent& Event)
{
	if (bInitialized)
	{
		OnGlobalInventoryChanged.Broadcast(Event);
	}
}

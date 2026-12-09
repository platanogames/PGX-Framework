// Copyright PGX Framework. All Rights Reserved.

#include "PGXInventoryComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Logging/PGXLogMacros.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "PGXInventoryRuntime.h"
#include "PGXInventorySubsystem.h"
#include "PGXItemDefinition.h"
#include "PGXItemInstance.h"
#include "Tags/PGXInventoryTags.h"
#include "UObject/Package.h"

namespace PGXInventoryComponentPrivate
{
	constexpr double WeightTolerance = 1e-5;
}

UPGXInventoryComponent::UPGXInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
}

void UPGXInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPGXInventoryComponent, InventoryId);
	DOREPLIFETIME(UPGXInventoryComponent, MaxSlots);
	DOREPLIFETIME(UPGXInventoryComponent, MaxWeight);
	DOREPLIFETIME(UPGXInventoryComponent, AllowedCategoryTags);
	DOREPLIFETIME(UPGXInventoryComponent, Items);
}

void UPGXInventoryComponent::OnRegister()
{
	Super::OnRegister();
	if (!InventoryId.IsValid())
	{
		InventoryId = FGuid::NewGuid();
	}
	RegisterWithSubsystem();
}

void UPGXInventoryComponent::OnUnregister()
{
	UnregisterFromSubsystem();
	Super::OnUnregister();
}

void UPGXInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!InventoryId.IsValid())
	{
		InventoryId = FGuid::NewGuid();
	}
	RegisterWithSubsystem();
}

void UPGXInventoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterFromSubsystem();
	CooldownEndTimes.Reset();
	Super::EndPlay(EndPlayReason);
}

void UPGXInventoryComponent::ReadyForReplication()
{
	Super::ReadyForReplication();
	if (IsUsingRegisteredSubObjectList())
	{
		for (UPGXItemInstance* Item : Items)
		{
			if (IsValid(Item))
			{
				AddReplicatedSubObject(Item);
			}
		}
	}
}

bool UPGXInventoryComponent::HasMutationAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	if (!IsValid(OwnerActor))
	{
		return true;
	}

	const UWorld* World = OwnerActor->GetWorld();
	if (!IsValid(World))
	{
		return true;
	}

	return OwnerActor->HasAuthority();
}

double UPGXInventoryComponent::GetCurrentTimeSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : FPlatformTime::Seconds();
}

void UPGXInventoryComponent::RegisterWithSubsystem()
{
	const UWorld* World = GetWorld();
	if (!IsValid(World) || World->bIsTearingDown)
	{
		return;
	}
	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UPGXInventorySubsystem* Sub = GI->GetSubsystem<UPGXInventorySubsystem>())
		{
			Sub->RegisterInventory(this);
		}
	}
}

void UPGXInventoryComponent::UnregisterFromSubsystem()
{
	const UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}
	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UPGXInventorySubsystem* Sub = GI->GetSubsystem<UPGXInventorySubsystem>())
		{
			Sub->UnregisterInventory(this);
		}
	}
}

void UPGXInventoryComponent::EmitChangeEvent(
	EPGXInventoryChangeOp Operation,
	const UPGXItemDefinition* Definition,
	int32 DeltaQuantity,
	UPGXInventoryComponent* Counterparty)
{
	if (!InventoryId.IsValid())
	{
		InventoryId = FGuid::NewGuid();
	}

	FPGXInventoryChangeEvent Event;
	Event.SequenceId = ++ChangeSequenceCounter;
	Event.InventoryId = InventoryId;
	Event.Operation = Operation;
	Event.Definition = Definition;
	Event.ItemTag = IsValid(Definition) ? Definition->ItemTag : FGameplayTag();
	Event.DeltaQuantity = DeltaQuantity;
	Event.NewTotalQuantity = IsValid(Definition) ? GetItemQuantity(Definition) : 0;
	Event.Inventory = this;
	Event.CounterpartyInventory = Counterparty;

	OnInventoryChanged.Broadcast(Event);
	OnInventoryChangedNative.Broadcast(Event);

	const UWorld* World = GetWorld();
	if (IsValid(World) && !World->bIsTearingDown && World->GetGameInstance())
	{
		if (UPGXInventorySubsystem* InvSub = World->GetGameInstance()->GetSubsystem<UPGXInventorySubsystem>())
		{
			InvSub->NotifyInventoryChanged(Event);
		}
		if (UPGXMessageSubsystem* MsgSub = UPGXMessageSubsystem::Get(this))
		{
			const FGameplayTag Channel = TAG_PGX_Inventory_Event_Changed.GetTag();
			if (Channel.IsValid())
			{
				MsgSub->BroadcastMessage(Channel, Event);
			}
		}
	}
}

void UPGXInventoryComponent::PruneInvalidStacks()
{
	for (int32 Index = Items.Num() - 1; Index >= 0; --Index)
	{
		UPGXItemInstance* Item = Items[Index];
		if (!IsValid(Item) || !IsValid(Item->Definition) || Item->StackCount <= 0)
		{
			if (IsValid(Item) && IsReadyForReplication() && IsUsingRegisteredSubObjectList())
			{
				RemoveReplicatedSubObject(Item);
			}
			Items.RemoveAt(Index, 1, EAllowShrinking::No);
		}
	}
}

FPGXInventoryResult UPGXInventoryComponent::AddItem(const UPGXItemDefinition* Definition, int32 Quantity)
{
	if (!HasMutationAuthority())
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::Unauthorized, Definition, Quantity, TEXT("Inventory mutation requires authority."));
	}
	if (!IsValid(Definition))
	{
		PGX_LOG_WARNING(LogPGXInventory, TEXT("PGXInventory: AddItem rejected invalid definition"));
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidDefinition, Definition, Quantity, TEXT("Invalid item definition."));
	}
	if (Quantity <= 0)
	{
		PGX_LOG_WARNING(LogPGXInventory, TEXT("PGXInventory: AddItem rejected invalid quantity %d"), Quantity);
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidQuantity, Definition, Quantity, TEXT("Invalid item quantity."));
	}

	PruneInvalidStacks();

	EPGXInventoryResultCode FailureCode = EPGXInventoryResultCode::InternalError;
	FString FailureMessage;
	if (!CanAcceptQuantity(Definition, Quantity, FailureCode, FailureMessage))
	{
		PGX_LOG_WARNING(LogPGXInventory, TEXT("PGXInventory: AddItem rejected %d units: %s"), Quantity, *FailureMessage);
		return FPGXInventoryResult::Failure(FailureCode, Definition, Quantity, FailureMessage);
	}

	int32 RemainingQuantity = Quantity;
	for (UPGXItemInstance* Item : Items)
	{
		if (!IsValid(Item) || !Item->CanStackWith(Definition))
		{
			continue;
		}

		const int32 QuantityToMerge = FMath::Min(RemainingQuantity, Item->GetAvailableStackSpace());
		Item->StackCount += QuantityToMerge;
		RemainingQuantity -= QuantityToMerge;
		if (RemainingQuantity <= 0)
		{
			break;
		}
	}

	const int32 MaxStackSize = GetDefinitionMaxStackSize(Definition);
	while (RemainingQuantity > 0)
	{
		const int32 StackQuantity = FMath::Min(RemainingQuantity, MaxStackSize);
		Items.Add(CreateStack(Definition, StackQuantity));
		RemainingQuantity -= StackQuantity;
	}

	EmitChangeEvent(EPGXInventoryChangeOp::Added, Definition, Quantity);
	return FPGXInventoryResult::Success(Definition, Quantity, Quantity, TEXT("Item quantity added."));
}

FPGXInventoryResult UPGXInventoryComponent::RemoveInternalWithUndo(const UPGXItemDefinition* Definition, int32 Quantity, TArray<FStackUndoEntry>& OutUndoEntries)
{
	OutUndoEntries.Reset();
	if (!HasMutationAuthority())
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::Unauthorized, Definition, Quantity, TEXT("Inventory mutation requires authority."));
	}
	if (!IsValid(Definition))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidDefinition, Definition, Quantity, TEXT("Invalid item definition."));
	}
	if (Quantity <= 0)
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidQuantity, Definition, Quantity, TEXT("Invalid item quantity."));
	}

	PruneInvalidStacks();

	if (GetItemQuantity64(Definition) < static_cast<int64>(Quantity))
	{
		PGX_LOG_WARNING(LogPGXInventory, TEXT("PGXInventory: RemoveItem insufficient quantity requested=%d available=%d"), Quantity, GetItemQuantity(Definition));
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InsufficientQuantity, Definition, Quantity, TEXT("Insufficient item quantity."));
	}

	int32 RemainingQuantity = Quantity;
	for (int32 Index = Items.Num() - 1; Index >= 0 && RemainingQuantity > 0; --Index)
	{
		UPGXItemInstance* Item = Items[Index];
		if (!IsValid(Item) || Item->Definition != Definition || Item->StackCount <= 0)
		{
			continue;
		}

		FStackUndoEntry Undo;
		Undo.Instance = Item;
		Undo.OriginalIndex = Index;
		Undo.PreviousStackCount = Item->StackCount;

		const int32 QuantityToRemove = FMath::Min(RemainingQuantity, Item->StackCount);
		Item->StackCount -= QuantityToRemove;
		RemainingQuantity -= QuantityToRemove;
		if (Item->StackCount <= 0)
		{
			Undo.bWasRemoved = true;
			if (IsReadyForReplication() && IsUsingRegisteredSubObjectList())
			{
				RemoveReplicatedSubObject(Item);
			}
			Items.RemoveAt(Index, 1, EAllowShrinking::No);
		}
		OutUndoEntries.Add(Undo);
	}

	return FPGXInventoryResult::Success(Definition, Quantity, Quantity, TEXT("Item quantity removed."));
}

void UPGXInventoryComponent::RestoreFromUndoEntries(const TArray<FStackUndoEntry>& UndoEntries)
{
	// UndoEntries were recorded from highest index down to lowest index; restore in reverse order so indices match.
	for (int32 EntryIdx = UndoEntries.Num() - 1; EntryIdx >= 0; --EntryIdx)
	{
		const FStackUndoEntry& Undo = UndoEntries[EntryIdx];
		if (!IsValid(Undo.Instance))
		{
			continue;
		}
		Undo.Instance->StackCount = Undo.PreviousStackCount;
		if (Undo.bWasRemoved)
		{
			const int32 InsertIndex = FMath::Clamp(Undo.OriginalIndex, 0, Items.Num());
			Items.Insert(Undo.Instance, InsertIndex);
			if (IsReadyForReplication() && IsUsingRegisteredSubObjectList())
			{
				AddReplicatedSubObject(Undo.Instance);
			}
		}
	}
}

FPGXInventoryResult UPGXInventoryComponent::RemoveItem(const UPGXItemDefinition* Definition, int32 Quantity)
{
	TArray<FStackUndoEntry> UndoEntries;
	const FPGXInventoryResult Result = RemoveInternalWithUndo(Definition, Quantity, UndoEntries);
	if (Result.bSuccess)
	{
		EmitChangeEvent(EPGXInventoryChangeOp::Removed, Definition, -Quantity);
	}
	return Result;
}

FPGXInventoryResult UPGXInventoryComponent::TransferItemTo(UPGXInventoryComponent* Destination, const UPGXItemDefinition* Definition, int32 Quantity)
{
	if (!HasMutationAuthority())
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::Unauthorized, Definition, Quantity, TEXT("Inventory transfer requires source authority."));
	}
	if (!IsValid(Destination) || Destination->HasAnyFlags(RF_ClassDefaultObject))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::DestinationMissing, Definition, Quantity, TEXT("Destination inventory missing."));
	}
	if (!Destination->HasMutationAuthority())
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::Unauthorized, Definition, Quantity, TEXT("Inventory transfer requires destination authority."));
	}
	if (!IsValid(Definition))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidDefinition, Definition, Quantity, TEXT("Invalid item definition."));
	}
	if (Quantity <= 0)
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidQuantity, Definition, Quantity, TEXT("Invalid item quantity."));
	}

	PruneInvalidStacks();
	if (!HasItemQuantity(Definition, Quantity))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InsufficientQuantity, Definition, Quantity, TEXT("Insufficient source item quantity."));
	}

	if (Destination == this)
	{
		return FPGXInventoryResult::Success(Definition, Quantity, 0, TEXT("Self-transfer completed as no-op."));
	}

	EPGXInventoryResultCode FailureCode = EPGXInventoryResultCode::InternalError;
	FString FailureMessage;
	if (!Destination->CanAcceptQuantity(Definition, Quantity, FailureCode, FailureMessage))
	{
		return FPGXInventoryResult::Failure(FailureCode, Definition, Quantity, FailureMessage);
	}

	TArray<FStackUndoEntry> UndoEntries;
	const FPGXInventoryResult RemoveResult = RemoveInternalWithUndo(Definition, Quantity, UndoEntries);
	if (!RemoveResult.bSuccess)
	{
		return RemoveResult;
	}

	const FPGXInventoryResult AddResult = Destination->AddItem(Definition, Quantity);
	if (!AddResult.bSuccess)
	{
		RestoreFromUndoEntries(UndoEntries);
		PGX_LOG_ERROR(LogPGXInventory, TEXT("PGXInventory: TransferItemTo rolled back after destination AddItem failed: %s"), *AddResult.Message);
		return FPGXInventoryResult::Failure(AddResult.Code, Definition, Quantity, TEXT("Transfer rollback executed after destination add failure."));
	}

	EmitChangeEvent(EPGXInventoryChangeOp::TransferredOut, Definition, -Quantity, Destination);
	return FPGXInventoryResult::Success(Definition, Quantity, Quantity, TEXT("Item quantity transferred."));
}

const UPGXItemDefinition* UPGXInventoryComponent::ResolveDefinitionForBatchEntry(const FPGXInventoryBatchEntry& Entry) const
{
	if (IsValid(Entry.Definition))
	{
		return Entry.Definition.Get();
	}
	if (!Entry.ItemTag.IsValid())
	{
		return nullptr;
	}
	const UWorld* World = GetWorld();
	if (IsValid(World) && World->GetGameInstance())
	{
		if (const UPGXInventorySubsystem* Sub = World->GetGameInstance()->GetSubsystem<UPGXInventorySubsystem>())
		{
			return Sub->FindItemDefinitionByTag(Entry.ItemTag);
		}
	}
	return nullptr;
}

FPGXInventoryResult UPGXInventoryComponent::AddItemByTag(FGameplayTag ItemTag, int32 Quantity)
{
	FPGXInventoryBatchEntry Entry;
	Entry.ItemTag = ItemTag;
	Entry.Quantity = Quantity;
	const UPGXItemDefinition* Def = ResolveDefinitionForBatchEntry(Entry);
	return AddItem(Def, Quantity);
}

FPGXInventoryResult UPGXInventoryComponent::RemoveItemByTag(FGameplayTag ItemTag, int32 Quantity)
{
	FPGXInventoryBatchEntry Entry;
	Entry.ItemTag = ItemTag;
	Entry.Quantity = Quantity;
	const UPGXItemDefinition* Def = ResolveDefinitionForBatchEntry(Entry);
	return RemoveItem(Def, Quantity);
}

FPGXInventoryResult UPGXInventoryComponent::TransferItemToByTag(UPGXInventoryComponent* Destination, FGameplayTag ItemTag, int32 Quantity)
{
	FPGXInventoryBatchEntry Entry;
	Entry.ItemTag = ItemTag;
	Entry.Quantity = Quantity;
	const UPGXItemDefinition* Def = ResolveDefinitionForBatchEntry(Entry);
	return TransferItemTo(Destination, Def, Quantity);
}

FPGXInventoryResult UPGXInventoryComponent::TryExchangeBatch(
	const TArray<FPGXInventoryBatchEntry>& InputsToConsume,
	const TArray<FPGXInventoryBatchEntry>& OutputsToGrant)
{
	if (!HasMutationAuthority())
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::Unauthorized, nullptr, 0, TEXT("Batch exchange requires authority."));
	}

	PruneInvalidStacks();

	// Resolve and validate all definitions & quantities before mutating state.
	TArray<TPair<const UPGXItemDefinition*, int32>> ResolvedInputs;
	TMap<const UPGXItemDefinition*, int64> RequiredByDef;
	for (const FPGXInventoryBatchEntry& Entry : InputsToConsume)
	{
		const UPGXItemDefinition* Def = ResolveDefinitionForBatchEntry(Entry);
		if (!IsValid(Def))
		{
			return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidDefinition, nullptr, Entry.Quantity, TEXT("Batch input item definition is invalid."));
		}
		if (Entry.Quantity <= 0)
		{
			return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidQuantity, Def, Entry.Quantity, TEXT("Batch input quantity must be > 0."));
		}
		int64& Acc = RequiredByDef.FindOrAdd(Def);
		Acc += static_cast<int64>(Entry.Quantity);
		ResolvedInputs.Emplace(Def, Entry.Quantity);
	}

	for (const TPair<const UPGXItemDefinition*, int64>& Pair : RequiredByDef)
	{
		if (GetItemQuantity64(Pair.Key) < Pair.Value)
		{
			return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InsufficientQuantity, Pair.Key, static_cast<int32>(FMath::Min<int64>(Pair.Value, MAX_int32)), TEXT("Insufficient input quantity for batch exchange."));
		}
	}

	TArray<TPair<const UPGXItemDefinition*, int32>> ResolvedOutputs;
	for (const FPGXInventoryBatchEntry& Entry : OutputsToGrant)
	{
		const UPGXItemDefinition* Def = ResolveDefinitionForBatchEntry(Entry);
		if (!IsValid(Def))
		{
			return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidDefinition, nullptr, Entry.Quantity, TEXT("Batch output item definition is invalid."));
		}
		if (Entry.Quantity <= 0)
		{
			return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidQuantity, Def, Entry.Quantity, TEXT("Batch output quantity must be > 0."));
		}
		ResolvedOutputs.Emplace(Def, Entry.Quantity);
	}

	// Execute removals with full undo log.
	TArray<TArray<FStackUndoEntry>> InputUndoBatches;
	InputUndoBatches.Reserve(ResolvedInputs.Num());
	for (const TPair<const UPGXItemDefinition*, int32>& Pair : ResolvedInputs)
	{
		TArray<FStackUndoEntry> UndoEntries;
		const FPGXInventoryResult RemoveRes = RemoveInternalWithUndo(Pair.Key, Pair.Value, UndoEntries);
		if (!RemoveRes.bSuccess)
		{
			for (int32 UndoIdx = InputUndoBatches.Num() - 1; UndoIdx >= 0; --UndoIdx)
			{
				RestoreFromUndoEntries(InputUndoBatches[UndoIdx]);
			}
			return RemoveRes;
		}
		InputUndoBatches.Add(MoveTemp(UndoEntries));
	}

	// Snapshot stack state for granted outputs in case a later output exceeds slots/weight.
	TArray<FStackUndoEntry> OutputUndoEntries;
	struct FAddedStackTrack
	{
		TObjectPtr<UPGXItemInstance> Instance = nullptr;
		int32 PreviousCount = 0;
		bool bNewlyCreated = false;
	};
	TArray<FAddedStackTrack> OutputTracks;

	for (const TPair<const UPGXItemDefinition*, int32>& Pair : ResolvedOutputs)
	{
		EPGXInventoryResultCode FailCode = EPGXInventoryResultCode::InternalError;
		FString FailMsg;
		if (!CanAcceptQuantity(Pair.Key, Pair.Value, FailCode, FailMsg))
		{
			// Roll back outputs first, then inputs.
			for (int32 TrackIdx = OutputTracks.Num() - 1; TrackIdx >= 0; --TrackIdx)
			{
				const FAddedStackTrack& Track = OutputTracks[TrackIdx];
				if (Track.bNewlyCreated)
				{
					if (IsValid(Track.Instance) && IsReadyForReplication() && IsUsingRegisteredSubObjectList())
					{
						RemoveReplicatedSubObject(Track.Instance);
					}
					Items.Remove(Track.Instance);
				}
				else if (IsValid(Track.Instance))
				{
					Track.Instance->StackCount = Track.PreviousCount;
				}
			}
			for (int32 UndoIdx = InputUndoBatches.Num() - 1; UndoIdx >= 0; --UndoIdx)
			{
				RestoreFromUndoEntries(InputUndoBatches[UndoIdx]);
			}
			return FPGXInventoryResult::Failure(FailCode, Pair.Key, Pair.Value, FailMsg);
		}

		int32 Remaining = Pair.Value;
		for (UPGXItemInstance* Item : Items)
		{
			if (!IsValid(Item) || !Item->CanStackWith(Pair.Key))
			{
				continue;
			}
			const int32 Prev = Item->StackCount;
			const int32 Merge = FMath::Min(Remaining, Item->GetAvailableStackSpace());
			Item->StackCount += Merge;
			Remaining -= Merge;
			OutputTracks.Add({ Item, Prev, false });
			if (Remaining <= 0)
			{
				break;
			}
		}
		const int32 MaxStackSize = GetDefinitionMaxStackSize(Pair.Key);
		while (Remaining > 0)
		{
			const int32 StackQty = FMath::Min(Remaining, MaxStackSize);
			UPGXItemInstance* NewStack = CreateStack(Pair.Key, StackQty);
			Items.Add(NewStack);
			OutputTracks.Add({ NewStack, 0, true });
			Remaining -= StackQty;
		}
	}

	for (const TPair<const UPGXItemDefinition*, int32>& Pair : ResolvedInputs)
	{
		EmitChangeEvent(EPGXInventoryChangeOp::Removed, Pair.Key, -Pair.Value);
	}
	for (const TPair<const UPGXItemDefinition*, int32>& Pair : ResolvedOutputs)
	{
		EmitChangeEvent(EPGXInventoryChangeOp::Added, Pair.Key, Pair.Value);
	}

	return FPGXInventoryResult::Success(nullptr, ResolvedOutputs.Num(), ResolvedOutputs.Num(), TEXT("Batch exchange succeeded."));
}

FPGXInventoryResult UPGXInventoryComponent::TryUseItem(const UPGXItemDefinition* Definition, AActor* Instigator)
{
	if (!HasMutationAuthority())
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::Unauthorized, Definition, 1, TEXT("Using item requires authority."));
	}
	if (!IsValid(Definition))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidDefinition, Definition, 1, TEXT("Invalid item definition."));
	}
	if (!HasItemQuantity(Definition, 1))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InsufficientQuantity, Definition, 1, TEXT("Item not present in inventory."));
	}

	const double Now = GetCurrentTimeSeconds();
	const UPGXConsumableItemDefinition* Consumable = Cast<UPGXConsumableItemDefinition>(Definition);
	if (Consumable && FMath::IsFinite(Consumable->CooldownSeconds) && Consumable->CooldownSeconds > 0.0f)
	{
		if (const double* CooldownEnd = CooldownEndTimes.Find(Definition))
		{
			if (Now < *CooldownEnd)
			{
				return FPGXInventoryResult::Failure(EPGXInventoryResultCode::CooldownActive, Definition, 1, TEXT("Item is currently on cooldown."));
			}
		}
	}

	if (!Definition->OnUse(Instigator))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::UseRejected, Definition, 1, TEXT("Item OnUse rejected usage."));
	}

	bool bConsumed = false;
	if (Consumable)
	{
		if (FMath::IsFinite(Consumable->CooldownSeconds) && Consumable->CooldownSeconds > 0.0f)
		{
			CooldownEndTimes.Add(Definition, Now + static_cast<double>(Consumable->CooldownSeconds));
		}
		if (Consumable->bConsumeOnUse)
		{
			TArray<FStackUndoEntry> UndoEntries;
			const FPGXInventoryResult ConsumeRes = RemoveInternalWithUndo(Definition, 1, UndoEntries);
			if (!ConsumeRes.bSuccess)
			{
				return ConsumeRes;
			}
			bConsumed = true;
		}
	}

	OnItemUsed.Broadcast(Definition, Instigator, bConsumed);
	if (bConsumed)
	{
		EmitChangeEvent(EPGXInventoryChangeOp::Used, Definition, -1);
	}

	if (Consumable && Consumable->UseEffectTag.IsValid())
	{
		const UWorld* World = GetWorld();
		if (IsValid(World) && !World->bIsTearingDown && World->GetGameInstance())
		{
			if (UPGXMessageSubsystem* MsgSub = UPGXMessageSubsystem::Get(this))
			{
				FPGXInventoryChangeEvent UsedEvent;
				UsedEvent.SequenceId = ++ChangeSequenceCounter;
				UsedEvent.InventoryId = InventoryId;
				UsedEvent.Operation = EPGXInventoryChangeOp::Used;
				UsedEvent.Definition = Definition;
				UsedEvent.ItemTag = Consumable->UseEffectTag;
				UsedEvent.DeltaQuantity = bConsumed ? -1 : 0;
				UsedEvent.NewTotalQuantity = GetItemQuantity(Definition);
				UsedEvent.Inventory = this;
				const FGameplayTag UsedChannel = TAG_PGX_Inventory_Event_Used.GetTag();
				if (UsedChannel.IsValid())
				{
					MsgSub->BroadcastMessage(UsedChannel, UsedEvent);
				}
			}
		}
	}

	return FPGXInventoryResult::Success(Definition, 1, bConsumed ? 1 : 0, TEXT("Item used."));
}

int64 UPGXInventoryComponent::GetItemQuantity64(const UPGXItemDefinition* Definition) const
{
	if (!IsValid(Definition))
	{
		return 0;
	}

	int64 Quantity = 0;
	for (const UPGXItemInstance* Item : Items)
	{
		if (IsValid(Item) && Item->Definition == Definition && Item->StackCount > 0)
		{
			Quantity += static_cast<int64>(Item->StackCount);
		}
	}
	return Quantity;
}

int32 UPGXInventoryComponent::GetItemQuantity(const UPGXItemDefinition* Definition) const
{
	const int64 Quantity = GetItemQuantity64(Definition);
	return static_cast<int32>(FMath::Min<int64>(Quantity, static_cast<int64>(MAX_int32)));
}

bool UPGXInventoryComponent::HasItemQuantity(const UPGXItemDefinition* Definition, int32 Quantity) const
{
	return Quantity > 0 && GetItemQuantity64(Definition) >= static_cast<int64>(Quantity);
}

int32 UPGXInventoryComponent::GetUsedSlotCount() const
{
	int32 ValidCount = 0;
	for (const UPGXItemInstance* Item : Items)
	{
		if (IsValid(Item) && IsValid(Item->Definition) && Item->StackCount > 0)
		{
			++ValidCount;
		}
	}
	return ValidCount;
}

double UPGXInventoryComponent::GetCurrentWeightDouble() const
{
	double TotalWeight = 0.0;
	for (const UPGXItemInstance* Item : Items)
	{
		if (IsValid(Item))
		{
			TotalWeight += Item->GetStackWeightDouble();
		}
	}
	return TotalWeight;
}

float UPGXInventoryComponent::GetCurrentWeight() const
{
	return static_cast<float>(GetCurrentWeightDouble());
}

TArray<UPGXItemInstance*> UPGXInventoryComponent::GetItemsSnapshot() const
{
	// EN: Return defensive deep-copied instances so callers cannot mutate live inventory stacks.
	// ES: Retornar copias defensivas para que callers no puedan mutar stacks vivos del inventario.
	TArray<UPGXItemInstance*> Snapshot;
	Snapshot.Reserve(Items.Num());
	for (const UPGXItemInstance* Item : Items)
	{
		if (IsValid(Item) && IsValid(Item->Definition) && Item->StackCount > 0)
		{
			UPGXItemInstance* Copy = NewObject<UPGXItemInstance>(GetTransientPackage(), UPGXItemInstance::StaticClass(), NAME_None, RF_Transient);
			if (Copy)
			{
				Copy->InitializeItem(Item->Definition, Item->StackCount);
				Snapshot.Add(Copy);
			}
		}
	}
	return Snapshot;
}

TArray<FPGXInventoryItemSnapshot> UPGXInventoryComponent::GetItemEntriesSnapshot() const
{
	TArray<FPGXInventoryItemSnapshot> Snapshot;
	Snapshot.Reserve(Items.Num());
	for (const UPGXItemInstance* Item : Items)
	{
		if (IsValid(Item) && IsValid(Item->Definition) && Item->StackCount > 0)
		{
			FPGXInventoryItemSnapshot Entry;
			Entry.Definition = Item->Definition;
			Entry.ItemTag = Item->Definition->ItemTag;
			Entry.StackCount = Item->StackCount;
			Entry.StackWeight = Item->GetStackWeight();
			Snapshot.Add(Entry);
		}
	}
	return Snapshot;
}

FPGXInventorySaveSnapshot UPGXInventoryComponent::CaptureInventorySnapshot() const
{
	FPGXInventorySaveSnapshot Snapshot;
	Snapshot.InventoryId = InventoryId;
	Snapshot.MaxSlots = MaxSlots;
	Snapshot.MaxWeight = MaxWeight;
	Snapshot.Slots.Reserve(Items.Num());
	for (const UPGXItemInstance* Item : Items)
	{
		if (IsValid(Item) && IsValid(Item->Definition) && Item->StackCount > 0)
		{
			FPGXInventorySlotSnapshot Slot;
			Slot.ItemTag = Item->Definition->ItemTag;
			Slot.DefinitionPath = FSoftObjectPath(Item->Definition.Get());
			Slot.StackCount = Item->StackCount;
			Snapshot.Slots.Add(Slot);
		}
	}
	return Snapshot;
}

FPGXInventoryResult UPGXInventoryComponent::RestoreInventorySnapshot(const FPGXInventorySaveSnapshot& Snapshot)
{
	if (!HasMutationAuthority())
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::Unauthorized, nullptr, 0, TEXT("Restoring inventory snapshot requires authority."));
	}
	if (Snapshot.MaxSlots < 0 || !FMath::IsFinite(Snapshot.MaxWeight) || Snapshot.MaxWeight < 0.0f)
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidQuantity, nullptr, 0, TEXT("Snapshot capacity limits are invalid."));
	}

	const UWorld* World = GetWorld();
	const UPGXInventorySubsystem* Sub = (IsValid(World) && World->GetGameInstance())
		? World->GetGameInstance()->GetSubsystem<UPGXInventorySubsystem>()
		: nullptr;

	TArray<TPair<const UPGXItemDefinition*, int32>> ResolvedSlots;
	ResolvedSlots.Reserve(Snapshot.Slots.Num());
	for (const FPGXInventorySlotSnapshot& Slot : Snapshot.Slots)
	{
		if (Slot.StackCount <= 0)
		{
			return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidQuantity, nullptr, Slot.StackCount, TEXT("Snapshot slot has non-positive stack count."));
		}
		const UPGXItemDefinition* Def = Sub ? Sub->FindItemDefinitionByTag(Slot.ItemTag) : nullptr;
		if (!IsValid(Def) && Slot.DefinitionPath.IsValid())
		{
			Def = Cast<UPGXItemDefinition>(Slot.DefinitionPath.TryLoad());
		}
		if (!IsValid(Def))
		{
			return FPGXInventoryResult::Failure(EPGXInventoryResultCode::InvalidDefinition, nullptr, Slot.StackCount, TEXT("Snapshot slot references an unresolvable item definition."));
		}
		ResolvedSlots.Emplace(Def, Slot.StackCount);
	}

	if (ResolvedSlots.Num() > Snapshot.MaxSlots)
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::SlotCapacityExceeded, nullptr, ResolvedSlots.Num(), TEXT("Snapshot slot count exceeds snapshot MaxSlots."));
	}

	ClearInventory();
	if (Snapshot.InventoryId.IsValid())
	{
		InventoryId = Snapshot.InventoryId;
	}
	MaxSlots = Snapshot.MaxSlots;
	MaxWeight = Snapshot.MaxWeight;

	for (const TPair<const UPGXItemDefinition*, int32>& Pair : ResolvedSlots)
	{
		const int32 ClampedCount = FMath::Min(Pair.Value, GetDefinitionMaxStackSize(Pair.Key));
		Items.Add(CreateStack(Pair.Key, ClampedCount));
	}

	EmitChangeEvent(EPGXInventoryChangeOp::Restored, nullptr, Items.Num());
	return FPGXInventoryResult::Success(nullptr, Items.Num(), Items.Num(), TEXT("Inventory snapshot restored."));
}

void UPGXInventoryComponent::ClearInventory()
{
	if (!HasMutationAuthority())
	{
		return;
	}

	const int32 PreviousCount = Items.Num();
	if (IsReadyForReplication() && IsUsingRegisteredSubObjectList())
	{
		for (UPGXItemInstance* Item : Items)
		{
			if (IsValid(Item))
			{
				RemoveReplicatedSubObject(Item);
			}
		}
	}
	Items.Reset();
	if (PreviousCount > 0)
	{
		EmitChangeEvent(EPGXInventoryChangeOp::Cleared, nullptr, 0);
	}
}

bool UPGXInventoryComponent::CanAcceptQuantity(const UPGXItemDefinition* Definition, int32 Quantity, EPGXInventoryResultCode& OutFailureCode, FString& OutFailureMessage) const
{
	if (!IsValid(Definition))
	{
		OutFailureCode = EPGXInventoryResultCode::InvalidDefinition;
		OutFailureMessage = TEXT("Invalid item definition.");
		return false;
	}
	if (!FMath::IsFinite(Definition->Weight) || Definition->Weight < 0.0f)
	{
		OutFailureCode = EPGXInventoryResultCode::InvalidDefinition;
		OutFailureMessage = TEXT("Item definition has invalid non-finite or negative weight.");
		return false;
	}
	if (!AllowedCategoryTags.IsEmpty() && !Definition->CategoryTags.HasAny(AllowedCategoryTags))
	{
		OutFailureCode = EPGXInventoryResultCode::InvalidDefinition;
		OutFailureMessage = TEXT("Item category does not match AllowedCategoryTags.");
		return false;
	}
	if (Quantity <= 0)
	{
		OutFailureCode = EPGXInventoryResultCode::InvalidQuantity;
		OutFailureMessage = TEXT("Invalid item quantity.");
		return false;
	}
	if (!FMath::IsFinite(MaxWeight) || MaxWeight < 0.0f)
	{
		OutFailureCode = EPGXInventoryResultCode::WeightCapacityExceeded;
		OutFailureMessage = TEXT("Inventory MaxWeight is invalid.");
		return false;
	}

	const double UnitWeight = GetDefinitionUnitWeightDouble(Definition);
	const double IncomingWeight = UnitWeight * static_cast<double>(Quantity);
	const double ProjectedWeight = GetCurrentWeightDouble() + IncomingWeight;
	if (!FMath::IsFinite(IncomingWeight) || !FMath::IsFinite(ProjectedWeight) || ProjectedWeight > static_cast<double>(MaxWeight) + PGXInventoryComponentPrivate::WeightTolerance)
	{
		OutFailureCode = EPGXInventoryResultCode::WeightCapacityExceeded;
		OutFailureMessage = TEXT("Inventory weight capacity exceeded.");
		return false;
	}

	const int64 ExistingStackSpace = GetAvailableStackSpace64(Definition);
	const int64 RemainingAfterStackMerge = FMath::Max<int64>(0, static_cast<int64>(Quantity) - ExistingStackSpace);
	const int64 MaxStackSize = static_cast<int64>(GetDefinitionMaxStackSize(Definition));
	const int64 RequiredNewSlots = (RemainingAfterStackMerge + MaxStackSize - 1) / MaxStackSize;
	if (RequiredNewSlots > static_cast<int64>(GetFreeSlotCount()))
	{
		OutFailureCode = EPGXInventoryResultCode::SlotCapacityExceeded;
		OutFailureMessage = TEXT("Inventory slot capacity exceeded.");
		return false;
	}

	OutFailureCode = EPGXInventoryResultCode::Success;
	OutFailureMessage.Reset();
	return true;
}

UPGXItemInstance* UPGXInventoryComponent::CreateStack(const UPGXItemDefinition* Definition, int32 Quantity)
{
	UPGXItemInstance* Item = NewObject<UPGXItemInstance>(this, UPGXItemInstance::StaticClass(), NAME_None, RF_Transient);
	if (Item)
	{
		Item->InitializeItem(Definition, Quantity);
		if (IsReadyForReplication() && IsUsingRegisteredSubObjectList())
		{
			AddReplicatedSubObject(Item);
		}
	}
	return Item;
}

int64 UPGXInventoryComponent::GetAvailableStackSpace64(const UPGXItemDefinition* Definition) const
{
	int64 AvailableStackSpace = 0;
	for (const UPGXItemInstance* Item : Items)
	{
		if (IsValid(Item) && Item->CanStackWith(Definition))
		{
			AvailableStackSpace += static_cast<int64>(Item->GetAvailableStackSpace());
		}
	}
	return AvailableStackSpace;
}

int32 UPGXInventoryComponent::GetAvailableStackSpace(const UPGXItemDefinition* Definition) const
{
	const int64 Space = GetAvailableStackSpace64(Definition);
	return static_cast<int32>(FMath::Min<int64>(Space, static_cast<int64>(MAX_int32)));
}

int32 UPGXInventoryComponent::GetFreeSlotCount() const
{
	const int32 EffectiveMaxSlots = FMath::Max(0, MaxSlots);
	return FMath::Max(0, EffectiveMaxSlots - GetUsedSlotCount());
}

int32 UPGXInventoryComponent::GetDefinitionMaxStackSize(const UPGXItemDefinition* Definition)
{
	return IsValid(Definition) ? FMath::Max(1, Definition->MaxStackSize) : 1;
}

double UPGXInventoryComponent::GetDefinitionUnitWeightDouble(const UPGXItemDefinition* Definition)
{
	if (!IsValid(Definition) || !FMath::IsFinite(Definition->Weight))
	{
		return 0.0;
	}
	return static_cast<double>(FMath::Max(0.0f, Definition->Weight));
}

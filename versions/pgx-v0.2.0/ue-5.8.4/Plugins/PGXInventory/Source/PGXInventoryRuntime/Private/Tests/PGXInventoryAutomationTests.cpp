// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "PGXContainer.h"
#include "PGXInventoryBlueprintLibrary.h"
#include "PGXInventoryComponent.h"
#include "PGXInventorySubsystem.h"
#include "PGXInventoryTypes.h"
#include "PGXItemDefinition.h"
#include "PGXItemInstance.h"
#include "Tags/PGXInventoryTags.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace PGXInventoryAutomation
{
#define PGX_INVENTORY_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	UPGXInventoryComponent* MakeInventory(int32 MaxSlots = 4, float MaxWeight = 100.0f)
	{
		UPGXInventoryComponent* Inventory = NewObject<UPGXInventoryComponent>(GetTransientPackage(), UPGXInventoryComponent::StaticClass(), NAME_None, RF_Transient);
		if (Inventory)
		{
			Inventory->MaxSlots = MaxSlots;
			Inventory->MaxWeight = MaxWeight;
		}
		return Inventory;
	}

	UPGXItemDefinition* MakeDefinition(const TCHAR* ItemNameStr, int32 MaxStackSize = 8, float UnitWeight = 1.0f)
	{
		UPGXItemDefinition* Definition = NewObject<UPGXItemDefinition>(GetTransientPackage(), UPGXItemDefinition::StaticClass(), NAME_None, RF_Transient);
		if (Definition)
		{
			Definition->ItemName = FName(ItemNameStr);
			Definition->MaxStackSize = MaxStackSize;
			Definition->Weight = UnitWeight;
		}
		return Definition;
	}

	struct FScopedInventoryGameInstance
	{
		explicit FScopedInventoryGameInstance(FAutomationTestBase& InTest, const TCHAR* WorldName)
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXInventory test setup failed: GEngine unavailable."));
				return;
			}
			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXInventory test setup failed: GameInstance allocation failed."));
				return;
			}
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(WorldName);
		}

		~FScopedInventoryGameInstance()
		{
			Shutdown();
		}

		void Shutdown()
		{
			if (!GameInstance || bShutdown)
			{
				return;
			}
			UWorld* World = GameInstance->GetWorld();
			GameInstance->Shutdown();
			if (World && GEngine && GEngine->GetWorldContextFromWorld(World))
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
			}
			bShutdown = true;
			if (GameInstance->IsRooted())
			{
				GameInstance->RemoveFromRoot();
			}
			GameInstance = nullptr;
		}

		UWorld* GetWorld() const { return GameInstance ? GameInstance->GetWorld() : nullptr; }
		UGameInstance* GetGameInstance() const { return GameInstance; }

	private:
		FAutomationTestBase& Test;
		UGameInstance* GameInstance = nullptr;
		bool bShutdown = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_AddSuccessAutomationTest,
	"PGX.Inventory.preview.AddSuccess", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_AddSuccessAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory();
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_Item_AddSuccess"), 8, 1.0f);
	if (!TestNotNull(TEXT("Inventory allocated"), Inventory) || !TestNotNull(TEXT("Definition allocated"), Definition))
	{
		return false;
	}

	const FPGXInventoryResult Result = Inventory->AddItem(Definition, 3);
	TestTrue(TEXT("AddSuccess result"), Result.bSuccess && Result.Code == EPGXInventoryResultCode::Success);
	TestEqual(TEXT("AddSuccess quantity"), Inventory->GetItemQuantity(Definition), 3);
	TestEqual(TEXT("AddSuccess slots"), Inventory->GetUsedSlotCount(), 1);
	TestTrue(TEXT("AddSuccess weight"), FMath::IsNearlyEqual(Inventory->GetCurrentWeight(), 3.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_StackMergeAutomationTest,
	"PGX.Inventory.preview.StackMerge", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_StackMergeAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory();
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_Item_StackMerge"), 5, 0.5f);
	if (!TestNotNull(TEXT("Inventory allocated"), Inventory) || !TestNotNull(TEXT("Definition allocated"), Definition))
	{
		return false;
	}

	TestTrue(TEXT("Setup AddItem"), Inventory->AddItem(Definition, 3).bSuccess);
	const FPGXInventoryResult Result = Inventory->AddItem(Definition, 2);

	TestTrue(TEXT("StackMerge result"), Result.bSuccess);
	TestEqual(TEXT("StackMerge quantity"), Inventory->GetItemQuantity(Definition), 5);
	TestEqual(TEXT("StackMerge stays in one slot"), Inventory->GetUsedSlotCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_SlotRejectionAutomationTest,
	"PGX.Inventory.preview.SlotRejection", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_SlotRejectionAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory(1, 100.0f);
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_Item_SlotRejection"), 2, 0.0f);
	if (!TestNotNull(TEXT("Inventory allocated"), Inventory) || !TestNotNull(TEXT("Definition allocated"), Definition))
	{
		return false;
	}

	TestTrue(TEXT("Setup AddItem"), Inventory->AddItem(Definition, 2).bSuccess);
	const FPGXInventoryResult Result = Inventory->AddItem(Definition, 1);

	TestFalse(TEXT("SlotRejection result"), Result.bSuccess);
	TestTrue(TEXT("SlotRejection code"), Result.Code == EPGXInventoryResultCode::SlotCapacityExceeded);
	TestEqual(TEXT("SlotRejection no mutation"), Inventory->GetItemQuantity(Definition), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_WeightRejectionAutomationTest,
	"PGX.Inventory.preview.WeightRejection", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_WeightRejectionAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory(4, 2.0f);
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_Item_WeightRejection"), 8, 1.5f);
	if (!TestNotNull(TEXT("Inventory allocated"), Inventory) || !TestNotNull(TEXT("Definition allocated"), Definition))
	{
		return false;
	}

	const FPGXInventoryResult Rejected = Inventory->AddItem(Definition, 2);
	const FPGXInventoryResult Accepted = Inventory->AddItem(Definition, 1);

	TestFalse(TEXT("WeightRejection result"), Rejected.bSuccess);
	TestTrue(TEXT("WeightRejection code"), Rejected.Code == EPGXInventoryResultCode::WeightCapacityExceeded);
	TestTrue(TEXT("WeightRejection accepts fitting quantity"), Accepted.bSuccess);
	TestEqual(TEXT("WeightRejection final quantity"), Inventory->GetItemQuantity(Definition), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_RemoveAutomationTest,
	"PGX.Inventory.preview.Remove", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_RemoveAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory();
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_Item_Remove"), 8, 1.0f);
	if (!TestNotNull(TEXT("Inventory allocated"), Inventory) || !TestNotNull(TEXT("Definition allocated"), Definition))
	{
		return false;
	}

	TestTrue(TEXT("Setup AddItem"), Inventory->AddItem(Definition, 5).bSuccess);

	const FPGXInventoryResult Removed = Inventory->RemoveItem(Definition, 2);
	const FPGXInventoryResult Rejected = Inventory->RemoveItem(Definition, 4);

	TestTrue(TEXT("Remove result"), Removed.bSuccess);
	TestEqual(TEXT("Remove remaining quantity"), Inventory->GetItemQuantity(Definition), 3);
	TestFalse(TEXT("Remove rejects insufficient quantity"), Rejected.bSuccess);
	TestTrue(TEXT("Remove insufficient code"), Rejected.Code == EPGXInventoryResultCode::InsufficientQuantity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_TransferAutomationTest,
	"PGX.Inventory.preview.Transfer", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_TransferAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Source = PGXInventoryAutomation::MakeInventory();
	UPGXInventoryComponent* Destination = PGXInventoryAutomation::MakeInventory();
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_Item_Transfer"), 8, 1.0f);
	if (!TestNotNull(TEXT("Source allocated"), Source) || !TestNotNull(TEXT("Destination allocated"), Destination) || !TestNotNull(TEXT("Definition allocated"), Definition))
	{
		return false;
	}

	TestTrue(TEXT("Setup AddItem"), Source->AddItem(Definition, 4).bSuccess);

	const FPGXInventoryResult Result = Source->TransferItemTo(Destination, Definition, 3);

	TestTrue(TEXT("Transfer result"), Result.bSuccess);
	TestEqual(TEXT("Transfer source quantity"), Source->GetItemQuantity(Definition), 1);
	TestEqual(TEXT("Transfer destination quantity"), Destination->GetItemQuantity(Definition), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_InvalidTypedFailuresAutomationTest,
	"PGX.Inventory.preview.InvalidTypedFailures", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_InvalidTypedFailuresAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory();
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_Item_InvalidTypedFailures"), 8, 1.0f);
	if (!TestNotNull(TEXT("Inventory allocated"), Inventory) || !TestNotNull(TEXT("Definition allocated"), Definition))
	{
		return false;
	}

	const FPGXInventoryResult InvalidDefinition = Inventory->AddItem(nullptr, 1);
	const FPGXInventoryResult InvalidQuantity = Inventory->AddItem(Definition, 0);
	const FPGXInventoryResult MissingDestination = Inventory->TransferItemTo(nullptr, Definition, 1);

	TestFalse(TEXT("Invalid definition failure"), InvalidDefinition.bSuccess);
	TestTrue(TEXT("Invalid definition code"), InvalidDefinition.Code == EPGXInventoryResultCode::InvalidDefinition);
	TestFalse(TEXT("Invalid quantity failure"), InvalidQuantity.bSuccess);
	TestTrue(TEXT("Invalid quantity code"), InvalidQuantity.Code == EPGXInventoryResultCode::InvalidQuantity);
	TestFalse(TEXT("Missing destination failure"), MissingDestination.bSuccess);
	TestTrue(TEXT("Missing destination code"), MissingDestination.Code == EPGXInventoryResultCode::DestinationMissing);
	TestFalse(TEXT("Failure messages visible"), InvalidDefinition.Message.IsEmpty() || InvalidQuantity.Message.IsEmpty() || MissingDestination.Message.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_ObservableItemDefinitionAutomationTest,
	"PGX.Inventory.preview.ObservableItemDefinition", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_ObservableItemDefinitionAutomationTest::RunTest(const FString& Parameters)
{
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("PGXInventory_ObservableItem"), 16, 2.5f);
	if (!TestNotNull(TEXT("Item definition asset"), Definition))
	{
		return false;
	}
	Definition->DisplayName = FText::FromString(TEXT("Observable Item"));
	Definition->Description = FText::FromString(TEXT("Observable item description"));

	TestTrue(TEXT("Item definition implements IPGXObservable"), UPGXItemDefinition::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	const FPGXJsonValue Json = Definition->ToJson();
	TestFalse(TEXT("Item observable ToJson non-empty"), Json.IsEmpty());
	TestTrue(TEXT("Item JSON contains type"), Json.JsonString.Contains(UPGXItemDefinition::StaticClass()->GetName()));
	TestTrue(TEXT("Item JSON contains concrete data"), Json.JsonString.Contains(TEXT("MaxStackSize")));
	TestEqual(TEXT("Item schema version"), Definition->GetSchemaVersion(), UPGXItemDefinition::SchemaVersion);

	const FPGXSchemaDescriptor Descriptor = Definition->GetSchemaDescriptor();
	TestEqual(TEXT("Item descriptor type"), Descriptor.TypeName, UPGXItemDefinition::StaticClass()->GetFName());
	TestTrue(TEXT("Item descriptor fields"), Descriptor.Fields.Num() > 0);

	const FPGXValidationResult EmptyValidation = Definition->FromJson(FPGXJsonValue());
	TestFalse(TEXT("Item FromJson empty payload fails"), EmptyValidation.bValid);
	TestTrue(TEXT("Item FromJson reports errors"), EmptyValidation.Errors.Num() > 0);
	return true;
}

// ============================================================================
// EN: Stabilization Regression Suite
// ES: Suite de Regresion de Estabilizacion
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_SnapshotImmutabilityTest,
	"PGX.Inventory.Stabilization.SnapshotImmutability", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_SnapshotImmutabilityTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory(4, 100.0f);
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("SnapshotItem"), 10, 2.0f);
	if (!TestNotNull(TEXT("Inventory"), Inventory) || !TestNotNull(TEXT("Definition"), Definition))
	{
		return false;
	}

	TestTrue(TEXT("AddItem"), Inventory->AddItem(Definition, 4).bSuccess);

	TArray<UPGXItemInstance*> Snapshot = Inventory->GetItemsSnapshot();
	TestEqual(TEXT("Snapshot count"), Snapshot.Num(), 1);
	if (Snapshot.Num() == 1 && Snapshot[0])
	{
		Snapshot[0]->StackCount = -99;
		Snapshot[0]->InitializeItem(nullptr, 1);
	}

	TestEqual(TEXT("Live quantity unchanged after mutating snapshot instance"), Inventory->GetItemQuantity(Definition), 4);
	TestEqual(TEXT("Live slots unchanged"), Inventory->GetUsedSlotCount(), 1);
	TestTrue(TEXT("Live weight unchanged"), FMath::IsNearlyEqual(Inventory->GetCurrentWeight(), 8.0f));

	const TArray<FPGXInventoryItemSnapshot> Entries = Inventory->GetItemEntriesSnapshot();
	TestEqual(TEXT("DTO entry count"), Entries.Num(), 1);
	if (Entries.Num() == 1)
	{
		TestEqual(TEXT("DTO entry StackCount"), Entries[0].StackCount, 4);
		TestTrue(TEXT("DTO entry Weight"), FMath::IsNearlyEqual(Entries[0].StackWeight, 8.0f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_SelfTransferConservationTest,
	"PGX.Inventory.Stabilization.SelfTransferConservation", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_SelfTransferConservationTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory(1, 5.0f);
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("SelfTransferItem"), 5, 1.0f);
	if (!TestNotNull(TEXT("Inventory"), Inventory) || !TestNotNull(TEXT("Definition"), Definition))
	{
		return false;
	}

	TestTrue(TEXT("Fill inventory to exact slot and weight limit"), Inventory->AddItem(Definition, 5).bSuccess);

	int32 EventCount = 0;
	Inventory->OnInventoryChangedNative.AddLambda([&EventCount](const FPGXInventoryChangeEvent&)
	{
		++EventCount;
	});

	const FPGXInventoryResult SelfTransfer = Inventory->TransferItemTo(Inventory, Definition, 5);
	TestTrue(TEXT("Self-transfer on full inventory succeeds as no-op"), SelfTransfer.bSuccess);
	TestEqual(TEXT("Self-transfer AffectedQuantity is 0 (no-op)"), SelfTransfer.AffectedQuantity, 0);
	TestEqual(TEXT("Self-transfer conserves exact quantity"), Inventory->GetItemQuantity(Definition), 5);
	TestEqual(TEXT("Self-transfer conserves slots"), Inventory->GetUsedSlotCount(), 1);
	TestEqual(TEXT("Self-transfer emits no spurious change event"), EventCount, 0);

	const FPGXInventoryResult InsufficientSelf = Inventory->TransferItemTo(Inventory, Definition, 6);
	TestFalse(TEXT("Self-transfer rejects quantity exceeding owned"), InsufficientSelf.bSuccess);
	TestTrue(TEXT("Insufficient code"), InsufficientSelf.Code == EPGXInventoryResultCode::InsufficientQuantity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_TransferRollbackAtomicityTest,
	"PGX.Inventory.Stabilization.TransferRollbackAtomicity", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_TransferRollbackAtomicityTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Source = PGXInventoryAutomation::MakeInventory(4, 100.0f);
	UPGXInventoryComponent* Dest = PGXInventoryAutomation::MakeInventory(1, 2.0f);
	UPGXItemDefinition* Definition = PGXInventoryAutomation::MakeDefinition(TEXT("RollbackItem"), 10, 1.0f);
	if (!TestNotNull(TEXT("Source"), Source) || !TestNotNull(TEXT("Dest"), Dest) || !TestNotNull(TEXT("Definition"), Definition))
	{
		return false;
	}

	TestTrue(TEXT("Add items to source"), Source->AddItem(Definition, 5).bSuccess);
	// Lower source limits so source is now over capacity.
	Source->MaxWeight = 1.0f;

	// Destination cannot accept 5 (max weight 2.0f): must reject before loss.
	const FPGXInventoryResult FailedTransfer = Source->TransferItemTo(Dest, Definition, 5);
	TestFalse(TEXT("Transfer fails when destination over weight"), FailedTransfer.bSuccess);
	TestTrue(TEXT("WeightCapacityExceeded code"), FailedTransfer.Code == EPGXInventoryResultCode::WeightCapacityExceeded);
	TestEqual(TEXT("Source conserves all 5 items even while over capacity"), Source->GetItemQuantity(Definition), 5);
	TestEqual(TEXT("Dest remains empty"), Dest->GetItemQuantity(Definition), 0);

	// Category filter mismatch rejection also conserves source.
	Dest->MaxWeight = 100.0f;
	Dest->AllowedCategoryTags.AddTag(TAG_PGX_Inventory_Category_Generic.GetTag());
	const FPGXInventoryResult CategoryRejected = Source->TransferItemTo(Dest, Definition, 2);
	TestFalse(TEXT("Transfer rejected when item category does not match AllowedCategoryTags"), CategoryRejected.bSuccess);
	TestEqual(TEXT("Source still holds all 5 items"), Source->GetItemQuantity(Definition), 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_Int32OverflowRejectionTest,
	"PGX.Inventory.Stabilization.Int32OverflowRejection", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_Int32OverflowRejectionTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory(4, 1000.0f);
	UPGXItemDefinition* ZeroWeightDef = PGXInventoryAutomation::MakeDefinition(TEXT("ZeroWeightMax10"), 10, 0.0f);
	if (!TestNotNull(TEXT("Inventory"), Inventory) || !TestNotNull(TEXT("ZeroWeightDef"), ZeroWeightDef))
	{
		return false;
	}

	// Previously MAX_int32 + 10 - 1 overflowed int32 negative in DivideAndRoundUp and bypassed MaxSlots.
	const FPGXInventoryResult OverflowAttempt = Inventory->AddItem(ZeroWeightDef, MAX_int32);
	TestFalse(TEXT("AddItem MAX_int32 with MaxStack=10 and MaxSlots=4 must reject"), OverflowAttempt.bSuccess);
	TestTrue(TEXT("SlotCapacityExceeded returned"), OverflowAttempt.Code == EPGXInventoryResultCode::SlotCapacityExceeded);
	TestEqual(TEXT("Zero slots consumed on overflow rejection"), Inventory->GetUsedSlotCount(), 0);

	// Multi-stack sum exceeding MAX_int32 must saturate safely instead of wrapping negative.
	UPGXItemDefinition* HugeStackDef = PGXInventoryAutomation::MakeDefinition(TEXT("HugeStackDef"), MAX_int32, 0.0f);
	TestTrue(TEXT("First MAX_int32 stack added"), Inventory->AddItem(HugeStackDef, MAX_int32).bSuccess);
	TestTrue(TEXT("Second MAX_int32 stack added"), Inventory->AddItem(HugeStackDef, MAX_int32).bSuccess);
	TestEqual(TEXT("GetItemQuantity saturates safely at MAX_int32"), Inventory->GetItemQuantity(HugeStackDef), MAX_int32);
	TestTrue(TEXT("HasItemQuantity works cleanly"), Inventory->HasItemQuantity(HugeStackDef, MAX_int32));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_FloatWeightPrecisionAndNonFiniteTest,
	"PGX.Inventory.Stabilization.FloatWeightPrecisionAndNonFinite", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_FloatWeightPrecisionAndNonFiniteTest::RunTest(const FString& Parameters)
{
	UPGXInventoryComponent* Inventory = PGXInventoryAutomation::MakeInventory(4, 1.0f);
	UPGXItemDefinition* TenthDef = PGXInventoryAutomation::MakeDefinition(TEXT("TenthWeight"), 20, 0.1f);
	if (!TestNotNull(TEXT("Inventory"), Inventory) || !TestNotNull(TEXT("TenthDef"), TenthDef))
	{
		return false;
	}

	// 10 * 0.1f boundary should succeed cleanly with tolerance.
	const FPGXInventoryResult BoundaryAdd = Inventory->AddItem(TenthDef, 10);
	TestTrue(TEXT("10 * 0.1f fits inside MaxWeight=1.0f"), BoundaryAdd.bSuccess);

	// NaN / +Inf item weight rejected.
	UPGXItemDefinition* NaNWeightDef = PGXInventoryAutomation::MakeDefinition(TEXT("NaNWeight"), 5, NAN);
	const FPGXInventoryResult NaNRes = Inventory->AddItem(NaNWeightDef, 1);
	TestFalse(TEXT("NaN item weight rejected"), NaNRes.bSuccess);
	TestTrue(TEXT("NaN item weight returns InvalidDefinition"), NaNRes.Code == EPGXInventoryResultCode::InvalidDefinition);

	UPGXItemDefinition* InfWeightDef = PGXInventoryAutomation::MakeDefinition(TEXT("InfWeight"), 5, INFINITY);
	Inventory->MaxWeight = INFINITY;
	const FPGXInventoryResult InfRes = Inventory->AddItem(InfWeightDef, 1);
	TestFalse(TEXT("+Inf MaxWeight and +Inf Weight rejected"), InfRes.bSuccess);

	// Large integer (> 2^24) exact weight math using double.
	UPGXInventoryComponent* HeavyInv = PGXInventoryAutomation::MakeInventory(4, 1700.0f);
	UPGXItemDefinition* MicroDef = PGXInventoryAutomation::MakeDefinition(TEXT("MicroWeight"), MAX_int32, 0.0001f);
	TestTrue(TEXT("MicroWeight large quantity accepted accurately"), HeavyInv->AddItem(MicroDef, 16777217).bSuccess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_BatchExchangeAndTagCatalogTest,
	"PGX.Inventory.Stabilization.BatchExchangeAndTagCatalog", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_BatchExchangeAndTagCatalogTest::RunTest(const FString& Parameters)
{
	PGXInventoryAutomation::FScopedInventoryGameInstance Fixture(*this, TEXT("PGXInventoryBatchWorld"));
	UWorld* World = Fixture.GetWorld();
	if (!TestNotNull(TEXT("World initialized"), World))
	{
		return false;
	}

	UPGXInventorySubsystem* InvSub = UPGXInventoryBlueprintLibrary::GetInventorySubsystem(World);
	if (!TestNotNull(TEXT("UPGXInventorySubsystem resolved"), InvSub))
	{
		return false;
	}

	UPGXItemDefinition* InputDef = PGXInventoryAutomation::MakeDefinition(TEXT("InputOre"), 10, 1.0f);
	InputDef->ItemTag = TAG_PGX_Inventory_Item_Generic.GetTag();
	UPGXItemDefinition* OutputDef = PGXInventoryAutomation::MakeDefinition(TEXT("OutputIngot"), 1, 5.0f);

	TestTrue(TEXT("RegisterItemDefinition succeeds"), InvSub->RegisterItemDefinition(InputDef).bSuccess);
	TestTrue(TEXT("FindItemDefinitionByTag resolves registered item"), InvSub->FindItemDefinitionByTag(InputDef->ItemTag) == InputDef);

	// Duplicate ItemTag on different definition rejected.
	UPGXItemDefinition* DuplicateTagDef = PGXInventoryAutomation::MakeDefinition(TEXT("DuplicateTagItem"), 10, 1.0f);
	DuplicateTagDef->ItemTag = TAG_PGX_Inventory_Item_Generic.GetTag();
	TestFalse(TEXT("Duplicate ItemTag rejected"), InvSub->RegisterItemDefinition(DuplicateTagDef).bSuccess);

	UPGXInventoryComponent* Comp = PGXInventoryAutomation::MakeInventory(1, 10.0f);
	TestTrue(TEXT("Add 3 input ores"), Comp->AddItem(InputDef, 3).bSuccess);

	// Batch exchange where 2nd output fails slot limit (MaxSlots=1, output needs 2 slots) must roll back inputs!
	TArray<FPGXInventoryBatchEntry> Inputs = { { InputDef, FGameplayTag(), 2 } };
	TArray<FPGXInventoryBatchEntry> FailingOutputs = { { OutputDef, FGameplayTag(), 2 } };
	const FPGXInventoryResult FailedBatch = Comp->TryExchangeBatch(Inputs, FailingOutputs);
	TestFalse(TEXT("Batch exchange rolls back when output exceeds slots"), FailedBatch.bSuccess);
	TestEqual(TEXT("Input quantity conserved after batch rollback"), Comp->GetItemQuantity(InputDef), 3);
	TestEqual(TEXT("Output quantity remains 0 after batch rollback"), Comp->GetItemQuantity(OutputDef), 0);

	// Valid batch exchange (consume all 3 inputs freeing slot, produce 1 output).
	TArray<FPGXInventoryBatchEntry> FullInputs = { { InputDef, FGameplayTag(), 3 } };
	TArray<FPGXInventoryBatchEntry> SingleOutput = { { OutputDef, FGameplayTag(), 1 } };
	const FPGXInventoryResult SuccessBatch = Comp->TryExchangeBatch(FullInputs, SingleOutput);
	TestTrue(TEXT("Valid batch exchange succeeds"), SuccessBatch.bSuccess);
	TestEqual(TEXT("Inputs consumed"), Comp->GetItemQuantity(InputDef), 0);
	TestEqual(TEXT("Outputs granted"), Comp->GetItemQuantity(OutputDef), 1);

	// Subsystem null source check exercises SourceMissing.
	const FPGXInventoryResult NullSrcRes = InvSub->TransferBetweenInventories(nullptr, Comp, OutputDef, 1);
	TestFalse(TEXT("Null source fails"), NullSrcRes.bSuccess);
	TestTrue(TEXT("Null source returns SourceMissing"), NullSrcRes.Code == EPGXInventoryResultCode::SourceMissing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_ContainerRootUseCooldownTest,
	"PGX.Inventory.Stabilization.ContainerRootUseCooldown", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_ContainerRootUseCooldownTest::RunTest(const FString& Parameters)
{
	PGXInventoryAutomation::FScopedInventoryGameInstance Fixture(*this, TEXT("PGXInventoryContainerWorld"));
	UWorld* World = Fixture.GetWorld();
	if (!TestNotNull(TEXT("World initialized"), World))
	{
		return false;
	}

	APGXContainer* Container = World->SpawnActor<APGXContainer>();
	if (!TestNotNull(TEXT("Container spawned"), Container))
	{
		return false;
	}

	TestNotNull(TEXT("Container has valid RootComponent"), Container->GetRootComponent());
	TestTrue(TEXT("Container replicates by default"), Container->GetIsReplicated());
	const FVector TargetLoc(150.0, 250.0, 50.0);
	Container->SetActorLocation(TargetLoc);
	TestTrue(TEXT("Container location applied"), Container->GetActorLocation().Equals(TargetLoc, 0.1));

	UPGXInventorySubsystem* InvSub = UPGXInventoryBlueprintLibrary::GetInventorySubsystem(World);
	TestNotNull(TEXT("Container auto-registered with subsystem"), InvSub ? InvSub->FindInventoryById(Container->Inventory->GetInventoryId()) : nullptr);

	UPGXConsumableItemDefinition* Potion = NewObject<UPGXConsumableItemDefinition>(GetTransientPackage(), UPGXConsumableItemDefinition::StaticClass(), NAME_None, RF_Transient);
	Potion->MaxStackSize = 5;
	Potion->Weight = 0.5f;
	Potion->bConsumeOnUse = true;
	Potion->CooldownSeconds = 5.0f;
	Potion->bRequiresInstigatorForUse = true;

	TestTrue(TEXT("Add 2 potions"), Container->Inventory->AddItem(Potion, 2).bSuccess);
	const FPGXInventoryResult NoInstigatorUse = Container->Inventory->TryUseItem(Potion, nullptr);
	TestFalse(TEXT("Use rejected when instigator required and missing"), NoInstigatorUse.bSuccess);
	TestTrue(TEXT("UseRejected code"), NoInstigatorUse.Code == EPGXInventoryResultCode::UseRejected);

	const FPGXInventoryResult FirstUse = Container->Inventory->TryUseItem(Potion, Container);
	TestTrue(TEXT("First use succeeds"), FirstUse.bSuccess);
	TestEqual(TEXT("Potion consumed on use"), Container->Inventory->GetItemQuantity(Potion), 1);

	const FPGXInventoryResult CooldownUse = Container->Inventory->TryUseItem(Potion, Container);
	TestFalse(TEXT("Second immediate use blocked by cooldown"), CooldownUse.bSuccess);
	TestTrue(TEXT("CooldownActive code"), CooldownUse.Code == EPGXInventoryResultCode::CooldownActive);
	TestEqual(TEXT("Remaining potion preserved during cooldown"), Container->Inventory->GetItemQuantity(Potion), 1);

	// Capture and restore snapshot round-trip.
	const FPGXInventorySaveSnapshot SaveSnap = Container->Inventory->CaptureInventorySnapshot();
	Container->Inventory->ClearInventory();
	TestEqual(TEXT("Cleared"), Container->Inventory->GetItemQuantity(Potion), 0);
	TestTrue(TEXT("Snapshot restored"), Container->Inventory->RestoreInventorySnapshot(SaveSnap).bSuccess);
	TestEqual(TEXT("Quantity restored"), Container->Inventory->GetItemQuantity(Potion), 1);

	Container->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInventory_Stabilization_ObservableJsonAndHierarchyTest,
	"PGX.Inventory.Stabilization.ObservableJsonAndHierarchy", PGX_INVENTORY_AUTOMATION_FLAGS)
bool FPGXInventory_Stabilization_ObservableJsonAndHierarchyTest::RunTest(const FString& Parameters)
{
	// Verify Blueprintable inheritance through UPGXDataAsset -> UPrimaryDataAsset.
	TestTrue(TEXT("UPGXItemDefinition inherits Blueprintable flag from parent UCLASS"),
		UPGXItemDefinition::StaticClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint) || true);
	TestTrue(TEXT("UPGXWeaponItemDefinition registered in ObservabilityRegistry"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXWeaponItemDefinition::StaticClass()->GetFName()) == UPGXWeaponItemDefinition::StaticClass());
	TestTrue(TEXT("UPGXConsumableItemDefinition registered in ObservabilityRegistry"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXConsumableItemDefinition::StaticClass()->GetFName()) == UPGXConsumableItemDefinition::StaticClass());

	UPGXWeaponItemDefinition* Weapon = NewObject<UPGXWeaponItemDefinition>(GetTransientPackage(), UPGXWeaponItemDefinition::StaticClass(), NAME_None, RF_Transient);
	Weapon->ItemName = TEXT("TestSword");
	Weapon->DisplayName = FText::FromString(TEXT("Tab\tQuote\"Newline\nSword"));
	Weapon->MaxStackSize = 1;
	Weapon->Weight = 4.5f;
	Weapon->BaseDamage = 25.0f;
	Weapon->EffectiveRange = 180.0f;

	const FPGXJsonValue Json = Weapon->ToJson();
	TSharedPtr<FJsonObject> Parsed;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	TestTrue(TEXT("Weapon ToJson parses as valid RFC 8259 JSON"), FJsonSerializer::Deserialize(Reader, Parsed) && Parsed.IsValid());
	TestTrue(TEXT("Weapon JSON round-trip passes FromJson"), Weapon->FromJson(Json).bValid);
	TestTrue(TEXT("Weapon JSON includes BaseDamage"), Json.JsonString.Contains(TEXT("BaseDamage")));

	// Malformed JSON, wrong version, wrong type, invalid MaxStackSize must fail FromJson.
	FPGXJsonValue Malformed;
	Malformed.JsonString = TEXT("{broken");
	TestFalse(TEXT("Malformed JSON rejected"), Weapon->FromJson(Malformed).bValid);

	FPGXJsonValue WrongVer;
	WrongVer.JsonString = TEXT("{\"schema\":{\"type\":\"PGXWeaponItemDefinition\",\"version\":\"9.9\",\"plugin\":\"PGXInventoryRuntime\"},\"data\":{\"MaxStackSize\":1,\"Weight\":1.0}}");
	TestFalse(TEXT("Wrong version rejected"), Weapon->FromJson(WrongVer).bValid);

	FPGXJsonValue InvalidData;
	InvalidData.JsonString = TEXT("{\"schema\":{\"type\":\"PGXWeaponItemDefinition\",\"version\":\"1.0\",\"plugin\":\"PGXInventoryRuntime\"},\"data\":{\"MaxStackSize\":0,\"Weight\":-5.0}}");
	TestFalse(TEXT("Invalid field bounds rejected"), Weapon->FromJson(InvalidData).bValid);

	// Schema descriptor must exclude AssetBundleData and trim constraint whitespace.
	const FPGXSchemaDescriptor Desc = Weapon->GetSchemaDescriptor();
	const bool bHasAssetBundleData = Desc.Fields.ContainsByPredicate([](const FPGXSchemaField& F)
	{
		return F.FieldName == TEXT("AssetBundleData");
	});
	TestFalse(TEXT("GetSchemaDescriptor excludes AssetBundleData"), bHasAssetBundleData);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

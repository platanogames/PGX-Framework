// Copyright PGX Framework. All Rights Reserved.

#include "PGXInventoryBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PGXInventoryComponent.h"
#include "PGXInventorySubsystem.h"
#include "PGXItemDefinition.h"

UPGXInventorySubsystem* UPGXInventoryBlueprintLibrary::GetInventorySubsystem(const UObject* WorldContextObject)
{
	if (!GEngine || !IsValid(WorldContextObject))
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UPGXInventorySubsystem>();
		}
	}
	return nullptr;
}

FPGXInventoryResult UPGXInventoryBlueprintLibrary::RegisterItemDefinition(const UObject* WorldContextObject, const UPGXItemDefinition* Definition)
{
	if (UPGXInventorySubsystem* Sub = GetInventorySubsystem(WorldContextObject))
	{
		return Sub->RegisterItemDefinition(Definition);
	}
	return FPGXInventoryResult::Failure(EPGXInventoryResultCode::SourceMissing, Definition, 0, TEXT("Inventory subsystem unavailable."));
}

const UPGXItemDefinition* UPGXInventoryBlueprintLibrary::FindItemDefinitionByTag(const UObject* WorldContextObject, FGameplayTag ItemTag)
{
	if (const UPGXInventorySubsystem* Sub = GetInventorySubsystem(WorldContextObject))
	{
		return Sub->FindItemDefinitionByTag(ItemTag);
	}
	return nullptr;
}

FPGXInventoryResult UPGXInventoryBlueprintLibrary::TransferBetweenInventories(
	UPGXInventoryComponent* Source,
	UPGXInventoryComponent* Destination,
	const UPGXItemDefinition* Definition,
	int32 Quantity)
{
	if (!IsValid(Source))
	{
		return FPGXInventoryResult::Failure(EPGXInventoryResultCode::SourceMissing, Definition, Quantity, TEXT("Source inventory missing."));
	}
	return Source->TransferItemTo(Destination, Definition, Quantity);
}

int32 UPGXInventoryBlueprintLibrary::GetRegisteredInventoryCount(const UObject* WorldContextObject)
{
	if (const UPGXInventorySubsystem* Sub = GetInventorySubsystem(WorldContextObject))
	{
		return Sub->GetRegisteredInventoryCount();
	}
	return 0;
}

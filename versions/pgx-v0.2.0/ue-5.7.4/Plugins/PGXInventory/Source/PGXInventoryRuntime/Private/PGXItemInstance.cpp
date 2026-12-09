// Copyright PGX Framework. All Rights Reserved.

#include "PGXItemInstance.h"

#include "Net/UnrealNetwork.h"
#include "PGXItemDefinition.h"

void UPGXItemInstance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPGXItemInstance, Definition);
	DOREPLIFETIME(UPGXItemInstance, StackCount);
}

void UPGXItemInstance::InitializeItem(const UPGXItemDefinition* InDefinition, int32 InStackCount)
{
	if (!IsValid(InDefinition))
	{
		Definition = nullptr;
		StackCount = 0;
		return;
	}

	Definition = InDefinition;
	const int32 MaxStackSize = FMath::Max(1, InDefinition->MaxStackSize);
	StackCount = FMath::Clamp(InStackCount, 1, MaxStackSize);
}

bool UPGXItemInstance::CanStackWith(const UPGXItemDefinition* OtherDefinition) const
{
	return IsValid(OtherDefinition)
		&& IsValid(Definition)
		&& Definition == OtherDefinition
		&& StackCount > 0
		&& StackCount < FMath::Max(1, Definition->MaxStackSize);
}

int32 UPGXItemInstance::GetAvailableStackSpace() const
{
	if (!IsValid(Definition) || StackCount <= 0)
	{
		return 0;
	}

	const int64 MaxStack = static_cast<int64>(FMath::Max(1, Definition->MaxStackSize));
	const int64 Available = FMath::Max<int64>(0, MaxStack - static_cast<int64>(StackCount));
	return static_cast<int32>(FMath::Min<int64>(Available, static_cast<int64>(MAX_int32)));
}

double UPGXItemInstance::GetStackWeightDouble() const
{
	if (!IsValid(Definition) || StackCount <= 0 || !FMath::IsFinite(Definition->Weight))
	{
		return 0.0;
	}
	return static_cast<double>(FMath::Max(0.0f, Definition->Weight)) * static_cast<double>(StackCount);
}

float UPGXItemInstance::GetStackWeight() const
{
	return static_cast<float>(GetStackWeightDouble());
}

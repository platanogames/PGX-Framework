// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXWidgetPool.h"

#include "HAL/PlatformTime.h"
#include "PGXUIRuntime.h"

void UPGXWidgetPool::Initialize(int32 InCapacity)
{
	Clear(false);
	Capacity = FMath::Clamp(InCapacity, 0, 4096);
}

FPGXUIResult UPGXWidgetPool::AcquireWidget(TSubclassOf<UUserWidget> WidgetClass, FString DebugName)
{
	if (!IsValid(WidgetClass) || !WidgetClass->IsChildOf(UUserWidget::StaticClass()))
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXWidgetPool] AcquireWidget rejected invalid widget class."));
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidWidgetClass, TEXT("Widget class is invalid."));
	}

	if (GetAcquiredCount() >= Capacity)
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXWidgetPool] AcquireWidget rejected because widget pool is exhausted (%d/%d)."),
			GetAcquiredCount(), Capacity);
		return FPGXUIResult::Failure(EPGXUIResultCode::PoolExhausted, TEXT("Widget pool capacity exhausted."));
	}

	FPGXWidgetPoolEntry* AvailableEntry = PoolEntries.FindByPredicate([](const FPGXWidgetPoolEntry& Entry)
	{
		return Entry.State == EPGXWidgetPoolState::Available;
	});

	if (!AvailableEntry)
	{
		PoolEntries.Emplace();
		AvailableEntry = &PoolEntries.Last();
	}

	// EN: Always issue a fresh handle on every acquisition so stale prior handles can never hijack reused slots.
	// ES: Emitir siempre un handle nuevo en cada adquisicion para evitar secuestro de slots reusados.
	AvailableEntry->WidgetHandle = FPGXUIHandle::NewHandle();
	AvailableEntry->WidgetClass = WidgetClass;
	AvailableEntry->State = EPGXWidgetPoolState::Acquired;
	AvailableEntry->DebugName = DebugName.IsEmpty() ? WidgetClass->GetName() : MoveTemp(DebugName);
	AvailableEntry->AcquiredTimeSeconds = FPlatformTime::Seconds();

	const FPGXWidgetPoolEntry SnapshotEntry = *AvailableEntry;
	NotifyAcquired(SnapshotEntry);

	return FPGXUIResult::Success(SnapshotEntry.WidgetHandle, TEXT("Widget pool entry acquired."));
}

FPGXUIResult UPGXWidgetPool::ReleaseWidget(FPGXUIHandle WidgetHandle)
{
	if (!WidgetHandle.IsValid())
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::WidgetNotAcquired, TEXT("Widget handle is invalid."), WidgetHandle);
	}

	FPGXWidgetPoolEntry* Entry = FindPoolEntry(WidgetHandle);
	if (!Entry)
	{
		if (ReleasedHandleIds.Contains(WidgetHandle.Id))
		{
			return FPGXUIResult::Failure(EPGXUIResultCode::AlreadyReleased, TEXT("Widget handle was already released."), WidgetHandle);
		}
		return FPGXUIResult::Failure(EPGXUIResultCode::WidgetNotAcquired, TEXT("Widget handle was not acquired."), WidgetHandle);
	}

	if (Entry->State == EPGXWidgetPoolState::Available)
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::AlreadyReleased, TEXT("Widget handle was already released."), WidgetHandle);
	}

	FPGXWidgetPoolEntry ReleasedSnapshot = *Entry;
	ReleasedSnapshot.State = EPGXWidgetPoolState::Available;

	if (ReleasedHandleIds.Num() >= 1024)
	{
		ReleasedHandleIds.Reset();
	}
	ReleasedHandleIds.Add(WidgetHandle.Id);

	Entry->State = EPGXWidgetPoolState::Available;
	Entry->WidgetClass = nullptr;
	Entry->DebugName.Reset();
	Entry->AcquiredTimeSeconds = 0.0;

	NotifyReleased(ReleasedSnapshot);
	return FPGXUIResult::Success(WidgetHandle, TEXT("Widget pool entry released."));
}

bool UPGXWidgetPool::HasAcquiredWidget(FPGXUIHandle WidgetHandle) const
{
	const FPGXWidgetPoolEntry* Entry = FindPoolEntry(WidgetHandle);
	return Entry && Entry->State == EPGXWidgetPoolState::Acquired;
}

int32 UPGXWidgetPool::GetCapacity() const
{
	return Capacity;
}

int32 UPGXWidgetPool::GetAcquiredCount() const
{
	int32 AcquiredCount = 0;
	for (const FPGXWidgetPoolEntry& Entry : PoolEntries)
	{
		if (Entry.State == EPGXWidgetPoolState::Acquired)
		{
			++AcquiredCount;
		}
	}
	return AcquiredCount;
}

int32 UPGXWidgetPool::GetAvailableCount() const
{
	return FMath::Max(0, Capacity - GetAcquiredCount());
}

TArray<FPGXWidgetPoolEntry> UPGXWidgetPool::GetPoolSnapshot() const
{
	return PoolEntries;
}

void UPGXWidgetPool::Clear(bool bClearDelegates)
{
	TArray<FPGXWidgetPoolEntry> OldEntries = MoveTemp(PoolEntries);
	PoolEntries.Reset();
	ReleasedHandleIds.Reset();

	if (bClearDelegates)
	{
		OnWidgetAcquired.Clear();
		OnWidgetReleased.Clear();
		OnWidgetAcquiredNative.Clear();
		OnWidgetReleasedNative.Clear();
	}
	else
	{
		for (FPGXWidgetPoolEntry& Entry : OldEntries)
		{
			if (Entry.State == EPGXWidgetPoolState::Acquired)
			{
				Entry.State = EPGXWidgetPoolState::Available;
				NotifyReleased(Entry);
			}
		}
	}
}

FPGXWidgetPoolEntry* UPGXWidgetPool::FindPoolEntry(FPGXUIHandle WidgetHandle)
{
	return PoolEntries.FindByPredicate([WidgetHandle](const FPGXWidgetPoolEntry& Entry)
	{
		return WidgetHandle.IsValid() && Entry.WidgetHandle.Id == WidgetHandle.Id;
	});
}

const FPGXWidgetPoolEntry* UPGXWidgetPool::FindPoolEntry(FPGXUIHandle WidgetHandle) const
{
	return PoolEntries.FindByPredicate([WidgetHandle](const FPGXWidgetPoolEntry& Entry)
	{
		return WidgetHandle.IsValid() && Entry.WidgetHandle.Id == WidgetHandle.Id;
	});
}

void UPGXWidgetPool::NotifyAcquired(const FPGXWidgetPoolEntry& Entry)
{
	OnWidgetAcquiredNative.Broadcast(Entry);
	OnWidgetAcquired.Broadcast(Entry);
}

void UPGXWidgetPool::NotifyReleased(const FPGXWidgetPoolEntry& Entry)
{
	OnWidgetReleasedNative.Broadcast(Entry);
	OnWidgetReleased.Broadcast(Entry);
}

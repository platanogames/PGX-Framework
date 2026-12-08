// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXNotificationManager.h"

#include "HAL/PlatformTime.h"
#include "PGXUIRuntime.h"
#include "Tags/PGXUITags.h"

void UPGXNotificationManager::Initialize(float InDefaultDisplayTimeSeconds, int32 InMaxQueueDepth)
{
	Clear(false);

	if (!FMath::IsFinite(InDefaultDisplayTimeSeconds) || InDefaultDisplayTimeSeconds < 0.0f)
	{
		UE_LOG(LogPGXUI, Warning,
			TEXT("[PGXNotificationManager] Invalid DefaultDisplayTimeSeconds (%.4f); defaulting to 3.0s."),
			InDefaultDisplayTimeSeconds);
		DefaultDisplayTimeSeconds = 3.0f;
	}
	else
	{
		DefaultDisplayTimeSeconds = FMath::Clamp(InDefaultDisplayTimeSeconds, 0.0f, 3600.0f);
	}

	MaxQueueDepth = FMath::Clamp(InMaxQueueDepth, 1, 128);
}

FPGXUIResult UPGXNotificationManager::EnqueueNotification(const FPGXUINotificationRequest& Request)
{
	if (!Request.NotificationTag.IsValid() || !Request.NotificationTag.MatchesTag(TAG_PGX_UI_Notification.GetTag()) || Request.Message.IsEmpty())
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXNotificationManager] EnqueueNotification rejected invalid notification request."));
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidNotification, TEXT("Notification tag or message is invalid."));
	}

	if (!FMath::IsFinite(Request.DisplayTimeSeconds))
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXNotificationManager] EnqueueNotification rejected non-finite DisplayTimeSeconds."));
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidNotification, TEXT("DisplayTimeSeconds must be finite."));
	}

	TArray<FPGXUINotificationEntry> EvictedEntries;
	while (NotificationRecords.Num() >= MaxQueueDepth)
	{
		// Evict lowest priority (and oldest sequence on tie) to guarantee bounded depth.
		int32 EvictIndex = 0;
		for (int32 Index = 1; Index < NotificationRecords.Num(); ++Index)
		{
			const FInternalQueueRecord& Cand = NotificationRecords[Index];
			const FInternalQueueRecord& Best = NotificationRecords[EvictIndex];
			if (Cand.Entry.Request.Priority < Best.Entry.Request.Priority ||
				(Cand.Entry.Request.Priority == Best.Entry.Request.Priority && Cand.SequenceNumber < Best.SequenceNumber))
			{
				EvictIndex = Index;
			}
		}

		FPGXUINotificationEntry Dropped = NotificationRecords[EvictIndex].Entry;
		Dropped.State = EPGXUINotificationState::Dismissed;
		Dropped.DismissedTimeSeconds = FPlatformTime::Seconds();
		EvictedEntries.Add(Dropped);
		NotificationRecords.RemoveAt(EvictIndex);
	}

	FInternalQueueRecord NewRecord;
	NewRecord.SequenceNumber = NextSequenceNumber++;
	NewRecord.Entry.NotificationHandle = FPGXUIHandle::NewHandle();
	NewRecord.Entry.Request = Request;
	if (NewRecord.Entry.Request.DisplayTimeSeconds <= 0.0f)
	{
		NewRecord.Entry.Request.DisplayTimeSeconds = DefaultDisplayTimeSeconds;
	}
	else
	{
		NewRecord.Entry.Request.DisplayTimeSeconds = FMath::Clamp(NewRecord.Entry.Request.DisplayTimeSeconds, 0.0f, 3600.0f);
	}
	NewRecord.Entry.State = EPGXUINotificationState::Queued;
	NewRecord.Entry.QueuedTimeSeconds = FPlatformTime::Seconds();
	NotificationRecords.Add(NewRecord);

	for (const FPGXUINotificationEntry& Dropped : EvictedEntries)
	{
		NotifyDismissed(Dropped);
	}
	NotifyQueued(NewRecord.Entry);

	return FPGXUIResult::Success(NewRecord.Entry.NotificationHandle, TEXT("Notification queued."));
}

FPGXUIResult UPGXNotificationManager::DismissNotification(FPGXUIHandle NotificationHandle)
{
	if (!NotificationHandle.IsValid())
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidNotification, TEXT("Notification handle is invalid."), NotificationHandle);
	}

	const int32 Index = NotificationRecords.IndexOfByPredicate([NotificationHandle](const FInternalQueueRecord& Record)
	{
		return Record.Entry.NotificationHandle.Id == NotificationHandle.Id && Record.Entry.State == EPGXUINotificationState::Queued;
	});
	if (Index == INDEX_NONE)
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::NotificationNotFound, TEXT("Notification was not queued."), NotificationHandle);
	}

	FPGXUINotificationEntry DismissedEntry = NotificationRecords[Index].Entry;
	DismissedEntry.State = EPGXUINotificationState::Dismissed;
	DismissedEntry.DismissedTimeSeconds = FPlatformTime::Seconds();
	NotificationRecords.RemoveAt(Index);

	NotifyDismissed(DismissedEntry);
	return FPGXUIResult::Success(NotificationHandle, TEXT("Notification dismissed."));
}

int32 UPGXNotificationManager::ExpireNotifications(double CurrentTimeSeconds)
{
	const double ResolvedTime = (CurrentTimeSeconds == -1.0)
		? FPlatformTime::Seconds()
		: CurrentTimeSeconds;
	if (!FMath::IsFinite(ResolvedTime))
	{
		return 0;
	}

	TArray<FPGXUINotificationEntry> Expired;
	for (int32 Index = NotificationRecords.Num() - 1; Index >= 0; --Index)
	{
		const FPGXUINotificationEntry& Entry = NotificationRecords[Index].Entry;
		if (Entry.Request.DisplayTimeSeconds > 0.0f &&
			(ResolvedTime - Entry.QueuedTimeSeconds) >= static_cast<double>(Entry.Request.DisplayTimeSeconds))
		{
			FPGXUINotificationEntry ClosedEntry = Entry;
			ClosedEntry.State = EPGXUINotificationState::Dismissed;
			ClosedEntry.DismissedTimeSeconds = ResolvedTime;
			Expired.Add(ClosedEntry);
			NotificationRecords.RemoveAt(Index);
		}
	}

	for (const FPGXUINotificationEntry& ClosedEntry : Expired)
	{
		NotifyDismissed(ClosedEntry);
	}
	return Expired.Num();
}

bool UPGXNotificationManager::HasNotification(FPGXUIHandle NotificationHandle) const
{
	return FindQueuedRecord(NotificationHandle) != nullptr;
}

int32 UPGXNotificationManager::GetQueuedNotificationCount() const
{
	int32 QueuedCount = 0;
	for (const FInternalQueueRecord& Record : NotificationRecords)
	{
		if (Record.Entry.State == EPGXUINotificationState::Queued)
		{
			++QueuedCount;
		}
	}
	return QueuedCount;
}

int32 UPGXNotificationManager::GetMaxQueueDepth() const
{
	return MaxQueueDepth;
}

TArray<FPGXUINotificationEntry> UPGXNotificationManager::GetNotificationQueueSnapshot() const
{
	TArray<FInternalQueueRecord> Sorted = NotificationRecords;
	Sorted.StableSort([](const FInternalQueueRecord& Left, const FInternalQueueRecord& Right)
	{
		if (Left.Entry.Request.Priority != Right.Entry.Request.Priority)
		{
			return Left.Entry.Request.Priority > Right.Entry.Request.Priority;
		}
		return Left.SequenceNumber < Right.SequenceNumber;
	});

	TArray<FPGXUINotificationEntry> Snapshot;
	Snapshot.Reserve(Sorted.Num());
	for (const FInternalQueueRecord& Record : Sorted)
	{
		Snapshot.Add(Record.Entry);
	}
	return Snapshot;
}

void UPGXNotificationManager::Clear(bool bClearDelegates)
{
	TArray<FInternalQueueRecord> OldRecords = MoveTemp(NotificationRecords);
	NotificationRecords.Reset();

	if (bClearDelegates)
	{
		OnNotificationQueued.Clear();
		OnNotificationDismissed.Clear();
		OnNotificationQueuedNative.Clear();
		OnNotificationDismissedNative.Clear();
	}
	else
	{
		const double Now = FPlatformTime::Seconds();
		for (FInternalQueueRecord& Record : OldRecords)
		{
			Record.Entry.State = EPGXUINotificationState::Dismissed;
			Record.Entry.DismissedTimeSeconds = Now;
			NotifyDismissed(Record.Entry);
		}
	}
}

const UPGXNotificationManager::FInternalQueueRecord* UPGXNotificationManager::FindQueuedRecord(FPGXUIHandle NotificationHandle) const
{
	return NotificationRecords.FindByPredicate([NotificationHandle](const FInternalQueueRecord& Record)
	{
		return NotificationHandle.IsValid() &&
			Record.Entry.NotificationHandle.Id == NotificationHandle.Id &&
			Record.Entry.State == EPGXUINotificationState::Queued;
	});
}

UPGXNotificationManager::FInternalQueueRecord* UPGXNotificationManager::FindQueuedRecord(FPGXUIHandle NotificationHandle)
{
	return NotificationRecords.FindByPredicate([NotificationHandle](const FInternalQueueRecord& Record)
	{
		return NotificationHandle.IsValid() &&
			Record.Entry.NotificationHandle.Id == NotificationHandle.Id &&
			Record.Entry.State == EPGXUINotificationState::Queued;
	});
}

void UPGXNotificationManager::NotifyQueued(const FPGXUINotificationEntry& Entry)
{
	OnNotificationQueuedNative.Broadcast(Entry);
	OnNotificationQueued.Broadcast(Entry);
}

void UPGXNotificationManager::NotifyDismissed(const FPGXUINotificationEntry& Entry)
{
	OnNotificationDismissedNative.Broadcast(Entry);
	OnNotificationDismissed.Broadcast(Entry);
}

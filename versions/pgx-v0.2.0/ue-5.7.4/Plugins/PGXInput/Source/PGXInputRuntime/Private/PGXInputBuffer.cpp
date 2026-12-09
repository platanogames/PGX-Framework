// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXInputBuffer.h"

#include "HAL/PlatformTime.h"
#include "PGXInputRuntime.h"
#include "Templates/TypeCompatibleBytes.h"

namespace PGXInputBufferInternal
{
	static bool IsStrictFiniteDouble(double V)
	{
		return (BitCast<uint64>(V) & 0x7FF0000000000000ULL) != 0x7FF0000000000000ULL;
	}
}

void UPGXInputBuffer::Configure(int32 InCapacity, double InWindowSeconds)
{
	Capacity = FMath::Clamp(InCapacity, 1, 128);
	if (!FMath::IsFinite(InWindowSeconds) || InWindowSeconds < 0.0)
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputBuffer] Configure clamped invalid WindowSeconds (%.4f) to 0.0"), InWindowSeconds);
		WindowSeconds = 0.0;
	}
	else
	{
		WindowSeconds = FMath::Clamp(InWindowSeconds, 0.0, 3600.0);
	}
	EnforceCapacity();
}

void UPGXInputBuffer::RecordInput(FGameplayTag ActionTag, FVector Value, double Timestamp)
{
	if (!ActionTag.IsValid())
	{
		return;
	}

	if (Value.ContainsNaN()
		|| !PGXInputBufferInternal::IsStrictFiniteDouble(Value.X)
		|| !PGXInputBufferInternal::IsStrictFiniteDouble(Value.Y)
		|| !PGXInputBufferInternal::IsStrictFiniteDouble(Value.Z))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputBuffer] Rejecting non-finite input vector for action '%s'"), *ActionTag.ToString());
		return;
	}

	double ResolvedTimestamp = 0.0;
	if (!TryResolveTime(Timestamp, ResolvedTimestamp))
	{
		return;
	}

	TrimExpired(ResolvedTimestamp);

	FPGXInputBufferEntry Entry;
	Entry.ActionTag = ActionTag;
	Entry.Timestamp = ResolvedTimestamp;
	Entry.Value = Value;

	// EN: Insert in ascending timestamp order so capacity eviction always drops the truly oldest entry.
	// ES: Insertar ordenado por timestamp ascendente para que el desalojo por capacidad siempre elimine la entrada mas antigua.
	int32 InsertIndex = Entries.Num();
	while (InsertIndex > 0 && Entries[InsertIndex - 1].Timestamp > ResolvedTimestamp)
	{
		--InsertIndex;
	}
	Entries.Insert(Entry, InsertIndex);
	EnforceCapacity();
}

bool UPGXInputBuffer::ContainsRecentInput(FGameplayTag ActionTag, double CurrentTime) const
{
	if (!ActionTag.IsValid())
	{
		return false;
	}

	double ResolvedTime = 0.0;
	if (!TryResolveTime(CurrentTime, ResolvedTime))
	{
		return false;
	}

	return Entries.ContainsByPredicate([ActionTag, ResolvedTime, this](const FPGXInputBufferEntry& Entry)
	{
		const double Age = ResolvedTime - Entry.Timestamp;
		return Entry.ActionTag == ActionTag && Age >= 0.0 && Age <= WindowSeconds;
	});
}

bool UPGXInputBuffer::ConsumeRecentInput(FGameplayTag ActionTag, double CurrentTime)
{
	FVector UnusedValue = FVector::ZeroVector;
	return ConsumeRecentInputWithValue(ActionTag, UnusedValue, CurrentTime);
}

bool UPGXInputBuffer::ConsumeRecentInputWithValue(FGameplayTag ActionTag, FVector& OutValue, double CurrentTime)
{
	OutValue = FVector::ZeroVector;
	if (!ActionTag.IsValid())
	{
		return false;
	}

	double ResolvedTime = 0.0;
	if (!TryResolveTime(CurrentTime, ResolvedTime))
	{
		return false;
	}

	TrimExpired(ResolvedTime);

	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const FPGXInputBufferEntry& Entry = Entries[Index];
		const double Age = ResolvedTime - Entry.Timestamp;
		if (Entry.ActionTag == ActionTag && Age >= 0.0 && Age <= WindowSeconds)
		{
			OutValue = Entry.Value;
			Entries.RemoveAt(Index, 1, EAllowShrinking::No);
			return true;
		}
	}

	return false;
}

void UPGXInputBuffer::TrimExpiredEntries(double CurrentTime)
{
	double ResolvedTime = 0.0;
	if (TryResolveTime(CurrentTime, ResolvedTime))
	{
		TrimExpired(ResolvedTime);
	}
}

void UPGXInputBuffer::Clear()
{
	Entries.Reset();
}

TArray<FPGXInputBufferEntry> UPGXInputBuffer::GetBufferedInputs() const
{
	return Entries;
}

TArray<FPGXInputBufferEntry> UPGXInputBuffer::GetBufferedInputsAtTime(double CurrentTime) const
{
	double ResolvedTime = 0.0;
	if (!TryResolveTime(CurrentTime, ResolvedTime))
	{
		return {};
	}

	TArray<FPGXInputBufferEntry> Result;
	Result.Reserve(Entries.Num());
	for (const FPGXInputBufferEntry& Entry : Entries)
	{
		const double Age = ResolvedTime - Entry.Timestamp;
		if (Age >= 0.0 && Age <= WindowSeconds)
		{
			Result.Add(Entry);
		}
	}
	return Result;
}

int32 UPGXInputBuffer::Num() const
{
	return Entries.Num();
}

int32 UPGXInputBuffer::GetCapacity() const
{
	return Capacity;
}

double UPGXInputBuffer::GetWindowSeconds() const
{
	return WindowSeconds;
}

void UPGXInputBuffer::TrimExpired(double CurrentTime)
{
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		const double Age = CurrentTime - Entries[Index].Timestamp;
		if (Age > WindowSeconds)
		{
			Entries.RemoveAt(Index, 1, EAllowShrinking::No);
		}
	}
}

void UPGXInputBuffer::EnforceCapacity()
{
	const int32 ExcessCount = Entries.Num() - Capacity;
	if (ExcessCount > 0)
	{
		Entries.RemoveAt(0, ExcessCount, EAllowShrinking::No);
	}
}

bool UPGXInputBuffer::TryResolveTime(double MaybeTime, double& OutTime)
{
	if (!PGXInputBufferInternal::IsStrictFiniteDouble(MaybeTime))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputBuffer] Rejecting non-finite timestamp"));
		return false;
	}
	if (MaybeTime == -1.0)
	{
		OutTime = FPlatformTime::Seconds();
		return true;
	}
	if (MaybeTime < 0.0)
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputBuffer] Rejecting invalid timestamp %.4f"), MaybeTime);
		return false;
	}
	OutTime = MaybeTime;
	return true;
}


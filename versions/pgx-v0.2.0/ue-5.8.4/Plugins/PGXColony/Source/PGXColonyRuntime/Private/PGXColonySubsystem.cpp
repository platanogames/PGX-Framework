// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXColonySubsystem.h"
#include "PGXColonyRuntime.h"
#include "Engine/GameInstance.h"
#include "Logging/PGXLogMacros.h"
#include "Subsystems/PGXLogSubsystem.h"

#include <limits>

void UPGXColonySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UPGXLogSubsystem>();
	Super::Initialize(Collection);

	NextSurvivorId = 1;
	SurvivorRegistry.Reset();
	bInitialized = true;

	PGX_LOG_INFO(LogPGXColony, TEXT("UPGXColonySubsystem: Initialized (game instance: %s)"),
		GetGameInstance() ? *GetGameInstance()->GetName() : TEXT("<null>"));
}

void UPGXColonySubsystem::Deinitialize()
{
	const int32 LeakedSurvivors = SurvivorRegistry.Num();
	if (LeakedSurvivors > 0)
	{
		PGX_LOG_WARNING(LogPGXColony,
			TEXT("UPGXColonySubsystem: Deinitialize with %d survivor(s) still registered. Owners should unregister explicitly when colony tear-down happens before subsystem teardown."),
			LeakedSurvivors);
	}

	ClearAllSurvivors();
	NextSurvivorId = 1;
	bInitialized = false;

	PGX_LOG_INFO(LogPGXColony, TEXT("UPGXColonySubsystem: Deinitialized"));

	Super::Deinitialize();
}

bool UPGXColonySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer);
}

// ============================================================================
// Survivor Registry (Development Preview slice)
// ============================================================================

FPGXColonySurvivorHandle UPGXColonySubsystem::RegisterSurvivor(FGameplayTag DefinitionTag, FPGXColonyResult& OutResult)
{
	if (!bInitialized)
	{
		OutResult = FPGXColonyResult::MakeFailure(EPGXColonyResultCode::SubsystemUnavailable,
			TEXT("RegisterSurvivor: UPGXColonySubsystem is not initialized."));
		return FPGXColonySurvivorHandle();
	}

	int32 AssignedId = NextSurvivorId;
	if (AssignedId <= 0 || SurvivorRegistry.Contains(AssignedId))
	{
		AssignedId = 1;
		while (AssignedId < std::numeric_limits<int32>::max() && SurvivorRegistry.Contains(AssignedId))
		{
			++AssignedId;
		}
		if (SurvivorRegistry.Contains(AssignedId))
		{
			OutResult = FPGXColonyResult::MakeFailure(EPGXColonyResultCode::Failure,
				TEXT("RegisterSurvivor: Survivor id space exhausted."));
			return FPGXColonySurvivorHandle();
		}
	}
	NextSurvivorId = (AssignedId < std::numeric_limits<int32>::max()) ? (AssignedId + 1) : 1;

	FPGXColonySurvivorHandle NewHandle;
	NewHandle.SurvivorId = AssignedId;
	NewHandle.DefinitionTag = DefinitionTag;

	SurvivorRegistry.Add(NewHandle.SurvivorId, NewHandle);
	OutResult = FPGXColonyResult::MakeSuccess();

	PGX_LOG_INFO(LogPGXColony, TEXT("UPGXColonySubsystem::RegisterSurvivor - id=%d, definitionTag=%s"),
		NewHandle.SurvivorId,
		DefinitionTag.IsValid() ? *DefinitionTag.ToString() : TEXT("<none>"));

	return NewHandle;
}

FPGXColonyResult UPGXColonySubsystem::UnregisterSurvivor(const FPGXColonySurvivorHandle& Handle)
{
	if (!bInitialized)
	{
		return FPGXColonyResult::MakeFailure(EPGXColonyResultCode::SubsystemUnavailable,
			TEXT("UnregisterSurvivor: UPGXColonySubsystem is not initialized."));
	}

	if (!Handle.IsValid())
	{
		return FPGXColonyResult::MakeFailure(EPGXColonyResultCode::InvalidInput,
			TEXT("UnregisterSurvivor: Handle is invalid (SurvivorId<=0)"));
	}

	const FPGXColonySurvivorHandle* Existing = SurvivorRegistry.Find(Handle.SurvivorId);
	if (!Existing)
	{
		return FPGXColonyResult::MakeFailure(EPGXColonyResultCode::NotFound,
			FString::Printf(TEXT("UnregisterSurvivor: SurvivorId=%d not registered"), Handle.SurvivorId));
	}

	if (Handle.DefinitionTag.IsValid() && Existing->DefinitionTag != Handle.DefinitionTag)
	{
		return FPGXColonyResult::MakeFailure(EPGXColonyResultCode::InvalidInput,
			FString::Printf(TEXT("UnregisterSurvivor: Handle DefinitionTag mismatch for SurvivorId=%d"), Handle.SurvivorId));
	}

	SurvivorRegistry.Remove(Handle.SurvivorId);

	PGX_LOG_INFO(LogPGXColony, TEXT("UPGXColonySubsystem::UnregisterSurvivor - id=%d"), Handle.SurvivorId);

	return FPGXColonyResult::MakeSuccess();
}

TArray<FPGXColonySurvivorHandle> UPGXColonySubsystem::GetSurvivorSnapshot() const
{
	TArray<FPGXColonySurvivorHandle> Snapshot;
	if (!bInitialized)
	{
		return Snapshot;
	}

	Snapshot.Reserve(SurvivorRegistry.Num());
	for (const TPair<int32, FPGXColonySurvivorHandle>& Pair : SurvivorRegistry)
	{
		Snapshot.Add(Pair.Value);
	}
	Snapshot.Sort([](const FPGXColonySurvivorHandle& A, const FPGXColonySurvivorHandle& B)
	{
		return A.SurvivorId < B.SurvivorId;
	});
	return Snapshot;
}

bool UPGXColonySubsystem::FindSurvivor(int32 SurvivorId, FPGXColonySurvivorHandle& OutHandle) const
{
	if (!bInitialized || SurvivorId <= 0)
	{
		OutHandle = FPGXColonySurvivorHandle();
		return false;
	}

	const FPGXColonySurvivorHandle* Found = SurvivorRegistry.Find(SurvivorId);
	if (Found)
	{
		OutHandle = *Found;
		return true;
	}
	OutHandle = FPGXColonySurvivorHandle();
	return false;
}

void UPGXColonySubsystem::ClearAllSurvivors()
{
	SurvivorRegistry.Reset();
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXSaveVersioning.h"
#include "PGXSaveGame.h"
#include "Containers/Queue.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeLock.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "Logging/PGXLogCategories.h"
#include "Logging/PGXLogMacros.h"

namespace PGXSaveVersioningPrivate
{
	static FCriticalSection GMigrationsMutex;
}

TArray<FPGXSaveVersioning::FMigrationStep> FPGXSaveVersioning::RegisteredMigrations;

// ============================================================================
// EN: Migration registration
// ES: Registro de migraciones
// ============================================================================

void FPGXSaveVersioning::RegisterMigration(int32 FromVersion, int32 ToVersion,
	TFunction<bool(UPGXSaveGame*)> MigrationFn)
{
	RegisterMigrationForDomain(FGameplayTag(), FromVersion, ToVersion, MoveTemp(MigrationFn));
}

void FPGXSaveVersioning::RegisterMigrationForDomain(FGameplayTag DomainTag, int32 FromVersion, int32 ToVersion,
	TFunction<bool(UPGXSaveGame*)> MigrationFn)
{
	if (FromVersion >= ToVersion)
	{
		if (IsInGameThread())
		{
			PGX_LOG_WARNING(LogPGXSave,
				TEXT("[Versioning] Invalid migration: FromVersion (%d) must be less than ToVersion (%d)"),
				FromVersion, ToVersion);
		}
		return;
	}

	if (!MigrationFn)
	{
		if (IsInGameThread())
		{
			PGX_LOG_WARNING(LogPGXSave,
				TEXT("[Versioning] Null migration function for %d -> %d"),
				FromVersion, ToVersion);
		}
		return;
	}

	FScopeLock Lock(&PGXSaveVersioningPrivate::GMigrationsMutex);

	const int32 Removed = RegisteredMigrations.RemoveAll([&DomainTag, FromVersion, ToVersion](const FMigrationStep& Step)
	{
		return Step.DomainTag == DomainTag && Step.FromVersion == FromVersion && Step.ToVersion == ToVersion;
	});
	if (Removed > 0 && IsInGameThread())
	{
		PGX_LOG_WARNING(LogPGXSave,
			TEXT("[Versioning] Migration %d -> %d (domain=%s) already registered, overwriting"),
			FromVersion, ToVersion, DomainTag.IsValid() ? *DomainTag.ToString() : TEXT("*"));
	}

	FMigrationStep Step;
	Step.DomainTag = DomainTag;
	Step.FromVersion = FromVersion;
	Step.ToVersion = ToVersion;
	Step.MigrationFn = MoveTemp(MigrationFn);
	RegisteredMigrations.Add(MoveTemp(Step));

	if (IsInGameThread())
	{
		PGX_LOG_INFO(LogPGXSave, TEXT("[Versioning] Registered migration: v%d -> v%d (domain=%s, total=%d)"),
			FromVersion, ToVersion,
			DomainTag.IsValid() ? *DomainTag.ToString() : TEXT("*"),
			RegisteredMigrations.Num());
	}
}

// ============================================================================
// EN: Migration execution (BFS shortest path + transactional UPROPERTY rollback)
// ES: Ejecucion de migracion (BFS camino mas corto + rollback transaccional de UPROPERTY)
// ============================================================================

bool FPGXSaveVersioning::FindMigrationChainLocked(
	int32 FromVersion,
	int32 ToVersion,
	const FGameplayTag& DomainTag,
	TArray<FMigrationStep>& OutChain)
{
	OutChain.Empty();

	if (FromVersion == ToVersion)
	{
		return true;
	}
	if (FromVersion > ToVersion)
	{
		return false;
	}

	// Build BFS shortest path preferring exact domain match over global (*) fallback for identical edges
	TQueue<int32> Queue;
	TMap<int32, int32> ParentVersion;
	TMap<int32, FMigrationStep> EdgeToVersion;
	TSet<int32> Visited;

	Queue.Enqueue(FromVersion);
	Visited.Add(FromVersion);

	bool bReached = false;
	while (!Queue.IsEmpty())
	{
		int32 Current = 0;
		Queue.Dequeue(Current);
		if (Current == ToVersion)
		{
			bReached = true;
			break;
		}

		// Collect candidate outgoing edges matching DomainTag (exact first, then unscoped wildcard)
		TMap<int32, FMigrationStep> BestEdgePerTarget;
		for (const FMigrationStep& Step : RegisteredMigrations)
		{
			if (Step.FromVersion != Current || Step.ToVersion > ToVersion)
			{
				continue;
			}
			const bool bExactDomain = DomainTag.IsValid() && Step.DomainTag == DomainTag;
			const bool bWildcardDomain = !Step.DomainTag.IsValid();
			if (!bExactDomain && !bWildcardDomain)
			{
				continue;
			}

			if (!BestEdgePerTarget.Contains(Step.ToVersion) || bExactDomain)
			{
				BestEdgePerTarget.Add(Step.ToVersion, Step);
			}
		}

		TArray<int32> SortedTargets;
		BestEdgePerTarget.GetKeys(SortedTargets);
		SortedTargets.Sort();

		for (const int32 NextVer : SortedTargets)
		{
			if (!Visited.Contains(NextVer))
			{
				Visited.Add(NextVer);
				ParentVersion.Add(NextVer, Current);
				EdgeToVersion.Add(NextVer, BestEdgePerTarget.FindChecked(NextVer));
				Queue.Enqueue(NextVer);
			}
		}
	}

	if (!bReached)
	{
		return false;
	}

	TArray<FMigrationStep> Reversed;
	int32 Cursor = ToVersion;
	while (Cursor != FromVersion)
	{
		const FMigrationStep* Edge = EdgeToVersion.Find(Cursor);
		const int32* Prev = ParentVersion.Find(Cursor);
		if (!Edge || !Prev)
		{
			return false;
		}
		Reversed.Add(*Edge);
		Cursor = *Prev;
	}

	Algo::Reverse(Reversed);
	OutChain = MoveTemp(Reversed);
	return true;
}

EPGXSaveResult FPGXSaveVersioning::MigrateToVersion(UPGXSaveGame* SaveGame, int32 TargetVersion, FGameplayTag DomainTag)
{
	if (!IsValid(SaveGame))
	{
		if (IsInGameThread())
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Versioning] MigrateToVersion: SaveGame is null"));
		}
		return EPGXSaveResult::Failed;
	}

	const int32 CurrentVersion = SaveGame->SaveFormatVersion;
	if (CurrentVersion == TargetVersion)
	{
		return EPGXSaveResult::Success;
	}

	if (CurrentVersion > TargetVersion)
	{
		if (IsInGameThread())
		{
			PGX_LOG_WARNING(LogPGXSave,
				TEXT("[Versioning] Downgrade not supported: save is v%d, target is v%d"),
				CurrentVersion, TargetVersion);
		}
		return EPGXSaveResult::VersionMismatch;
	}

	const FGameplayTag EffectiveDomainTag = DomainTag.IsValid() ? DomainTag : SaveGame->DomainTag;
	TArray<FMigrationStep> Chain;
	{
		FScopeLock Lock(&PGXSaveVersioningPrivate::GMigrationsMutex);
		if (!FindMigrationChainLocked(CurrentVersion, TargetVersion, EffectiveDomainTag, Chain))
		{
			if (IsInGameThread())
			{
				PGX_LOG_ERROR(LogPGXSave,
					TEXT("[Versioning] No migration path from v%d to v%d"),
					CurrentVersion, TargetVersion);
			}
			return EPGXSaveResult::VersionMismatch;
		}
	}

	// Snapshot full SaveGame UPROPERTY state on transient copy before mutating in place
	UPGXSaveGame* RollbackSnapshot = IsInGameThread()
		? DuplicateObject<UPGXSaveGame>(SaveGame, GetTransientPackage())
		: nullptr;

	for (const FMigrationStep& Step : Chain)
	{
		if (IsInGameThread())
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("[Versioning] Running migration: v%d -> v%d (class: %s)"),
				Step.FromVersion, Step.ToVersion, *SaveGame->GetClass()->GetName());
		}

		if (!Step.MigrationFn(SaveGame))
		{
			if (IsInGameThread())
			{
				PGX_LOG_ERROR(LogPGXSave,
					TEXT("[Versioning] Migration v%d -> v%d FAILED for '%s' — rolling back"),
					Step.FromVersion, Step.ToVersion, *SaveGame->GetClass()->GetName());
			}

			if (IsValid(RollbackSnapshot))
			{
				for (TFieldIterator<FProperty> PropIt(SaveGame->GetClass()); PropIt; ++PropIt)
				{
					FProperty* Prop = *PropIt;
					if (Prop && !Prop->HasAnyPropertyFlags(CPF_Transient))
					{
						Prop->CopyCompleteValue_InContainer(SaveGame, RollbackSnapshot);
					}
				}
				SaveGame->SaveFormatVersion = RollbackSnapshot->SaveFormatVersion;
			}
			else
			{
				SaveGame->SaveFormatVersion = CurrentVersion;
			}

			return EPGXSaveResult::Failed;
		}

		SaveGame->SaveFormatVersion = Step.ToVersion;
	}

	if (IsInGameThread())
	{
		PGX_LOG_INFO(LogPGXSave, TEXT("[Versioning] Migration complete: v%d -> v%d for '%s'"),
			CurrentVersion, TargetVersion, *SaveGame->GetClass()->GetName());
	}

	return EPGXSaveResult::Success;
}

// ============================================================================
// EN: Queries
// ES: Consultas
// ============================================================================

bool FPGXSaveVersioning::HasMigrationPath(int32 FromVersion, int32 ToVersion, FGameplayTag DomainTag)
{
	FScopeLock Lock(&PGXSaveVersioningPrivate::GMigrationsMutex);
	TArray<FMigrationStep> Chain;
	return FindMigrationChainLocked(FromVersion, ToVersion, DomainTag, Chain);
}

int32 FPGXSaveVersioning::GetRegisteredMigrationCount()
{
	FScopeLock Lock(&PGXSaveVersioningPrivate::GMigrationsMutex);
	return RegisteredMigrations.Num();
}

void FPGXSaveVersioning::ClearAllMigrations()
{
	FScopeLock Lock(&PGXSaveVersioningPrivate::GMigrationsMutex);
	RegisteredMigrations.Empty();
}

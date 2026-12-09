// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Utils/FPGXConsoleCommandRegistry.h"

#include "HAL/CriticalSection.h"
#include "Logging/PGXLogCategories.h"
#include "Misc/ScopeLock.h"

struct FPGXConsoleCommandRegistryPrivate
{
	static FCriticalSection& GetRegistryLock()
	{
		static FCriticalSection Lock;
		return Lock;
	}

	// Process-wide refcount for console commands registered through any
	// FPGXConsoleCommandRegistry instance (handles simultaneous Multi-PIE
	// GameInstances without duplicate registration warnings or UAF on teardown).
	static TMap<FString, int32>& GetSharedRefCounts()
	{
		static TMap<FString, int32> RefCounts;
		return RefCounts;
	}

	static FString NormalizeCommandKey(const TCHAR* Name)
	{
		return Name ? FString(Name).ToLower() : FString();
	}

	static void ReleaseSharedCommand(const FString& CommandKey, const FString& OriginalName)
	{
		TMap<FString, int32>& RefCounts = GetSharedRefCounts();
		int32* CountPtr = RefCounts.Find(CommandKey);
		if (!CountPtr)
		{
			return;
		}

		--(*CountPtr);
		if (*CountPtr <= 0)
		{
			RefCounts.Remove(CommandKey);
			IConsoleManager& Manager = IConsoleManager::Get();
			if (IConsoleObject* LiveObj = Manager.FindConsoleObject(*OriginalName))
			{
				Manager.UnregisterConsoleObject(LiveObj, false);
			}
		}
	}

	template <typename TRegisterFn>
	static IConsoleCommand* RegisterWithRefCount(
		TArray<FPGXConsoleCommandRegistry::FRegisteredEntry>& Entries,
		const TCHAR* Name,
		const TCHAR* LogContext,
		TRegisterFn&& RegisterFn)
	{
		if (!Name || Name[0] == TEXT('\0'))
		{
			UE_LOG(LogPGXSettings, Warning, TEXT("[FPGXConsoleCommandRegistry] %s failed: empty command name"), LogContext);
			return nullptr;
		}

		FScopeLock Guard(&GetRegistryLock());
		const FString Key = NormalizeCommandKey(Name);

		// Idempotent if this same registry instance already registered the command.
		for (const auto& Entry : Entries)
		{
			if (Entry.CommandKey == Key)
			{
				return Entry.Command;
			}
		}

		IConsoleManager& Manager = IConsoleManager::Get();
		TMap<FString, int32>& RefCounts = GetSharedRefCounts();

		if (int32* ExistingCount = RefCounts.Find(Key); ExistingCount && *ExistingCount > 0)
		{
			if (IConsoleObject* LiveObj = Manager.FindConsoleObject(Name))
			{
				if (IConsoleCommand* LiveCmd = LiveObj->AsCommand())
				{
					++(*ExistingCount);
					Entries.Add({ Key, FString(Name), LiveCmd });
					return LiveCmd;
				}
			}
			// Stale entry externally unregistered; clean up and re-register below.
			RefCounts.Remove(Key);
		}
		else if (Manager.FindConsoleObject(Name) != nullptr)
		{
			// Foreign console object not owned by FPGXConsoleCommandRegistry:
			// do not overwrite or take ownership of its lifetime.
			UE_LOG(LogPGXSettings, Warning,
				TEXT("[FPGXConsoleCommandRegistry] %s skipped: foreign console object '%s' already exists"),
				LogContext, Name);
			return nullptr;
		}

		IConsoleCommand* Cmd = RegisterFn(Manager);
		if (Cmd)
		{
			RefCounts.Add(Key, 1);
			Entries.Add({ Key, FString(Name), Cmd });
		}
		else
		{
			UE_LOG(LogPGXSettings, Warning, TEXT("[FPGXConsoleCommandRegistry] %s failed: %s"), LogContext, Name);
		}
		return Cmd;
	}
};

IConsoleCommand* FPGXConsoleCommandRegistry::RegisterCommand(
	const TCHAR* Name,
	const TCHAR* Help,
	const FConsoleCommandDelegate& Command,
	uint32 Flags)
{
	return FPGXConsoleCommandRegistryPrivate::RegisterWithRefCount(
		RegisteredEntries,
		Name,
		TEXT("RegisterCommand"),
		[Name, Help, &Command, Flags](IConsoleManager& Manager)
		{
			return Manager.RegisterConsoleCommand(Name, Help, Command, Flags);
		});
}

IConsoleCommand* FPGXConsoleCommandRegistry::RegisterCommandWithArgs(
	const TCHAR* Name,
	const TCHAR* Help,
	const FConsoleCommandWithArgsDelegate& Command,
	uint32 Flags)
{
	return FPGXConsoleCommandRegistryPrivate::RegisterWithRefCount(
		RegisteredEntries,
		Name,
		TEXT("RegisterCommandWithArgs"),
		[Name, Help, &Command, Flags](IConsoleManager& Manager)
		{
			return Manager.RegisterConsoleCommand(Name, Help, Command, Flags);
		});
}

IConsoleCommand* FPGXConsoleCommandRegistry::RegisterCommandWithWorldAndArgs(
	const TCHAR* Name,
	const TCHAR* Help,
	const FConsoleCommandWithWorldAndArgsDelegate& Command,
	uint32 Flags)
{
	return FPGXConsoleCommandRegistryPrivate::RegisterWithRefCount(
		RegisteredEntries,
		Name,
		TEXT("RegisterCommandWithWorldAndArgs"),
		[Name, Help, &Command, Flags](IConsoleManager& Manager)
		{
			return Manager.RegisterConsoleCommand(Name, Help, Command, Flags);
		});
}

void FPGXConsoleCommandRegistry::Unregister(IConsoleCommand* Command)
{
	if (!Command)
	{
		return;
	}

	FScopeLock Guard(&FPGXConsoleCommandRegistryPrivate::GetRegistryLock());
	const int32 Index = RegisteredEntries.IndexOfByPredicate(
		[Command](const FRegisteredEntry& Entry)
		{
			return Entry.Command == Command;
		});

	if (Index == INDEX_NONE)
	{
		return;
	}

	const FRegisteredEntry Removed = RegisteredEntries[Index];
	RegisteredEntries.RemoveAtSwap(Index);
	FPGXConsoleCommandRegistryPrivate::ReleaseSharedCommand(Removed.CommandKey, Removed.OriginalName);
}

void FPGXConsoleCommandRegistry::UnregisterAll()
{
	FScopeLock Guard(&FPGXConsoleCommandRegistryPrivate::GetRegistryLock());
	if (RegisteredEntries.IsEmpty())
	{
		return;
	}

	TArray<FRegisteredEntry> LocalEntries = MoveTemp(RegisteredEntries);
	RegisteredEntries.Reset();

	for (const FRegisteredEntry& Entry : LocalEntries)
	{
		FPGXConsoleCommandRegistryPrivate::ReleaseSharedCommand(Entry.CommandKey, Entry.OriginalName);
	}
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Render/FDocWatcher.h"
#include "PGXDocsModule.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocSystem.h"
#include "DirectoryWatcherModule.h"
#include "IDirectoryWatcher.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

namespace
{
	bool IsRelevantDocFileChange(const FFileChangeData& Change)
	{
		if (Change.Filename.IsEmpty())
		{
			return false;
		}
		if (Change.Filename.EndsWith(TEXT(".md"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		const FString CleanName = FPaths::GetCleanFilename(Change.Filename);
		return CleanName.Equals(TEXT("module.manifest.json"), ESearchCase::IgnoreCase);
	}
}

FDocWatcher::FDocWatcher()
	: State(MakeShared<FSharedState, ESPMode::ThreadSafe>())
{
}

FDocWatcher::~FDocWatcher()
{
	Stop();
}

bool FDocWatcher::IsActive() const
{
	FScopeLock Lock(&State->Mutex);
	return State->bIsActive;
}

void FDocWatcher::Start(const TArray<FString>& Directories)
{
	Stop();

	FDirectoryWatcherModule* DirWatcherModule = FModuleManager::LoadModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
	IDirectoryWatcher* DirWatcher = DirWatcherModule ? DirWatcherModule->Get() : nullptr;

	if (!DirWatcher)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: DirectoryWatcher not available"));
		return;
	}

	{
		FScopeLock Lock(&State->Mutex);
		State->bIsActive = true;
	}

	TWeakPtr<FSharedState, ESPMode::ThreadSafe> WeakState = State;

	for (const FString& RawDir : Directories)
	{
		FString Dir = FPaths::ConvertRelativePathToFull(RawDir);
		FPaths::NormalizeDirectoryName(Dir);
		if (Dir.IsEmpty() || !FPaths::DirectoryExists(Dir))
		{
			continue;
		}

		// EN: Avoid duplicate watch on identical directory / ES: Evitar watch duplicado sobre el mismo directorio
		const bool bAlreadyWatched = RegisteredWatches.ContainsByPredicate([&Dir](const TPair<FString, FDelegateHandle>& Entry)
		{
			return Entry.Key == Dir;
		});
		if (bAlreadyWatched)
		{
			continue;
		}

		FDelegateHandle Handle;
		const bool bRegistered = DirWatcher->RegisterDirectoryChangedCallback_Handle(
			Dir,
			IDirectoryWatcher::FDirectoryChanged::CreateLambda([WeakState](const TArray<FFileChangeData>& FileChanges)
			{
				if (TSharedPtr<FSharedState, ESPMode::ThreadSafe> Pinned = WeakState.Pin())
				{
					TArray<FString> Accepted;
					for (const FFileChangeData& Change : FileChanges)
					{
						if (IsRelevantDocFileChange(Change))
						{
							Accepted.AddUnique(Change.Filename);
						}
					}
					if (Accepted.Num() > 0)
					{
						{
							FScopeLock Lock(&Pinned->Mutex);
							if (!Pinned->bIsActive)
							{
								return;
							}
							for (const FString& File : Accepted)
							{
								Pinned->PendingChanges.AddUnique(File);
							}
						}

						if (IsInGameThread())
						{
							ScheduleDebounceOnGameThread(Pinned.ToSharedRef());
						}
						else
						{
							TWeakPtr<FSharedState, ESPMode::ThreadSafe> InnerWeak = Pinned;
							AsyncTask(ENamedThreads::GameThread, [InnerWeak]()
							{
								if (TSharedPtr<FSharedState, ESPMode::ThreadSafe> InnerPinned = InnerWeak.Pin())
								{
									ScheduleDebounceOnGameThread(InnerPinned.ToSharedRef());
								}
							});
						}
					}
				}
			}),
			Handle,
			IDirectoryWatcher::WatchOptions::IncludeDirectoryChanges
		);

		if (bRegistered && Handle.IsValid())
		{
			RegisteredWatches.Emplace(Dir, Handle);
		}
		else
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Failed to register directory watcher for: %s"), *Dir);
		}
	}

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Watcher started for %d directories"), RegisteredWatches.Num());
}

void FDocWatcher::Stop()
{
	{
		FScopeLock Lock(&State->Mutex);
		if (!State->bIsActive && RegisteredWatches.IsEmpty() && !State->DebounceTickerHandle.IsValid())
		{
			return;
		}
		State->bIsActive = false;
		State->PendingChanges.Empty();
	}

	FDirectoryWatcherModule* DirWatcherModule = FModuleManager::GetModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
	IDirectoryWatcher* DirWatcher = DirWatcherModule ? DirWatcherModule->Get() : nullptr;

	if (DirWatcher)
	{
		for (const TPair<FString, FDelegateHandle>& Watch : RegisteredWatches)
		{
			if (Watch.Value.IsValid())
			{
				DirWatcher->UnregisterDirectoryChangedCallback_Handle(Watch.Key, Watch.Value);
			}
		}
	}
	RegisteredWatches.Empty();

	if (State->DebounceTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(State->DebounceTickerHandle);
		State->DebounceTickerHandle.Reset();
	}

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Watcher stopped"));
}

void FDocWatcher::HandleDirectoryChanged(const TArray<FFileChangeData>& FileChanges)
{
	bool bHasPending = false;
	{
		FScopeLock Lock(&State->Mutex);
		if (!State->bIsActive)
		{
			return;
		}
		for (const FFileChangeData& Change : FileChanges)
		{
			if (IsRelevantDocFileChange(Change))
			{
				State->PendingChanges.AddUnique(Change.Filename);
			}
		}
		bHasPending = State->PendingChanges.Num() > 0;
	}

	if (bHasPending)
	{
		if (IsInGameThread())
		{
			ScheduleDebounceOnGameThread(State);
		}
		else
		{
			TWeakPtr<FSharedState, ESPMode::ThreadSafe> WeakState = State;
			AsyncTask(ENamedThreads::GameThread, [WeakState]()
			{
				if (TSharedPtr<FSharedState, ESPMode::ThreadSafe> Pinned = WeakState.Pin())
				{
					ScheduleDebounceOnGameThread(Pinned.ToSharedRef());
				}
			});
		}
	}
}

void FDocWatcher::ScheduleDebounceOnGameThread(const TSharedRef<FSharedState, ESPMode::ThreadSafe>& StateRef)
{
	check(IsInGameThread());

	{
		FScopeLock Lock(&StateRef->Mutex);
		if (!StateRef->bIsActive || StateRef->PendingChanges.Num() == 0)
		{
			return;
		}
	}

	if (StateRef->DebounceTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(StateRef->DebounceTickerHandle);
		StateRef->DebounceTickerHandle.Reset();
	}

	TWeakPtr<FSharedState, ESPMode::ThreadSafe> WeakState = StateRef;
	StateRef->DebounceTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakState](float /*DeltaTime*/) -> bool
		{
			if (TSharedPtr<FSharedState, ESPMode::ThreadSafe> Pinned = WeakState.Pin())
			{
				Pinned->DebounceTickerHandle.Reset();
				ProcessPendingChanges(Pinned.ToSharedRef());
			}
			return false;
		}),
		0.3f
	);
}

void FDocWatcher::ProcessPendingChanges(const TSharedRef<FSharedState, ESPMode::ThreadSafe>& StateRef)
{
	TArray<FString> ChangesToProcess;
	{
		FScopeLock Lock(&StateRef->Mutex);
		if (!StateRef->bIsActive || StateRef->PendingChanges.Num() == 0)
		{
			return;
		}
		ChangesToProcess = MoveTemp(StateRef->PendingChanges);
		StateRef->PendingChanges.Empty();
	}

	PGX_LOG_VERBOSE(LogPGXDocs, TEXT("PGXDocs: Watcher processing %d changed files"), ChangesToProcess.Num());

	if (FModuleManager::Get().IsModuleLoaded(TEXT("PGXDocs")) && FDocSystem::Get().IsInitialized())
	{
		FDocSystem::Get().OnFilesChanged(ChangesToProcess);
	}
}

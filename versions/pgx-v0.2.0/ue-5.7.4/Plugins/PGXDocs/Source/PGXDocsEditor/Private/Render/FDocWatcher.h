// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "IDirectoryWatcher.h"
#include "Containers/Ticker.h"
#include "HAL/CriticalSection.h"

/**
 * EN: Watches documentation directories for file changes.
 *     Uses FDirectoryWatcher with debounce (300ms) and thread-safe state.
 *     Notifies FDocSystem when .md files or module.manifest.json change.
 *
 * ES: Observa directorios de documentacion para cambios de archivos.
 *     Usa FDirectoryWatcher con debounce (300ms) y estado thread-safe.
 *     Notifica a FDocSystem cuando cambian archivos .md o module.manifest.json.
 */
class FDocWatcher
{
public:
	FDocWatcher();
	~FDocWatcher();

	/** EN: Start watching the given directories / ES: Empezar a observar los directorios dados */
	void Start(const TArray<FString>& Directories);

	/** EN: Stop watching all directories / ES: Dejar de observar todos los directorios */
	void Stop();

	/** EN: Whether the watcher is active / ES: Si el watcher esta activo */
	bool IsActive() const;

	/** EN: Number of directory handles currently registered / ES: Numero de handles registrados actualmente */
	int32 GetWatchedDirectoryCount() const { return RegisteredWatches.Num(); }

	/** EN: Enqueue directory change events (thread-safe; also usable by tests) / ES: Encolar eventos de cambio */
	void HandleDirectoryChanged(const TArray<FFileChangeData>& FileChanges);

private:
	struct FSharedState
	{
		FCriticalSection Mutex;
		TArray<FString> PendingChanges;
		FTSTicker::FDelegateHandle DebounceTickerHandle;
		bool bIsActive = false;
	};

	static void ScheduleDebounceOnGameThread(const TSharedRef<FSharedState, ESPMode::ThreadSafe>& StateRef);
	static void ProcessPendingChanges(const TSharedRef<FSharedState, ESPMode::ThreadSafe>& StateRef);

	/** EN: Shared thread-safe state captured weakly by async/ticker callbacks / ES: Estado thread-safe compartido capturado via TWeakPtr */
	TSharedRef<FSharedState, ESPMode::ThreadSafe> State;

	/** EN: Exact (Directory, Handle) pairs registered with IDirectoryWatcher / ES: Pares exactos (Directorio, Handle) registrados */
	TArray<TPair<FString, FDelegateHandle>> RegisteredWatches;
};

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXVersionControlTypes.h"
#include "HAL/CriticalSection.h"

/**
 * EN: Persistent storage for PGX changelists. Serializes to JSON at
 *     {ProjectDir}/Saved/PGX/changelists.json with atomic write (tmp+rename).
 *     Thread-safe via FCriticalSection (expected game-thread only, guard is defensive).
 *
 * ES: Almacenamiento persistente para changelists PGX. Serializa a JSON en
 *     {ProjectDir}/Saved/PGX/changelists.json con escritura atomica (tmp+rename).
 *     Thread-safe via FCriticalSection (se espera solo game-thread, guard es defensivo).
 */
class FPGXChangelistStore
{
public:
	FPGXChangelistStore();
	explicit FPGXChangelistStore(const FString& InSavePathOverride);

	/** EN: Load changelists from disk. Creates default CL if file doesn't exist. / ES: Cargar changelists de disco. */
	void Load();

	/** EN: Save changelists to disk with atomic write. / ES: Guardar changelists a disco con escritura atomica. */
	void Save();
	void SaveIfDirty();
	FPGXVersionControlOperationResult SaveWithResult();

	// ─── CRUD ───

	const TArray<FPGXChangelist>& GetChangelists() const { return Changelists; }
	TArray<FPGXChangelist> GetChangelistsSnapshot() const;
	bool TryGetChangelist(const FGuid& InGuid, FPGXChangelist& OutChangelist) const;
	const FPGXChangelist* FindChangelist(const FGuid& InGuid) const;
	FPGXChangelist* FindChangelistMutable(const FGuid& InGuid);

	/** EN: Create a new changelist. Returns its Guid. / ES: Crear una nueva changelist. Retorna su Guid. */
	FGuid CreateChangelist(const FString& InName, const FString& InDescription);

	/** EN: Delete a changelist (moves files to Default). Returns false if it's the default CL. / ES: Borrar changelist. */
	bool DeleteChangelist(const FGuid& InGuid);

	/** EN: Rename a changelist. / ES: Renombrar una changelist. */
	bool RenameChangelist(const FGuid& InGuid, const FString& InNewName);

	/** EN: Update changelist draft commit description. / ES: Actualizar descripcion borrador de changelist. */
	bool SetChangelistDescription(const FGuid& InGuid, const FString& InDescription);

	/** EN: Move a file to a target changelist. Removes from current CL if present. / ES: Mover archivo a CL objetivo. */
	bool MoveFileToChangelist(const FString& InFilePath, const FGuid& InTargetGuid);

	/** EN: Remove a file from all changelists (e.g. reverted/committed). / ES: Quitar archivo de todas las changelists. */
	bool RemoveFileFromChangelists(const FString& InFilePath);

	/** EN: Add newly modified/checked-out provider files to Default CL without moving existing assignments.
	 *  ES: Agregar archivos modificados/checked-out al CL por defecto sin mover asignaciones existentes. */
	bool SyncPendingFiles(const TArray<FString>& InProviderPendingFiles);

	/** EN: Get the default changelist Guid. / ES: Obtener el Guid de la changelist por defecto. */
	FGuid GetDefaultChangelistGuid() const;

	FPGXVersionControlOperationResult GetLastOperationResult() const;
	bool IsDirty() const { return bDirty; }

	/** EN: Broadcast when changelists change / ES: Broadcast cuando changelists cambian */
	FOnPGXChangelistsChanged OnChangelistsChanged;

private:
	FString GetSavePath() const;
	bool ValidateAndResolveSavePath(const FString& RawPath, FString& OutGuardedPath, FString& OutError) const;
	bool TryLoadFromPath(const FString& FilePath, bool bBackupOnFailure, EPGXVersionControlOperationStatus& OutFailureStatus, FString& OutFailureMsg);
	void EnsureDefaultChangelist();
	void SetLastOperationResult(EPGXVersionControlOperationStatus InStatus, const FString& InMessage, const FString& InContextPath = FString());

	TArray<FPGXChangelist> Changelists;
	FString SavePathOverride;
	FPGXVersionControlOperationResult LastOperationResult;
	bool bDirty = false;
	mutable FCriticalSection CriticalSection;

	static constexpr int32 JsonVersion = 1;
};

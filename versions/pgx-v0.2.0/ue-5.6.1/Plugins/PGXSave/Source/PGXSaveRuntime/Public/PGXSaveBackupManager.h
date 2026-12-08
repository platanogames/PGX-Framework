// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXSaveTypes.h"

class UPGXSaveProvider;

/**
 * EN: Static utility for save file backup management and transaction logging.
 *     Before each save overwrite, the system stages and rotates paired body + checksum backups.
 *     Maintains a thread-safe transaction log (.ini) recording save operations for auditing.
 *     If a save file is corrupted, restores from the newest checksum-verified backup generation.
 *
 *     Backup naming: {OriginalPath}.bak.1 + {OriginalPath}.bak.1.checksum, etc. (newest = .bak.1)
 *     Transaction log: _Transactions.ini in the context root directory.
 *
 * ES: Utilidad estatica para gestion de backups de archivos de guardado y transaction logging.
 *     Antes de sobreescribir un guardado, rota pares coherentes cuerpo + checksum.
 *     Mantiene un log de transacciones (.ini) thread-safe para auditoria.
 */
struct PGXSAVERUNTIME_API FPGXSaveBackupManager
{
	// ========================================================================
	// EN: Backup operations
	// ES: Operaciones de backup
	// ========================================================================

	/**
	 * EN: Snapshot the currently persisted body and checksum sidecar before overwriting.
	 *     Does not rotate or touch existing .bak.N backups until CommitStagedBackup runs.
	 * ES: Captura cuerpo y sidecar checksum actuales antes de sobreescribir, sin alterar .bak existentes.
	 */
	static bool StageBackupSnapshot(
		UPGXSaveProvider* Provider,
		const FString& FilePath,
		TArray<uint8>& OutOldBody,
		TArray<uint8>& OutOldChecksum,
		bool& OutHasBody,
		bool& OutHasChecksum);

	/**
	 * EN: Commit a previously staged snapshot into .bak.1 (+ .checksum) AFTER new write+checksum succeeded.
	 * ES: Confirma el snapshot en .bak.1 (+ .checksum) DESPUES de que la nueva escritura+checksum haya tenido exito.
	 */
	static bool CommitStagedBackup(
		UPGXSaveProvider* Provider,
		const FString& FilePath,
		int32 MaxBackups,
		const TArray<uint8>& OldBody,
		const TArray<uint8>& OldChecksum,
		bool bHasChecksum);

	/**
	 * EN: Create a backup of the specified file and paired checksum by rotating existing backups.
	 * ES: Crear un backup del archivo especificado y su checksum rotando los backups existentes.
	 */
	static bool CreateBackup(const FString& FilePath, int32 MaxBackups, UPGXSaveProvider* Provider = nullptr);

	/**
	 * EN: Restore the newest valid (checksum-verified when required) backup copy + sidecar to FilePath.
	 * ES: Restaurar la copia de backup valida mas reciente (+ sidecar) a FilePath.
	 */
	static bool RestoreFromBackup(const FString& FilePath, UPGXSaveProvider* Provider = nullptr, bool bRequireValidChecksum = true);

	/**
	 * EN: Get all backup file paths for a given file, ordered newest first.
	 * ES: Obtener todos los paths de backup para un archivo dado, ordenados del mas nuevo al mas viejo.
	 */
	static TArray<FString> GetBackupFiles(const FString& FilePath, const UPGXSaveProvider* Provider = nullptr);

	/**
	 * EN: Delete all backup body and checksum files for a given file path.
	 * ES: Eliminar todos los archivos de backup y sus sidecars para un path dado.
	 */
	static void CleanupAllBackups(const FString& FilePath, UPGXSaveProvider* Provider = nullptr);

	// ========================================================================
	// EN: Transaction log
	// ES: Transaction log
	// ========================================================================

	/**
	 * EN: Append a transaction entry to the .ini transaction log.
	 *     Entries are stored as numbered keys in [PGXSave.TransactionLog].
	 *     Format: SlotName|ISO8601|Checksum|Operation|Result|FilePath
	 *
	 * ES: Agregar una entrada de transaccion al transaction log .ini.
	 *     Las entradas se almacenan como keys numeradas en [PGXSave.TransactionLog].
	 *     Formato: SlotName|ISO8601|Checksum|Operation|Result|FilePath
	 *
	 * @param TransactionLogPath  EN: Full path to the _Transactions.ini file / ES: Path completo al archivo _Transactions.ini
	 * @param Entry               EN: Transaction entry data / ES: Datos de la entrada de transaccion
	 */
	static void LogTransaction(const FString& TransactionLogPath, const FPGXBackupEntry& Entry);

	/**
	 * EN: Read transaction history from the .ini log file.
	 * ES: Leer historial de transacciones desde el archivo .ini de log.
	 *
	 * @param TransactionLogPath  EN: Full path to the _Transactions.ini file / ES: Path completo al archivo _Transactions.ini
	 * @param MaxEntries          EN: Maximum entries to return (0 = all) / ES: Maximo de entradas a retornar (0 = todas)
	 * @return                    EN: Array of entries, newest first / ES: Array de entradas, mas nueva primero
	 */
	static TArray<FPGXBackupEntry> GetTransactionHistory(const FString& TransactionLogPath, int32 MaxEntries = 50);

	/**
	 * EN: Resolve the transaction log path for a given context directory.
	 * ES: Resolver el path del transaction log para un directorio de contexto dado.
	 */
	static FString ResolveTransactionLogPath(const FString& ContextDirectoryPath);

private:
	FPGXSaveBackupManager() = delete;

	/** EN: Get backup path for a specific index / ES: Obtener path de backup para un indice especifico */
	static FString GetBackupPath(const FString& OriginalPath, int32 BackupIndex);

	/** EN: Convert operation enum to string / ES: Convertir enum de operacion a string */
	static FString OperationToString(EPGXSaveOperation Operation);

	/** EN: Convert string back to operation enum / ES: Convertir string de vuelta a enum de operacion */
	static EPGXSaveOperation StringToOperation(const FString& Str);

	/** EN: Convert result enum to string / ES: Convertir enum de resultado a string */
	static FString ResultToString(EPGXSaveResult Result);

	/** EN: Convert string back to result enum / ES: Convertir string de vuelta a enum de resultado */
	static EPGXSaveResult StringToResult(const FString& Str);
};

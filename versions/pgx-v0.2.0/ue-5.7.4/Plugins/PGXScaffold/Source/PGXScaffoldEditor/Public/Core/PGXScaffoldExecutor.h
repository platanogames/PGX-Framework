// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Core/PGXScaffoldTypes.h"

/**
 * EN: Transactional scaffold executor. Executes a build plan step-by-step
 *     within an FScopedTransaction for Ctrl+Z rollback.
 *
 * ES: Ejecutor transaccional de scaffold. Ejecuta un plan paso a paso
 *     dentro de un FScopedTransaction para rollback con Ctrl+Z.
 */
class PGXSCAFFOLDEDITOR_API FPGXScaffoldExecutor
{
public:
	/**
	 * EN: Execute the build plan. Returns execution result with detailed log.
	 *     Optional ContentRootOverride confines folder/package paths to a specific root directory.
	 * ES: Ejecutar el plan de build. Retorna resultado con log detallado.
	 */
	FPGXScaffoldExecutionResult Execute(
		FPGXScaffoldBuildPlan& Plan,
		const FPGXScaffoldProgressDelegate& ProgressCallback = FPGXScaffoldProgressDelegate(),
		const FString& ContentRootOverride = FString());

private:
	struct FExecutionTrackState
	{
		FString ContentRoot;
		FString WriteAuthorizationRoot;
		TArray<FString> CreatedFolders;
		TArray<FString> CreatedAssetDiskPaths;
		TArray<FString> CreatedLongPackageNames;
		TArray<TWeakObjectPtr<UObject>> CreatedObjects;
	};

	enum class EStepOutcome : uint8
	{
		Completed,
		Skipped,
		Failed
	};

	/** EN: Execute a single step / ES: Ejecutar un paso individual */
	EStepOutcome ExecuteStep(
		FPGXScaffoldPlanStep& Step,
		TArray<FPGXScaffoldLogEntry>& LogEntries,
		FExecutionTrackState& TrackState);

	EStepOutcome ExecuteCreateFolder(
		FPGXScaffoldPlanStep& Step,
		const FString& NormalizedAbsPath,
		FExecutionTrackState& TrackState);

	EStepOutcome ExecuteCreateDataAsset(
		FPGXScaffoldPlanStep& Step,
		const FString& PackageFolder,
		const FString& AssetName,
		const FString& LongPackageName,
		const FString& DiskPath,
		FExecutionTrackState& TrackState);

	EStepOutcome ExecuteCreateBlueprint(
		FPGXScaffoldPlanStep& Step,
		const FString& PackageFolder,
		const FString& AssetName,
		const FString& LongPackageName,
		const FString& DiskPath,
		FExecutionTrackState& TrackState);

	/** EN: Mark file for source control add (best-effort, silent) / ES: Marcar archivo para add en source control (best-effort, silencioso) */
	void MarkForSourceControl(const FString& FilePath);

	/** EN: Roll back newly created assets and empty folders on failure / ES: Revertir assets y carpetas vacias recien creadas en fallo */
	void RollbackCreated(class FScopedTransaction& Transaction, FExecutionTrackState& TrackState);
};

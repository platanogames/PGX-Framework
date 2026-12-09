// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "EditorSubsystem.h"
#include "PGXVersionControlTypes.h"
#include "PGXSourceControlSubsystem.generated.h"

class FPGXChangelistStore;
class FPGXCommitValidator;
class FPGXCommitTagger;
class ISourceControlProvider;
struct FPGXSourceControlHooksState;
struct IConsoleCommand;
enum class EDataValidationResult : uint8;

/**
 * EN: Central PGX Version Control overlay subsystem (UEditorSubsystem).
 *     Runs on top of UE's active Source Control provider (typically Git).
 *     Provides: changelists, auto-tagging, commit templates, pre-commit validation.
 *     Does NOT replace or wrap the provider — uses hooks and monitoring.
 *
 * ES: Subsistema overlay central de PGX Version Control (UEditorSubsystem).
 *     Corre encima del provider de Source Control activo de UE (tipicamente Git).
 *     Provee: changelists, auto-tagging, templates de commit, validacion pre-commit.
 *     NO reemplaza ni wrappea el provider — usa hooks y monitoreo.
 */
UCLASS()
class PGXVERSIONCONTROLEDITOR_API UPGXSourceControlSubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

public:
	UPGXSourceControlSubsystem();
	UPGXSourceControlSubsystem(FVTableHelper& Helper);
	~UPGXSourceControlSubsystem() override;

	//~ Begin USubsystem Interface
	bool ShouldCreateSubsystem(UObject* Outer) const override;
	void Initialize(FSubsystemCollectionBase& Collection) override;
	void Deinitialize() override;
	//~ End USubsystem Interface

	// ─── Provider Status ───

	/** EN: Parse branch name from provider status text (handles detached HEAD) / ES: Parsear nombre de branch desde texto de estado */
	static FString ExtractBranchNameFromStatusText(const FString& InStatusStr);

	/** EN: Is the active provider Git? / ES: El provider activo es Git? */
	bool IsGitProviderActive() const;

	/** EN: Get active provider display name / ES: Obtener nombre del provider activo */
	FString GetProviderName() const;

	/** EN: Get current branch (queried from provider status or parsed from status text) / ES: Obtener branch actual */
	FString GetCurrentBranch() const;

	/** EN: Is the provider enabled and available? / ES: El provider esta habilitado y disponible? */
	bool IsProviderConnected() const;

	/** EN: Sync modified/checked-out provider files into the Default changelist / ES: Sincronizar archivos pendientes del provider */
	void SyncPendingFilesFromProvider();

	// ─── Changelists ───

	const TArray<FPGXChangelist>& GetChangelists() const;
	TArray<FPGXChangelist> GetChangelistsSnapshot() const;
	const FPGXChangelist* FindChangelist(const FGuid& InGuid) const;
	FGuid CreateChangelist(const FString& InName, const FString& InDescription);
	bool DeleteChangelist(const FGuid& InGuid);
	bool RenameChangelist(const FGuid& InGuid, const FString& InNewName);
	bool SetChangelistDescription(const FGuid& InGuid, const FString& InDescription);
	bool MoveFileToChangelist(const FString& InFilePath, const FGuid& InTargetGuid);
	bool RemoveFileFromChangelists(const FString& InFilePath);
	FPGXVersionControlOperationResult GetLastOperationResult() const;

	/** EN: Get changelists-changed delegate owned by subsystem / ES: Obtener delegate de changelists-changed propiedad del subsistema */
	FOnPGXChangelistsChanged& GetOnChangelistsChanged();

	// ─── Workflow ───

	/** EN: Run all enabled validation rules on pending files / ES: Ejecutar reglas de validacion */
	TArray<FPGXValidationIssue> ValidatePending() const;

	/** EN: Evaluate pre-submit validation rules according to UPGXVersionControlSettings::ValidationMode
	 *  ES: Evaluar reglas de validacion pre-submit segun UPGXVersionControlSettings::ValidationMode */
	bool EvaluatePreSubmitValidation(
		const TArray<FString>& InFilePaths,
		EDataValidationResult& OutResult,
		TArray<FText>& OutErrors,
		TArray<FText>& OutWarnings) const;

	/** EN: Detect PGX systems across all pending files (respects bEnableAutoTagging) / ES: Detectar sistemas PGX globales */
	TArray<FString> GetAutoDetectedSystemTags() const;

	/** EN: Detect PGX systems for a specific changelist (respects bEnableAutoTagging) / ES: Detectar sistemas PGX de una changelist */
	TArray<FString> GetAutoDetectedSystemTagsForChangelist(const FGuid& InChangelistGuid) const;

	/** EN: Generate commit template for a changelist (empty if invalid GUID) / ES: Generar template de commit para una changelist */
	FString GetCommitTemplate(const FGuid& InChangelistGuid) const;

	/** EN: Get pending file count across all changelists / ES: Obtener conteo de archivos pendientes */
	int32 GetPendingFileCount() const;

private:
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();

	void BindSourceControlHooks();
	void UnbindSourceControlHooks();
	void BindProviderStateChangedHook(ISourceControlProvider& Provider);
	void UnbindProviderStateChangedHook();

	void OnModulesChanged(FName ModuleName, EModuleChangeReason Reason);
	void OnProviderChanged(ISourceControlProvider& OldProvider, ISourceControlProvider& NewProvider);
	void OnSourceControlStateChanged();
	void HandleStoreChangelistsChanged();

	/** EN: Collect file paths from all changelists / ES: Recolectar rutas de todas las changelists */
	TArray<FString> CollectAllFilePaths() const;

	// ─── Owned components ───
	TUniquePtr<FPGXChangelistStore> ChangelistStore;
	TUniquePtr<FPGXCommitValidator> CommitValidator;
	TUniquePtr<FPGXCommitTagger> CommitTagger;
	TUniquePtr<FPGXSourceControlHooksState> HooksState;

	/** EN: Owned broadcast delegate so listeners never dangle across store resets / ES: Delegate propiedad del subsistema */
	FOnPGXChangelistsChanged OnChangelistsChangedDelegate;

	// ─── S1: Delegate handles ───
	FDelegateHandle ModulesChangedHandle;
	FDelegateHandle StoreChangelistsChangedHandle;
	FDelegateHandle ProviderChangedHandle;
	FDelegateHandle StateChangedHandle;

	// ─── Console commands ───
	TArray<struct IConsoleCommand*> ConsoleCommands;
};

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXSourceControlSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXChangelistStore.h"
#include "PGXCommitValidator.h"
#include "PGXCommitTagger.h"
#include "PGXVersionControlEditor.h"
#include "PGXVersionControlSettings.h"

#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "ISourceControlState.h"
#include "ISourceControlChangelistState.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectHash.h"

#define LOCTEXT_NAMESPACE "PGXSourceControlSubsystem"

struct FPGXSourceControlHooksState
{
	bool bPreSubmitValidationRegistered = false;
	FSourceControlPreSubmitDataValidationDelegate PreviousPreSubmitValidationDelegate;
};

namespace
{
	FString ExtractTokenUntilDelimiter(const FString& Input)
	{
		FString Trimmed = Input.TrimStartAndEnd();
		if (Trimmed.IsEmpty())
		{
			return FString();
		}

		// Strip optional leading quote
		if (Trimmed.StartsWith(TEXT("'")) || Trimmed.StartsWith(TEXT("\"")) || Trimmed.StartsWith(TEXT("`")))
		{
			Trimmed.RightChopInline(1);
		}

		int32 EndIdx = Trimmed.Len();
		const TCHAR Delimiters[] = {
			TCHAR('\r'), TCHAR('\n'), TCHAR(','), TCHAR(')'), TCHAR('('),
			TCHAR('['), TCHAR(']'), TCHAR(' '), TCHAR('\t'), TCHAR('\''), TCHAR('"'), TCHAR('`')
		};
		for (const TCHAR Delimiter : Delimiters)
		{
			int32 CandidateIdx = INDEX_NONE;
			if (Trimmed.FindChar(Delimiter, CandidateIdx))
			{
				EndIdx = FMath::Min(EndIdx, CandidateIdx);
			}
		}

		return Trimmed.Left(EndIdx).TrimStartAndEnd();
	}
}

FString UPGXSourceControlSubsystem::ExtractBranchNameFromStatusText(const FString& InStatusStr)
{
	if (InStatusStr.IsEmpty())
	{
		return TEXT("Unknown");
	}

	// EN: Check detached HEAD formats before standard branch markers
	// ES: Verificar formatos de detached HEAD antes de marcadores de branch estandar
	static const TArray<FString> DetachedMarkers = {
		TEXT("HEAD detached at "),
		TEXT("HEAD detached from "),
		TEXT("detached at "),
		TEXT("detached from ")
	};
	for (const FString& Marker : DetachedMarkers)
	{
		const int32 Idx = InStatusStr.Find(Marker, ESearchCase::IgnoreCase);
		if (Idx != INDEX_NONE)
		{
			const FString RefToken = ExtractTokenUntilDelimiter(InStatusStr.Mid(Idx + Marker.Len()));
			return RefToken.IsEmpty()
				? TEXT("Detached HEAD")
				: FString::Printf(TEXT("Detached (%s)"), *RefToken);
		}
	}

	if (InStatusStr.Contains(TEXT("(no branch)"), ESearchCase::IgnoreCase)
		|| InStatusStr.Contains(TEXT("Not currently on any branch"), ESearchCase::IgnoreCase))
	{
		return TEXT("Detached HEAD");
	}

	static const TArray<FString> BranchMarkers = {
		TEXT("Branch:"),
		TEXT("On branch "),
		TEXT("Rama:"),
		TEXT("En rama ")
	};

	for (const FString& Marker : BranchMarkers)
	{
		const int32 BranchIdx = InStatusStr.Find(Marker, ESearchCase::IgnoreCase);
		if (BranchIdx == INDEX_NONE)
		{
			continue;
		}

		const FString BranchPart = ExtractTokenUntilDelimiter(InStatusStr.Mid(BranchIdx + Marker.Len()));
		if (!BranchPart.IsEmpty())
		{
			return BranchPart;
		}
	}

	return TEXT("Unknown");
}

// ============================================================================
// EN: Constructor / Destructor (TUniquePtr requires explicit destructor in .cpp)
// ES: Constructor / Destructor (TUniquePtr requiere destructor explícito en .cpp)
// ============================================================================

UPGXSourceControlSubsystem::UPGXSourceControlSubsystem()
{
}

UPGXSourceControlSubsystem::UPGXSourceControlSubsystem(FVTableHelper& Helper)
	: Super(Helper)
{
}

UPGXSourceControlSubsystem::~UPGXSourceControlSubsystem()
{
}

// ============================================================================
// EN: Lifecycle / ES: Ciclo de vida
// ============================================================================

bool UPGXSourceControlSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// EN: Class Override Pattern — yield automatically if a concrete subclass exists
	// ES: Patron Class Override — ceder automaticamente si existe subclase concreta
	TArray<UClass*> DerivedClasses;
	GetDerivedClasses(GetClass(), DerivedClasses, true);
	for (const UClass* Subclass : DerivedClasses)
	{
		if (!Subclass || Subclass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
		{
			continue;
		}
		const FString ClassName = Subclass->GetName();
		if (ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_")))
		{
			continue;
		}
		if (const USubsystem* SubCDO = Cast<USubsystem>(Subclass->GetDefaultObject(false)))
		{
			if (SubCDO->ShouldCreateSubsystem(Outer))
			{
				return false;
			}
		}
	}

	return Super::ShouldCreateSubsystem(Outer);
}

void UPGXSourceControlSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	HooksState = MakeUnique<FPGXSourceControlHooksState>();

	ChangelistStore = MakeUnique<FPGXChangelistStore>();
	StoreChangelistsChangedHandle = ChangelistStore->OnChangelistsChanged.AddUObject(
		this, &UPGXSourceControlSubsystem::HandleStoreChangelistsChanged);
	ChangelistStore->Load();

	CommitValidator = MakeUnique<FPGXCommitValidator>();
	CommitTagger = MakeUnique<FPGXCommitTagger>();

	ModulesChangedHandle = FModuleManager::Get().OnModulesChanged().AddUObject(
		this, &UPGXSourceControlSubsystem::OnModulesChanged);
	BindSourceControlHooks();

	RegisterConsoleCommands();

	PGX_LOG_INFO(LogPGXVersionControl,
		TEXT("PGXSourceControlSubsystem: Initialized — Provider=%s, Changelists=%d"),
		*GetProviderName(), ChangelistStore->GetChangelists().Num());
}

void UPGXSourceControlSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();

	if (ModulesChangedHandle.IsValid())
	{
		FModuleManager::Get().OnModulesChanged().Remove(ModulesChangedHandle);
		ModulesChangedHandle.Reset();
	}

	UnbindSourceControlHooks();

	if (ChangelistStore.IsValid())
	{
		if (StoreChangelistsChangedHandle.IsValid())
		{
			ChangelistStore->OnChangelistsChanged.Remove(StoreChangelistsChangedHandle);
			StoreChangelistsChangedHandle.Reset();
		}

		// EN: Save only when dirty so corrupt loads or clean shutdowns never overwrite disk
		// ES: Guardar solo si hay cambios pendientes para no sobreescribir disco innecesariamente
		ChangelistStore->SaveIfDirty();
	}

	OnChangelistsChangedDelegate.Clear();

	ChangelistStore.Reset();
	CommitValidator.Reset();
	CommitTagger.Reset();
	HooksState.Reset();

	PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGXSourceControlSubsystem: Deinitialized"));

	Super::Deinitialize();
}

void UPGXSourceControlSubsystem::BindSourceControlHooks()
{
	ISourceControlModule* SCModule = FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl"))
		? &ISourceControlModule::Get()
		: nullptr;
	if (!SCModule)
	{
		return;
	}

	if (!ProviderChangedHandle.IsValid())
	{
		ProviderChangedHandle = SCModule->RegisterProviderChanged(
			FSourceControlProviderChanged::FDelegate::CreateUObject(this, &UPGXSourceControlSubsystem::OnProviderChanged));
	}

	BindProviderStateChangedHook(SCModule->GetProvider());

	if (HooksState.IsValid() && !HooksState->bPreSubmitValidationRegistered)
	{
		HooksState->PreviousPreSubmitValidationDelegate = SCModule->GetRegisteredPreSubmitDataValidation();
		HooksState->bPreSubmitValidationRegistered = true;

		TWeakObjectPtr<UPGXSourceControlSubsystem> WeakThis(this);
		SCModule->RegisterPreSubmitDataValidation(FSourceControlPreSubmitDataValidationDelegate::CreateLambda(
			[WeakThis](FSourceControlChangelistPtr InChangelist, EDataValidationResult& OutResult, TArray<FText>& OutErrors, TArray<FText>& OutWarnings)
			{
				UPGXSourceControlSubsystem* StrongThis = WeakThis.Get();
				if (!IsValid(StrongThis))
				{
					return;
				}

				if (StrongThis->HooksState.IsValid() && StrongThis->HooksState->PreviousPreSubmitValidationDelegate.IsBound())
				{
					StrongThis->HooksState->PreviousPreSubmitValidationDelegate.Execute(InChangelist, OutResult, OutErrors, OutWarnings);
				}

				TArray<FString> FilesToValidate;
				if (InChangelist.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl")))
				{
					FSourceControlChangelistStatePtr CLState = ISourceControlModule::Get().GetProvider().GetState(
						InChangelist.ToSharedRef(), EStateCacheUsage::Use);
					if (CLState.IsValid())
					{
						for (const FSourceControlStateRef& FileState : CLState->GetFilesStates())
						{
							FilesToValidate.Add(FileState->GetFilename());
						}
					}
				}

				if (FilesToValidate.IsEmpty())
				{
					FilesToValidate = StrongThis->CollectAllFilePaths();
				}

				StrongThis->EvaluatePreSubmitValidation(FilesToValidate, OutResult, OutErrors, OutWarnings);
			}));
	}

	SyncPendingFilesFromProvider();
}

void UPGXSourceControlSubsystem::UnbindSourceControlHooks()
{
	ISourceControlModule* SCModule = FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl"))
		? &ISourceControlModule::Get()
		: nullptr;

	UnbindProviderStateChangedHook();

	if (SCModule && ProviderChangedHandle.IsValid())
	{
		SCModule->UnregisterProviderChanged(ProviderChangedHandle);
		ProviderChangedHandle.Reset();
	}

	if (HooksState.IsValid() && HooksState->bPreSubmitValidationRegistered)
	{
		if (SCModule)
		{
			if (HooksState->PreviousPreSubmitValidationDelegate.IsBound())
			{
				SCModule->RegisterPreSubmitDataValidation(HooksState->PreviousPreSubmitValidationDelegate);
			}
			else
			{
				SCModule->UnregisterPreSubmitDataValidation();
			}
		}
		HooksState->PreviousPreSubmitValidationDelegate.Unbind();
		HooksState->bPreSubmitValidationRegistered = false;
	}
}

void UPGXSourceControlSubsystem::BindProviderStateChangedHook(ISourceControlProvider& Provider)
{
	UnbindProviderStateChangedHook();
	StateChangedHandle = Provider.RegisterSourceControlStateChanged_Handle(
		FSourceControlStateChanged::FDelegate::CreateUObject(this, &UPGXSourceControlSubsystem::OnSourceControlStateChanged));
}

void UPGXSourceControlSubsystem::UnbindProviderStateChangedHook()
{
	if (StateChangedHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl")))
	{
		ISourceControlModule::Get().GetProvider().UnregisterSourceControlStateChanged_Handle(StateChangedHandle);
	}
	StateChangedHandle.Reset();
}

void UPGXSourceControlSubsystem::OnModulesChanged(FName ModuleName, EModuleChangeReason Reason)
{
	if (ModuleName != FName(TEXT("SourceControl")))
	{
		return;
	}

	if (Reason == EModuleChangeReason::ModuleLoaded)
	{
		BindSourceControlHooks();
		OnChangelistsChangedDelegate.Broadcast();
	}
	else if (Reason == EModuleChangeReason::ModuleUnloaded)
	{
		ProviderChangedHandle.Reset();
		StateChangedHandle.Reset();
		if (HooksState.IsValid())
		{
			HooksState->PreviousPreSubmitValidationDelegate.Unbind();
			HooksState->bPreSubmitValidationRegistered = false;
		}
	}
}

// ============================================================================
// EN: Provider Status / ES: Estado del Provider
// ============================================================================

bool UPGXSourceControlSubsystem::IsGitProviderActive() const
{
	ISourceControlModule* SCModule = FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl")) ? &ISourceControlModule::Get() : nullptr;
	if (!SCModule)
	{
		return false;
	}

	ISourceControlProvider& Provider = SCModule->GetProvider();
	return Provider.GetName().ToString().Contains(TEXT("Git"));
}

FString UPGXSourceControlSubsystem::GetProviderName() const
{
	ISourceControlModule* SCModule = FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl")) ? &ISourceControlModule::Get() : nullptr;
	if (!SCModule)
	{
		return TEXT("None");
	}

	return SCModule->GetProvider().GetName().ToString();
}

FString UPGXSourceControlSubsystem::GetCurrentBranch() const
{
	ISourceControlModule* SCModule = FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl")) ? &ISourceControlModule::Get() : nullptr;
	if (!SCModule)
	{
		return TEXT("Unknown");
	}

	ISourceControlProvider& Provider = SCModule->GetProvider();
	const TMap<ISourceControlProvider::EStatus, FString> StatusMap = Provider.GetStatus();
	if (const FString* StructuredBranch = StatusMap.Find(ISourceControlProvider::EStatus::Branch))
	{
		const FString Trimmed = StructuredBranch->TrimStartAndEnd();
		if (!Trimmed.IsEmpty())
		{
			return Trimmed;
		}
	}

	const FText StatusText = Provider.GetStatusText();
	return ExtractBranchNameFromStatusText(StatusText.ToString());
}

bool UPGXSourceControlSubsystem::IsProviderConnected() const
{
	ISourceControlModule* SCModule = FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl")) ? &ISourceControlModule::Get() : nullptr;
	if (!SCModule)
	{
		return false;
	}

	const ISourceControlProvider& Provider = SCModule->GetProvider();
	return Provider.IsEnabled() && Provider.IsAvailable();
}

void UPGXSourceControlSubsystem::SyncPendingFilesFromProvider()
{
	if (!ChangelistStore.IsValid())
	{
		return;
	}

	ISourceControlModule* SCModule = FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl")) ? &ISourceControlModule::Get() : nullptr;
	if (!SCModule)
	{
		return;
	}

	ISourceControlProvider& Provider = SCModule->GetProvider();
	if (!Provider.IsEnabled())
	{
		return;
	}

	const TArray<FSourceControlStateRef> PendingStates = Provider.GetCachedStateByPredicate(
		[](const FSourceControlStateRef& State)
		{
			return State->IsCheckedOut() || State->IsAdded() || State->IsModified() || State->IsDeleted();
		});

	TArray<FString> PendingPaths;
	PendingPaths.Reserve(PendingStates.Num());
	for (const FSourceControlStateRef& State : PendingStates)
	{
		PendingPaths.Add(State->GetFilename());
	}

	if (ChangelistStore->SyncPendingFiles(PendingPaths))
	{
		ChangelistStore->SaveIfDirty();
	}
}

// ============================================================================
// EN: Changelists (delegates to store) / ES: Changelists (delega al store)
// ============================================================================

const TArray<FPGXChangelist>& UPGXSourceControlSubsystem::GetChangelists() const
{
	static const TArray<FPGXChangelist> Empty;
	return ChangelistStore.IsValid() ? ChangelistStore->GetChangelists() : Empty;
}

TArray<FPGXChangelist> UPGXSourceControlSubsystem::GetChangelistsSnapshot() const
{
	return ChangelistStore.IsValid() ? ChangelistStore->GetChangelistsSnapshot() : TArray<FPGXChangelist>();
}

const FPGXChangelist* UPGXSourceControlSubsystem::FindChangelist(const FGuid& InGuid) const
{
	return ChangelistStore.IsValid() ? ChangelistStore->FindChangelist(InGuid) : nullptr;
}

FGuid UPGXSourceControlSubsystem::CreateChangelist(const FString& InName, const FString& InDescription)
{
	if (!ChangelistStore.IsValid())
	{
		return FGuid();
	}

	const FGuid NewGuid = ChangelistStore->CreateChangelist(InName, InDescription);
	if (NewGuid.IsValid())
	{
		ChangelistStore->Save();
	}
	return NewGuid;
}

bool UPGXSourceControlSubsystem::DeleteChangelist(const FGuid& InGuid)
{
	if (!ChangelistStore.IsValid())
	{
		return false;
	}
	const bool bResult = ChangelistStore->DeleteChangelist(InGuid);
	if (bResult)
	{
		ChangelistStore->Save();
	}
	return bResult;
}

bool UPGXSourceControlSubsystem::RenameChangelist(const FGuid& InGuid, const FString& InNewName)
{
	if (!ChangelistStore.IsValid())
	{
		return false;
	}
	const bool bResult = ChangelistStore->RenameChangelist(InGuid, InNewName);
	if (bResult)
	{
		ChangelistStore->Save();
	}
	return bResult;
}

bool UPGXSourceControlSubsystem::SetChangelistDescription(const FGuid& InGuid, const FString& InDescription)
{
	if (!ChangelistStore.IsValid())
	{
		return false;
	}
	const bool bResult = ChangelistStore->SetChangelistDescription(InGuid, InDescription);
	if (bResult)
	{
		ChangelistStore->Save();
	}
	return bResult;
}

bool UPGXSourceControlSubsystem::MoveFileToChangelist(const FString& InFilePath, const FGuid& InTargetGuid)
{
	if (!ChangelistStore.IsValid())
	{
		return false;
	}
	const bool bResult = ChangelistStore->MoveFileToChangelist(InFilePath, InTargetGuid);
	if (bResult)
	{
		ChangelistStore->Save();
	}
	return bResult;
}

bool UPGXSourceControlSubsystem::RemoveFileFromChangelists(const FString& InFilePath)
{
	if (!ChangelistStore.IsValid())
	{
		return false;
	}
	const bool bResult = ChangelistStore->RemoveFileFromChangelists(InFilePath);
	if (bResult)
	{
		ChangelistStore->Save();
	}
	return bResult;
}

FPGXVersionControlOperationResult UPGXSourceControlSubsystem::GetLastOperationResult() const
{
	if (!ChangelistStore.IsValid())
	{
		FPGXVersionControlOperationResult Result;
		Result.Status = EPGXVersionControlOperationStatus::StoreUnavailable;
		Result.Message = TEXT("Changelist store unavailable");
		return Result;
	}
	return ChangelistStore->GetLastOperationResult();
}

FOnPGXChangelistsChanged& UPGXSourceControlSubsystem::GetOnChangelistsChanged()
{
	return OnChangelistsChangedDelegate;
}

// ============================================================================
// EN: Workflow / ES: Workflow
// ============================================================================

TArray<FPGXValidationIssue> UPGXSourceControlSubsystem::ValidatePending() const
{
	if (!CommitValidator.IsValid())
	{
		return {};
	}
	return CommitValidator->Validate(CollectAllFilePaths());
}

bool UPGXSourceControlSubsystem::EvaluatePreSubmitValidation(
	const TArray<FString>& InFilePaths,
	EDataValidationResult& OutResult,
	TArray<FText>& OutErrors,
	TArray<FText>& OutWarnings) const
{
	if (!CommitValidator.IsValid())
	{
		if (OutResult == EDataValidationResult::NotValidated)
		{
			OutResult = EDataValidationResult::Valid;
		}
		return true;
	}

	const UPGXVersionControlSettings* Settings = GetDefault<UPGXVersionControlSettings>();
	if (!Settings || !Settings->bEnablePreSubmitValidation)
	{
		if (OutResult == EDataValidationResult::NotValidated)
		{
			OutResult = EDataValidationResult::Valid;
		}
		return true;
	}

	const TArray<FPGXValidationIssue> Issues = CommitValidator->Validate(InFilePaths);
	bool bAllowSubmit = true;

	for (const FPGXValidationIssue& Issue : Issues)
	{
		const FString FormattedIssue = FString::Printf(
			TEXT("[%s] %s (%s:%d)"),
			*Issue.RuleId,
			*Issue.Message,
			*FPaths::GetCleanFilename(Issue.FilePath),
			Issue.LineNumber);

		if (Settings->ValidationMode == EPGXValidationMode::ErrorBlocks
			&& Issue.Severity == EPGXValidationSeverity::Error)
		{
			OutErrors.Add(FText::FromString(FormattedIssue));
			OutResult = EDataValidationResult::Invalid;
			bAllowSubmit = false;
		}
		else if (Settings->ValidationMode != EPGXValidationMode::InfoOnly
			&& (Issue.Severity == EPGXValidationSeverity::Error || Issue.Severity == EPGXValidationSeverity::Warning))
		{
			OutWarnings.Add(FText::FromString(FormattedIssue));
		}
		else
		{
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGX VC PreSubmit Info: %s"), *FormattedIssue);
		}
	}

	if (bAllowSubmit && OutResult == EDataValidationResult::NotValidated)
	{
		OutResult = EDataValidationResult::Valid;
	}
	return bAllowSubmit;
}

TArray<FString> UPGXSourceControlSubsystem::GetAutoDetectedSystemTags() const
{
	const UPGXVersionControlSettings* Settings = GetDefault<UPGXVersionControlSettings>();
	if (!CommitTagger.IsValid() || (Settings && !Settings->bEnableAutoTagging))
	{
		return {};
	}
	return CommitTagger->DetectSystems(CollectAllFilePaths());
}

TArray<FString> UPGXSourceControlSubsystem::GetAutoDetectedSystemTagsForChangelist(const FGuid& InChangelistGuid) const
{
	const UPGXVersionControlSettings* Settings = GetDefault<UPGXVersionControlSettings>();
	if (!CommitTagger.IsValid() || !ChangelistStore.IsValid() || (Settings && !Settings->bEnableAutoTagging))
	{
		return {};
	}

	FPGXChangelist CL;
	if (!ChangelistStore->TryGetChangelist(InChangelistGuid, CL))
	{
		return {};
	}

	return CommitTagger->DetectSystems(CL.FilePaths);
}

FString UPGXSourceControlSubsystem::GetCommitTemplate(const FGuid& InChangelistGuid) const
{
	if (!CommitTagger.IsValid() || !ChangelistStore.IsValid() || !InChangelistGuid.IsValid())
	{
		return FString();
	}

	FPGXChangelist CL;
	if (!ChangelistStore->TryGetChangelist(InChangelistGuid, CL))
	{
		return FString();
	}

	const TArray<FString> Tags = GetAutoDetectedSystemTagsForChangelist(InChangelistGuid);
	return CommitTagger->GetCommitTemplate(CL.DisplayName, Tags, CL.Description);
}

int32 UPGXSourceControlSubsystem::GetPendingFileCount() const
{
	return CollectAllFilePaths().Num();
}

TArray<FString> UPGXSourceControlSubsystem::CollectAllFilePaths() const
{
	TArray<FString> AllPaths;
	if (!ChangelistStore.IsValid())
	{
		return AllPaths;
	}

	for (const FPGXChangelist& CL : ChangelistStore->GetChangelistsSnapshot())
	{
		AllPaths.Append(CL.FilePaths);
	}
	return AllPaths;
}

// ============================================================================
// EN: Delegate handlers / ES: Handlers de delegates
// ============================================================================

void UPGXSourceControlSubsystem::OnProviderChanged(ISourceControlProvider& OldProvider, ISourceControlProvider& NewProvider)
{
	BindProviderStateChangedHook(NewProvider);

	if (ChangelistStore.IsValid())
	{
		ChangelistStore->SaveIfDirty();
	}

	SyncPendingFilesFromProvider();
	OnChangelistsChangedDelegate.Broadcast();

	PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGXSourceControlSubsystem: Provider changed from %s to %s"),
		*OldProvider.GetName().ToString(), *NewProvider.GetName().ToString());
}

void UPGXSourceControlSubsystem::OnSourceControlStateChanged()
{
	SyncPendingFilesFromProvider();
}

void UPGXSourceControlSubsystem::HandleStoreChangelistsChanged()
{
	OnChangelistsChangedDelegate.Broadcast();
}

// ============================================================================
// EN: Console Commands / ES: Comandos de Consola
// ============================================================================

void UPGXSourceControlSubsystem::RegisterConsoleCommands()
{
	auto AddCommand = [this](const TCHAR* Name, const TCHAR* Help, const FConsoleCommandDelegate& Delegate)
	{
		if (IConsoleCommand* Cmd = IConsoleManager::Get().RegisterConsoleCommand(Name, Help, Delegate, ECVF_Default))
		{
			ConsoleCommands.Add(Cmd);
		}
	};

	AddCommand(
		TEXT("pgx.vc.status"),
		TEXT("Show PGX Version Control status: provider, branch, pending changes"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("=== PGX Version Control Status ==="));
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("  Provider: %s"), *GetProviderName());
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("  Branch: %s"), *GetCurrentBranch());
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("  Connected: %s"), IsProviderConnected() ? TEXT("Yes") : TEXT("No"));
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("  Git Active: %s"), IsGitProviderActive() ? TEXT("Yes") : TEXT("No"));
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("  Changelists: %d"), GetChangelists().Num());
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("  Pending Files: %d"), GetPendingFileCount());
		}));

	AddCommand(
		TEXT("pgx.vc.validate"),
		TEXT("Run PGX pre-commit validation on all pending files"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			const TArray<FPGXValidationIssue> Issues = ValidatePending();
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("=== PGX Validation Results (%d issues) ==="), Issues.Num());
			for (const FPGXValidationIssue& Issue : Issues)
			{
				const TCHAR* SevStr = Issue.Severity == EPGXValidationSeverity::Error ? TEXT("ERROR")
					: Issue.Severity == EPGXValidationSeverity::Warning ? TEXT("WARN") : TEXT("INFO");
				PGX_LOG_INFO(LogPGXVersionControl, TEXT("  [%s] %s: %s (%s:%d)"),
					SevStr, *Issue.RuleId, *Issue.Message, *FPaths::GetCleanFilename(Issue.FilePath), Issue.LineNumber);
			}
			if (Issues.IsEmpty())
			{
				PGX_LOG_INFO(LogPGXVersionControl, TEXT("  All checks passed."));
			}
		}));

	AddCommand(
		TEXT("pgx.vc.changelists"),
		TEXT("List active PGX changelists with file counts"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("=== PGX Changelists ==="));
			for (const FPGXChangelist& CL : GetChangelistsSnapshot())
			{
				PGX_LOG_INFO(LogPGXVersionControl, TEXT("  %s%s — %d files"),
					*CL.DisplayName, CL.bIsDefault ? TEXT(" [Default]") : TEXT(""), CL.FilePaths.Num());
			}
		}));

	AddCommand(
		TEXT("pgx.vc.tag"),
		TEXT("Show auto-detected PGX system tags from pending files"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			const TArray<FString> Tags = GetAutoDetectedSystemTags();
			if (Tags.IsEmpty())
			{
				PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGX VC: No system tags detected."));
				return;
			}
			const FString TagsStr = FString::Join(Tags, TEXT(", "));
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGX VC: Detected systems — %s"), *TagsStr);

			if (CommitTagger.IsValid())
			{
				PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGX VC: Prefix — %s"), *CommitTagger->BuildCommitPrefix(Tags));
			}
		}));

	AddCommand(
		TEXT("pgx.vc.template"),
		TEXT("Show commit message template for default changelist"),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			if (!ChangelistStore.IsValid())
			{
				return;
			}

			const FGuid DefaultGuid = ChangelistStore->GetDefaultChangelistGuid();
			const FString Template = GetCommitTemplate(DefaultGuid);
			PGX_LOG_INFO(LogPGXVersionControl, TEXT("PGX VC: Commit template:\n%s"), *Template);
		}));
}

void UPGXSourceControlSubsystem::UnregisterConsoleCommands()
{
	for (struct IConsoleCommand* Cmd : ConsoleCommands)
	{
		if (Cmd)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Cmd);
		}
	}
	ConsoleCommands.Empty();
}

#undef LOCTEXT_NAMESPACE

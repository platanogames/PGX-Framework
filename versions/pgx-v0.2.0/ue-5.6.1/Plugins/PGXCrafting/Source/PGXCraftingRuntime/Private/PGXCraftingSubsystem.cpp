// Copyright PGX Framework. All Rights Reserved.

#include "PGXCraftingSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Logging/PGXLogMacros.h"
#include "Messages/PGXMessageSubsystem.h"
#include "PGXCraftingRuntime.h"
#include "Tags/PGXCraftingTags.h"
#include "TimerManager.h"

void UPGXCraftingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UPGXMessageSubsystem>();
	ResetRuntimeState();
	bInitialized = true;
	PGX_LOG_INFO(LogPGXCrafting, TEXT("UPGXCraftingSubsystem: Initialized."));
}

void UPGXCraftingSubsystem::Deinitialize()
{
	ResetRuntimeState();
	bInitialized = false;
	UE_LOG(LogPGXCrafting, Log, TEXT("UPGXCraftingSubsystem: Deinitialized."));
	Super::Deinitialize();
}

void UPGXCraftingSubsystem::ResetRuntimeState()
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (UWorld* World = GI->GetWorld(); IsValid(World) && !World->bIsTearingDown)
		{
			FTimerManager& TimerManager = World->GetTimerManager();
			for (TPair<FPGXCraftJobHandle, FTimerHandle>& Pair : ActiveJobTimers)
			{
				TimerManager.ClearTimer(Pair.Value);
			}
		}
	}
	ActiveJobTimers.Reset();
	Recipes.Reset();
	CraftJobs.Reset();
	MaxActiveCraftJobs = 8;
	MaxActiveCraftJobsPerOwner = 4;
}

bool UPGXCraftingSubsystem::HasMutationAuthority() const
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UWorld* World = GI->GetWorld())
		{
			return World->GetNetMode() != NM_Client;
		}
	}
	return true;
}

double UPGXCraftingSubsystem::GetCurrentTimeSeconds() const
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UWorld* World = GI->GetWorld())
		{
			return World->GetTimeSeconds();
		}
	}
	return FPlatformTime::Seconds();
}

void UPGXCraftingSubsystem::ClearJobTimer(FPGXCraftJobHandle Handle)
{
	FTimerHandle TimerHandle;
	if (ActiveJobTimers.RemoveAndCopyValue(Handle, TimerHandle))
	{
		if (const UGameInstance* GI = GetGameInstance())
		{
			if (UWorld* World = GI->GetWorld(); IsValid(World) && !World->bIsTearingDown)
			{
				World->GetTimerManager().ClearTimer(TimerHandle);
			}
		}
	}
}

void UPGXCraftingSubsystem::HandleCraftTimerExpired(FPGXCraftJobHandle Handle)
{
	ActiveJobTimers.Remove(Handle);
	if (!bInitialized)
	{
		return;
	}
	CompleteCraft(Handle, TEXT("Craft job completed after duration."));
}

FPGXCraftingResult UPGXCraftingSubsystem::RegisterRecipe(const FPGXCraftingRecipeDefinition& Recipe)
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."), Recipe.RecipeTag);
	}
	if (!HasMutationAuthority())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unauthorized, EPGXCraftJobState::Failed, TEXT("Client lacks authority to register recipe."), Recipe.RecipeTag);
	}

	const FPGXCraftingResult ValidationResult = ValidateRecipeDefinition(Recipe);
	if (!ValidationResult.bSuccess)
	{
		return ValidationResult;
	}

	if (HasRecipe(Recipe.RecipeTag))
	{
		UE_LOG(LogPGXCrafting, Warning, TEXT("PGXCrafting: duplicate recipe registration rejected: %s"), *Recipe.RecipeTag.ToString());
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::DuplicateRecipe, EPGXCraftJobState::Failed, TEXT("Recipe is already registered."), Recipe.RecipeTag);
	}

	Recipes.Add(Recipe);
	OnRecipeRegistered.Broadcast(Recipe);
	return FPGXCraftingResult::Success(Recipe.RecipeTag, FPGXCraftJobHandle(), EPGXCraftJobState::None, TEXT("Recipe registered."));
}

FPGXCraftingResult UPGXCraftingSubsystem::RegisterRecipeAsset(const UPGXRecipeDefinition* RecipeAsset)
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."));
	}
	if (!IsValid(RecipeAsset))
	{
		UE_LOG(LogPGXCrafting, Warning, TEXT("PGXCrafting: invalid recipe asset registration rejected"));
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRecipe, EPGXCraftJobState::Failed, TEXT("Recipe asset is invalid."));
	}
	return RegisterRecipe(RecipeAsset->Recipe);
}

FPGXCraftingResult UPGXCraftingSubsystem::UnregisterRecipe(FGameplayTag RecipeTag)
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."), RecipeTag);
	}
	if (!HasMutationAuthority())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unauthorized, EPGXCraftJobState::Failed, TEXT("Client lacks authority to unregister recipe."), RecipeTag);
	}
	if (!RecipeTag.IsValid())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRecipe, EPGXCraftJobState::Failed, TEXT("Recipe tag is invalid."));
	}

	const int32 RemovedCount = Recipes.RemoveAll([RecipeTag](const FPGXCraftingRecipeDefinition& Entry)
	{
		return Entry.RecipeTag == RecipeTag;
	});
	if (RemovedCount <= 0)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::RecipeNotFound, EPGXCraftJobState::Failed, TEXT("Recipe is not registered."), RecipeTag);
	}
	return FPGXCraftingResult::Success(RecipeTag, FPGXCraftJobHandle(), EPGXCraftJobState::None, TEXT("Recipe unregistered."));
}

FPGXCraftingResult UPGXCraftingSubsystem::ValidateRecipeDefinition(const FPGXCraftingRecipeDefinition& Recipe) const
{
	if (!Recipe.RecipeTag.IsValid())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRecipe, EPGXCraftJobState::Failed, TEXT("Recipe tag is invalid."));
	}
	if (Recipe.Outputs.Num() <= 0)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRecipe, EPGXCraftJobState::Failed, TEXT("Recipe must define at least one output."), Recipe.RecipeTag);
	}
	if (!FMath::IsFinite(Recipe.CraftDurationSeconds) || Recipe.CraftDurationSeconds < 0.0f)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRecipe, EPGXCraftJobState::Failed, TEXT("Recipe CraftDurationSeconds must be finite and non-negative."), Recipe.RecipeTag);
	}
	if (!Recipe.IsValid())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRecipe, EPGXCraftJobState::Failed, TEXT("Recipe contains invalid or duplicate resource entries."), Recipe.RecipeTag);
	}
	return FPGXCraftingResult::Success(Recipe.RecipeTag, FPGXCraftJobHandle(), EPGXCraftJobState::Validated, TEXT("Recipe definition valid."));
}

const FPGXCraftingRecipeDefinition* UPGXCraftingSubsystem::FindRecipe(FGameplayTag RecipeTag) const
{
	if (!RecipeTag.IsValid())
	{
		return nullptr;
	}
	return Recipes.FindByPredicate([RecipeTag](const FPGXCraftingRecipeDefinition& Recipe)
	{
		return Recipe.RecipeTag == RecipeTag;
	});
}

bool UPGXCraftingSubsystem::GetRecipe(FGameplayTag RecipeTag, FPGXCraftingRecipeDefinition& OutRecipe) const
{
	OutRecipe = FPGXCraftingRecipeDefinition();
	if (const FPGXCraftingRecipeDefinition* Found = FindRecipe(RecipeTag))
	{
		OutRecipe = *Found;
		return true;
	}
	return false;
}

bool UPGXCraftingSubsystem::HasRecipe(FGameplayTag RecipeTag) const
{
	return FindRecipe(RecipeTag) != nullptr;
}

int32 UPGXCraftingSubsystem::GetRegisteredRecipeCount() const
{
	return Recipes.Num();
}

TArray<FPGXCraftingRecipeDefinition> UPGXCraftingSubsystem::GetRegisteredRecipesSnapshot() const
{
	TArray<FPGXCraftingRecipeDefinition> Snapshot = Recipes;
	Snapshot.StableSort([](const FPGXCraftingRecipeDefinition& Left, const FPGXCraftingRecipeDefinition& Right)
	{
		return Left.RecipeTag.GetTagName().LexicalLess(Right.RecipeTag.GetTagName());
	});
	return Snapshot;
}

bool UPGXCraftingSubsystem::HasEntryByTag(FGameplayTag Tag) const
{
	return HasRecipe(Tag);
}

int32 UPGXCraftingSubsystem::GetCount() const
{
	return Recipes.Num();
}

void UPGXCraftingSubsystem::GetSnapshot(TArray<FGameplayTag>& OutTags) const
{
	OutTags.Reset();
	OutTags.Reserve(Recipes.Num());
	for (const FPGXCraftingRecipeDefinition& Recipe : Recipes)
	{
		if (Recipe.RecipeTag.IsValid())
		{
			OutTags.Add(Recipe.RecipeTag);
		}
	}
}

FPGXCraftingResult UPGXCraftingSubsystem::ValidateCraftRequest(const FPGXCraftRequest& Request) const
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."), Request.RecipeTag);
	}
	if (!Request.IsValid())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRequest, EPGXCraftJobState::Failed, TEXT("Craft request is invalid."), Request.RecipeTag);
	}

	const FPGXCraftingRecipeDefinition* Recipe = FindRecipe(Request.RecipeTag);
	if (!Recipe)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::RecipeNotFound, EPGXCraftJobState::Failed, TEXT("Recipe is not registered."), Request.RecipeTag);
	}

	if (!Recipe->bIsSupportedByBaseline)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unsupported, EPGXCraftJobState::Failed, TEXT("Recipe is currently disabled."), Request.RecipeTag);
	}

	if (!Recipe->CanScaleByQuantity(Request.Quantity))
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRequest, EPGXCraftJobState::Failed, TEXT("Requested craft quantity overflows resource bounds."), Request.RecipeTag);
	}

	return FPGXCraftingResult::Success(Request.RecipeTag, FPGXCraftJobHandle(), EPGXCraftJobState::Validated, TEXT("Craft request validated."));
}

FPGXCraftingResult UPGXCraftingSubsystem::SimulateCraft(const FPGXCraftRequest& Request) const
{
	FPGXCraftingSimulationSummary UnusedSummary;
	return SimulateCraftWithSummary(Request, UnusedSummary);
}

FPGXCraftingResult UPGXCraftingSubsystem::SimulateCraftWithSummary(const FPGXCraftRequest& Request, FPGXCraftingSimulationSummary& OutSummary) const
{
	OutSummary = FPGXCraftingSimulationSummary();

	const FPGXCraftingResult ValidationResult = ValidateCraftRequest(Request);
	if (!ValidationResult.bSuccess)
	{
		return ValidationResult;
	}

	if (!Request.bSimulateOnly)
	{
		if (GetActiveCraftJobCount() >= MaxActiveCraftJobs)
		{
			return FPGXCraftingResult::Failure(EPGXCraftingResultCode::CapacityExhausted, EPGXCraftJobState::Failed, TEXT("Active craft job budget exhausted."), Request.RecipeTag);
		}
		if (Request.OwnerId != NAME_None && GetActiveCraftJobCountForOwner(Request.OwnerId) >= MaxActiveCraftJobsPerOwner)
		{
			return FPGXCraftingResult::Failure(EPGXCraftingResultCode::CapacityExhausted, EPGXCraftJobState::Failed, TEXT("Owner craft job quota exhausted."), Request.RecipeTag);
		}
	}

	const FPGXCraftingRecipeDefinition* Recipe = FindRecipe(Request.RecipeTag);
	if (!Recipe)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::RecipeNotFound, EPGXCraftJobState::Failed, TEXT("Recipe is not registered."), Request.RecipeTag);
	}

	OutSummary.RecipeTag = Request.RecipeTag;
	OutSummary.Quantity = Request.Quantity;
	OutSummary.TotalDurationSeconds = Recipe->CraftDurationSeconds * static_cast<float>(Request.Quantity);

	for (const FPGXCraftingResourceQuantity& InEntry : Recipe->Inputs)
	{
		FPGXCraftingResourceQuantity Scaled = InEntry;
		Scaled.Quantity = static_cast<int32>(static_cast<int64>(InEntry.Quantity) * static_cast<int64>(Request.Quantity));
		OutSummary.ScaledInputs.Add(Scaled);
	}
	for (const FPGXCraftingResourceQuantity& OutEntry : Recipe->Outputs)
	{
		FPGXCraftingResourceQuantity Scaled = OutEntry;
		Scaled.Quantity = static_cast<int32>(static_cast<int64>(OutEntry.Quantity) * static_cast<int64>(Request.Quantity));
		OutSummary.ScaledOutputs.Add(Scaled);
	}

	return FPGXCraftingResult::Success(Request.RecipeTag, FPGXCraftJobHandle(), EPGXCraftJobState::Completed, TEXT("Craft simulation succeeded; no inventory or gameplay mutation performed."));
}

FPGXCraftingResult UPGXCraftingSubsystem::StartCraft(const FPGXCraftRequest& Request)
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."), Request.RecipeTag);
	}
	if (!HasMutationAuthority())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unauthorized, EPGXCraftJobState::Failed, TEXT("Client lacks authority to start craft."), Request.RecipeTag);
	}
	if (!Request.IsValid())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRequest, EPGXCraftJobState::Failed, TEXT("Craft request is invalid."), Request.RecipeTag);
	}

	const FPGXCraftingRecipeDefinition* Recipe = FindRecipe(Request.RecipeTag);
	if (!Recipe)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::RecipeNotFound, EPGXCraftJobState::Failed, TEXT("Recipe is not registered."), Request.RecipeTag);
	}
	if (!Recipe->bIsSupportedByBaseline)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unsupported, EPGXCraftJobState::Failed, TEXT("Recipe is currently disabled."), Request.RecipeTag);
	}
	if (!Recipe->CanScaleByQuantity(Request.Quantity))
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::InvalidRequest, EPGXCraftJobState::Failed, TEXT("Requested craft quantity overflows resource bounds."), Request.RecipeTag);
	}

	if (GetActiveCraftJobCount() >= MaxActiveCraftJobs)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::CapacityExhausted, EPGXCraftJobState::Failed, TEXT("Active craft job budget exhausted."), Request.RecipeTag);
	}
	if (Request.OwnerId != NAME_None && GetActiveCraftJobCountForOwner(Request.OwnerId) >= MaxActiveCraftJobsPerOwner)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::CapacityExhausted, EPGXCraftJobState::Failed, TEXT("Owner craft job quota exhausted."), Request.RecipeTag);
	}

	if (Request.bSimulateOnly)
	{
		return SimulateCraft(Request);
	}

	const FPGXCraftingRecipeDefinition RecipeCopy = *Recipe;
	const double NowSeconds = GetCurrentTimeSeconds();

	FPGXCraftJobRecord Record;
	Record.Handle = FPGXCraftJobHandle::NewHandle();
	Record.Request = Request;
	Record.Recipe = RecipeCopy;
	Record.State = EPGXCraftJobState::Active;
	Record.ResultCode = EPGXCraftingResultCode::Success;
	Record.Message = TEXT("Craft job started.");
	Record.CreatedTimeSeconds = NowSeconds;
	Record.RemainingDurationSeconds = static_cast<double>(RecipeCopy.CraftDurationSeconds);

	const FPGXCraftJobHandle JobHandle = Record.Handle;
	CraftJobs.Add(Record);

	BroadcastJobEvent(TEXT("CraftStarted"), Record);

	if (RecipeCopy.CraftDurationSeconds <= 0.0f)
	{
		return CompleteCraft(JobHandle, TEXT("Instant craft job completed."));
	}

	if (const UGameInstance* GI = GetGameInstance())
	{
		if (UWorld* World = GI->GetWorld(); IsValid(World) && !World->bIsTearingDown)
		{
			FTimerHandle TimerHandle;
			World->GetTimerManager().SetTimer(
				TimerHandle,
				FTimerDelegate::CreateUObject(this, &UPGXCraftingSubsystem::HandleCraftTimerExpired, JobHandle),
				RecipeCopy.CraftDurationSeconds,
				false);
			ActiveJobTimers.Add(JobHandle, TimerHandle);
		}
	}

	if (const FPGXCraftJobRecord* PostStart = FindCraftJob(JobHandle))
	{
		return FPGXCraftingResult::Success(PostStart->Request.RecipeTag, JobHandle, PostStart->State, PostStart->Message);
	}

	return FPGXCraftingResult::Success(Request.RecipeTag, JobHandle, EPGXCraftJobState::Active, TEXT("Craft job started."));
}

FPGXCraftingResult UPGXCraftingSubsystem::CompleteCraft(FPGXCraftJobHandle Handle, const FString& Message)
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."), FGameplayTag(), Handle);
	}
	if (!HasMutationAuthority())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unauthorized, EPGXCraftJobState::Failed, TEXT("Client lacks authority to complete craft."), FGameplayTag(), Handle);
	}

	FPGXCraftJobRecord* Record = FindCraftJobMutable(Handle);
	if (!Record)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::JobNotFound, EPGXCraftJobState::Failed, TEXT("Craft job was not found."), FGameplayTag(), Handle);
	}
	if (!IsCraftJobActive(*Record))
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::AlreadyResolved, Record->State, TEXT("Craft job is already resolved."), Record->Request.RecipeTag, Handle);
	}

	ClearJobTimer(Handle);
	Record->State = EPGXCraftJobState::Completed;
	Record->ResultCode = EPGXCraftingResultCode::Success;
	Record->Message = Message.IsEmpty() ? TEXT("Craft job completed.") : Message;
	Record->ResolvedTimeSeconds = GetCurrentTimeSeconds();
	Record->RemainingDurationSeconds = 0.0;

	const FPGXCraftJobRecord Snapshot = *Record;
	EnforceResolvedJobHistoryLimit();
	BroadcastJobEvent(TEXT("CraftCompleted"), Snapshot);

	return FPGXCraftingResult::Success(Snapshot.Request.RecipeTag, Handle, Snapshot.State, Snapshot.Message);
}

FPGXCraftingResult UPGXCraftingSubsystem::FailCraft(FPGXCraftJobHandle Handle, const FString& Message)
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."), FGameplayTag(), Handle);
	}
	if (!HasMutationAuthority())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unauthorized, EPGXCraftJobState::Failed, TEXT("Client lacks authority to fail craft."), FGameplayTag(), Handle);
	}

	FPGXCraftJobRecord* Record = FindCraftJobMutable(Handle);
	if (!Record)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::JobNotFound, EPGXCraftJobState::Failed, TEXT("Craft job was not found."), FGameplayTag(), Handle);
	}
	if (!IsCraftJobActive(*Record))
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::AlreadyResolved, Record->State, TEXT("Craft job is already resolved."), Record->Request.RecipeTag, Handle);
	}

	ClearJobTimer(Handle);
	Record->State = EPGXCraftJobState::Failed;
	Record->ResultCode = EPGXCraftingResultCode::InternalError;
	Record->Message = Message.IsEmpty() ? TEXT("Craft job failed.") : Message;
	Record->ResolvedTimeSeconds = GetCurrentTimeSeconds();

	const FPGXCraftJobRecord Snapshot = *Record;
	EnforceResolvedJobHistoryLimit();
	BroadcastJobEvent(TEXT("CraftFailed"), Snapshot);

	return FPGXCraftingResult::Success(Snapshot.Request.RecipeTag, Handle, Snapshot.State, Snapshot.Message);
}

FPGXCraftingResult UPGXCraftingSubsystem::CancelCraft(FPGXCraftJobHandle Handle, const FString& Message)
{
	return CancelCraftForOwner(Handle, NAME_None, Message);
}

FPGXCraftingResult UPGXCraftingSubsystem::CancelCraftForOwner(FPGXCraftJobHandle Handle, FName RequesterOwnerId, const FString& Message)
{
	if (!bInitialized)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem is not initialized."), FGameplayTag(), Handle);
	}
	if (!HasMutationAuthority())
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unauthorized, EPGXCraftJobState::Failed, TEXT("Client lacks authority to cancel craft."), FGameplayTag(), Handle);
	}

	FPGXCraftJobRecord* Record = FindCraftJobMutable(Handle);
	if (!Record)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::JobNotFound, EPGXCraftJobState::Failed, TEXT("Craft job was not found."), FGameplayTag(), Handle);
	}
	if (RequesterOwnerId != NAME_None && Record->Request.OwnerId != NAME_None && Record->Request.OwnerId != RequesterOwnerId)
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::Unauthorized, Record->State, TEXT("Requester does not own this craft job."), Record->Request.RecipeTag, Handle);
	}
	if (!IsCraftJobActive(*Record))
	{
		return FPGXCraftingResult::Failure(EPGXCraftingResultCode::AlreadyResolved, Record->State, TEXT("Craft job is already resolved."), Record->Request.RecipeTag, Handle);
	}

	ClearJobTimer(Handle);
	Record->State = EPGXCraftJobState::Cancelled;
	Record->ResultCode = EPGXCraftingResultCode::Success;
	Record->Message = Message.IsEmpty() ? TEXT("Craft job cancelled.") : Message;
	Record->ResolvedTimeSeconds = GetCurrentTimeSeconds();

	const FPGXCraftJobRecord Snapshot = *Record;
	EnforceResolvedJobHistoryLimit();
	BroadcastJobEvent(TEXT("CraftCancelled"), Snapshot);

	return FPGXCraftingResult::Success(Snapshot.Request.RecipeTag, Handle, Snapshot.State, Snapshot.Message);
}

bool UPGXCraftingSubsystem::HasCraftJob(FPGXCraftJobHandle Handle) const
{
	return FindCraftJob(Handle) != nullptr;
}

bool UPGXCraftingSubsystem::GetCraftJob(FPGXCraftJobHandle Handle, FPGXCraftJobRecord& OutRecord) const
{
	OutRecord = FPGXCraftJobRecord();
	const FPGXCraftJobRecord* Record = FindCraftJob(Handle);
	if (!Record)
	{
		return false;
	}
	OutRecord = *Record;
	return true;
}

int32 UPGXCraftingSubsystem::GetActiveCraftJobCount() const
{
	int32 ActiveCount = 0;
	for (const FPGXCraftJobRecord& Record : CraftJobs)
	{
		if (IsCraftJobActive(Record))
		{
			++ActiveCount;
		}
	}
	return ActiveCount;
}

int32 UPGXCraftingSubsystem::GetActiveCraftJobCountForOwner(FName OwnerId) const
{
	int32 ActiveCount = 0;
	for (const FPGXCraftJobRecord& Record : CraftJobs)
	{
		if (IsCraftJobActive(Record) && Record.Request.OwnerId == OwnerId)
		{
			++ActiveCount;
		}
	}
	return ActiveCount;
}

int32 UPGXCraftingSubsystem::GetCraftJobCount() const
{
	return CraftJobs.Num();
}

TArray<FPGXCraftJobRecord> UPGXCraftingSubsystem::GetCraftJobsSnapshot() const
{
	return CraftJobs;
}

int32 UPGXCraftingSubsystem::CleanupResolvedCraftJobs()
{
	const int32 BeforeCount = CraftJobs.Num();
	CraftJobs.RemoveAll([this](const FPGXCraftJobRecord& Record)
	{
		return !IsCraftJobActive(Record);
	});
	return BeforeCount - CraftJobs.Num();
}

void UPGXCraftingSubsystem::SetMaxActiveCraftJobs(int32 InMaxActiveCraftJobs, int32 InMaxJobsPerOwner)
{
	MaxActiveCraftJobs = FMath::Max(1, InMaxActiveCraftJobs);
	MaxActiveCraftJobsPerOwner = FMath::Max(1, InMaxJobsPerOwner);
}

FPGXCraftingSaveSnapshot UPGXCraftingSubsystem::CaptureCraftingSnapshot() const
{
	FPGXCraftingSaveSnapshot Snapshot;
	Snapshot.Recipes = Recipes;
	Snapshot.CraftJobs = CraftJobs;
	Snapshot.MaxActiveCraftJobs = MaxActiveCraftJobs;

	const double Now = GetCurrentTimeSeconds();
	for (FPGXCraftJobRecord& Job : Snapshot.CraftJobs)
	{
		if (IsCraftJobActive(Job))
		{
			const double Elapsed = FMath::Max(0.0, Now - Job.CreatedTimeSeconds);
			Job.RemainingDurationSeconds = FMath::Max(0.0, static_cast<double>(Job.Recipe.CraftDurationSeconds) - Elapsed);
		}
		else
		{
			Job.RemainingDurationSeconds = 0.0;
		}
	}
	return Snapshot;
}

bool UPGXCraftingSubsystem::RestoreCraftingSnapshot(const FPGXCraftingSaveSnapshot& Snapshot)
{
	if (!bInitialized || !HasMutationAuthority())
	{
		return false;
	}

	ResetRuntimeState();
	MaxActiveCraftJobs = FMath::Max(1, Snapshot.MaxActiveCraftJobs);
	for (const FPGXCraftingRecipeDefinition& Recipe : Snapshot.Recipes)
	{
		if (Recipe.IsValid() && !HasRecipe(Recipe.RecipeTag))
		{
			Recipes.Add(Recipe);
		}
	}

	for (const FPGXCraftJobRecord& Job : Snapshot.CraftJobs)
	{
		if (Job.Handle.IsValid() && Job.Recipe.IsValid())
		{
			CraftJobs.Add(Job);
		}
	}

	EnforceResolvedJobHistoryLimit();
	return true;
}

void UPGXCraftingSubsystem::EnforceResolvedJobHistoryLimit()
{
	const int32 Limit = FMath::Max(MaxResolvedJobHistory, 1);
	int32 ResolvedCount = 0;
	for (const FPGXCraftJobRecord& Record : CraftJobs)
	{
		if (!IsCraftJobActive(Record))
		{
			++ResolvedCount;
		}
	}

	int32 ToRemove = ResolvedCount - Limit;
	if (ToRemove <= 0)
	{
		return;
	}

	for (int32 Index = 0; Index < CraftJobs.Num() && ToRemove > 0;)
	{
		if (!IsCraftJobActive(CraftJobs[Index]))
		{
			CraftJobs.RemoveAt(Index);
			--ToRemove;
		}
		else
		{
			++Index;
		}
	}
}

void UPGXCraftingSubsystem::BroadcastJobEvent(FName EventType, const FPGXCraftJobRecord& Record)
{
	switch (Record.State)
	{
	case EPGXCraftJobState::Active:
		OnCraftStartedNative.Broadcast(Record);
		OnCraftStarted.Broadcast(Record);
		break;
	case EPGXCraftJobState::Completed:
		OnCraftCompletedNative.Broadcast(Record);
		OnCraftCompleted.Broadcast(Record);
		break;
	case EPGXCraftJobState::Cancelled:
		OnCraftCancelledNative.Broadcast(Record);
		OnCraftCancelled.Broadcast(Record);
		break;
	case EPGXCraftJobState::Failed:
		OnCraftFailedNative.Broadcast(Record);
		OnCraftFailed.Broadcast(Record);
		break;
	default:
		break;
	}

	if (const UGameInstance* GI = GetGameInstance(); IsValid(GI))
	{
		if (UPGXMessageSubsystem* MessageBus = GI->GetSubsystem<UPGXMessageSubsystem>(); IsValid(MessageBus))
		{
			FPGXCraftingChangeEvent Msg;
			Msg.EventType = EventType;
			Msg.Handle = Record.Handle;
			Msg.RecipeTag = Record.Request.RecipeTag;
			Msg.OwnerId = Record.Request.OwnerId;
			Msg.State = Record.State;
			Msg.ResultCode = Record.ResultCode;
			MessageBus->BroadcastMessage(TAG_PGX_Crafting_Event_Changed.GetTag(), Msg);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
FPGXCraftingResult UPGXCraftingSubsystem::CompleteCraftForTesting(FPGXCraftJobHandle Handle, FString Message)
{
	return CompleteCraft(Handle, Message);
}

void UPGXCraftingSubsystem::ClearCraftingStateForTesting()
{
	ResetRuntimeState();
	bInitialized = true;
}

void UPGXCraftingSubsystem::SetMaxActiveCraftJobsForTesting(int32 InMaxActiveCraftJobs)
{
	MaxActiveCraftJobs = FMath::Max(0, InMaxActiveCraftJobs);
}
#endif

FPGXCraftJobRecord* UPGXCraftingSubsystem::FindCraftJobMutable(FPGXCraftJobHandle Handle)
{
	if (!Handle.IsValid())
	{
		return nullptr;
	}
	return CraftJobs.FindByPredicate([Handle](const FPGXCraftJobRecord& Record)
	{
		return Record.Handle.Id == Handle.Id;
	});
}

const FPGXCraftJobRecord* UPGXCraftingSubsystem::FindCraftJob(FPGXCraftJobHandle Handle) const
{
	if (!Handle.IsValid())
	{
		return nullptr;
	}
	return CraftJobs.FindByPredicate([Handle](const FPGXCraftJobRecord& Record)
	{
		return Record.Handle.Id == Handle.Id;
	});
}

bool UPGXCraftingSubsystem::IsCraftJobActive(const FPGXCraftJobRecord& Record) const
{
	return Record.State == EPGXCraftJobState::Active;
}

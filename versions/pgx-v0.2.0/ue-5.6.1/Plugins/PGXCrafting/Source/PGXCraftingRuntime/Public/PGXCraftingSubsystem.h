// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXGameInstanceSubsystem.h"
#include "Engine/TimerHandle.h"
#include "Interfaces/PGXTaggedRegistry.h"
#include "PGXCraftingTypes.h"
#include "PGXCraftingSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXCraftingRecipeDelegate, const FPGXCraftingRecipeDefinition&, Recipe);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXCraftingJobEventDelegate, const FPGXCraftJobRecord&, JobRecord);

DECLARE_MULTICAST_DELEGATE_OneParam(FPGXCraftingJobNativeDelegate, const FPGXCraftJobRecord&);

/**
 * EN: Crafting subsystem. Owns recipe registry, capacity/owner isolation, timer-driven
 *     job completion, and message-bus event emission.
 *
 * ES: Subsistema de crafting. Posee registro de recetas, cuotas por propietario,
 *     finalizacion por timers y emision de eventos en bus de mensajes.
 */
UCLASS(BlueprintType)
class PGXCRAFTINGRUNTIME_API UPGXCraftingSubsystem : public UPGXGameInstanceSubsystem, public IPGXTaggedRegistry
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Crafting|Events")
	FPGXCraftingRecipeDelegate OnRecipeRegistered;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Crafting|Events")
	FPGXCraftingJobEventDelegate OnCraftStarted;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Crafting|Events")
	FPGXCraftingJobEventDelegate OnCraftCompleted;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Crafting|Events")
	FPGXCraftingJobEventDelegate OnCraftCancelled;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Crafting|Events")
	FPGXCraftingJobEventDelegate OnCraftFailed;

	FPGXCraftingJobNativeDelegate OnCraftStartedNative;
	FPGXCraftingJobNativeDelegate OnCraftCompletedNative;
	FPGXCraftingJobNativeDelegate OnCraftCancelledNative;
	FPGXCraftingJobNativeDelegate OnCraftFailedNative;

	UFUNCTION(BlueprintPure, Category = "PGX|Crafting")
	bool IsCraftingInitialized() const { return bInitialized; }

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting")
	FPGXCraftingResult RegisterRecipe(const FPGXCraftingRecipeDefinition& Recipe);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting")
	FPGXCraftingResult RegisterRecipeAsset(const UPGXRecipeDefinition* RecipeAsset);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting")
	FPGXCraftingResult UnregisterRecipe(FGameplayTag RecipeTag);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	FPGXCraftingResult ValidateRecipeDefinition(const FPGXCraftingRecipeDefinition& Recipe) const;

	const FPGXCraftingRecipeDefinition* FindRecipe(FGameplayTag RecipeTag) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	bool GetRecipe(FGameplayTag RecipeTag, FPGXCraftingRecipeDefinition& OutRecipe) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	bool HasRecipe(FGameplayTag RecipeTag) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	int32 GetRegisteredRecipeCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	TArray<FPGXCraftingRecipeDefinition> GetRegisteredRecipesSnapshot() const;

	// IPGXTaggedRegistry
	virtual bool HasEntryByTag(FGameplayTag Tag) const override;
	virtual int32 GetCount() const override;
	virtual void GetSnapshot(TArray<FGameplayTag>& OutTags) const override;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	FPGXCraftingResult ValidateCraftRequest(const FPGXCraftRequest& Request) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	FPGXCraftingResult SimulateCraft(const FPGXCraftRequest& Request) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	FPGXCraftingResult SimulateCraftWithSummary(const FPGXCraftRequest& Request, FPGXCraftingSimulationSummary& OutSummary) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting")
	FPGXCraftingResult StartCraft(const FPGXCraftRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (AutoCreateRefTerm = "Message"))
	FPGXCraftingResult CompleteCraft(FPGXCraftJobHandle Handle, const FString& Message = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (AutoCreateRefTerm = "Message"))
	FPGXCraftingResult FailCraft(FPGXCraftJobHandle Handle, const FString& Message = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (AutoCreateRefTerm = "Message"))
	FPGXCraftingResult CancelCraft(FPGXCraftJobHandle Handle, const FString& Message = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (AutoCreateRefTerm = "Message"))
	FPGXCraftingResult CancelCraftForOwner(FPGXCraftJobHandle Handle, FName RequesterOwnerId, const FString& Message = TEXT(""));

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	bool HasCraftJob(FPGXCraftJobHandle Handle) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	bool GetCraftJob(FPGXCraftJobHandle Handle, FPGXCraftJobRecord& OutRecord) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	int32 GetActiveCraftJobCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	int32 GetActiveCraftJobCountForOwner(FName OwnerId) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	int32 GetCraftJobCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Crafting")
	TArray<FPGXCraftJobRecord> GetCraftJobsSnapshot() const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting")
	int32 CleanupResolvedCraftJobs();

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting")
	void SetMaxActiveCraftJobs(int32 InMaxActiveCraftJobs, int32 InMaxJobsPerOwner = 4);

	UFUNCTION(BlueprintPure, Category = "PGX|Crafting")
	FPGXCraftingSaveSnapshot CaptureCraftingSnapshot() const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting")
	bool RestoreCraftingSnapshot(const FPGXCraftingSaveSnapshot& Snapshot);

#if WITH_DEV_AUTOMATION_TESTS
	FPGXCraftingResult CompleteCraftForTesting(FPGXCraftJobHandle Handle, FString Message = FString());
	void ClearCraftingStateForTesting();
	void SetMaxActiveCraftJobsForTesting(int32 InMaxActiveCraftJobs);
#endif

private:
	void ResetRuntimeState();
	bool HasMutationAuthority() const;
	double GetCurrentTimeSeconds() const;
	void ClearJobTimer(FPGXCraftJobHandle Handle);
	void HandleCraftTimerExpired(FPGXCraftJobHandle Handle);
	void EnforceResolvedJobHistoryLimit();
	void BroadcastJobEvent(FName EventType, const FPGXCraftJobRecord& Record);
	FPGXCraftJobRecord* FindCraftJobMutable(FPGXCraftJobHandle Handle);
	const FPGXCraftJobRecord* FindCraftJob(FPGXCraftJobHandle Handle) const;
	bool IsCraftJobActive(const FPGXCraftJobRecord& Record) const;

	UPROPERTY(Transient)
	bool bInitialized = false;

	UPROPERTY(Transient)
	TArray<FPGXCraftingRecipeDefinition> Recipes;

	UPROPERTY(Transient)
	TArray<FPGXCraftJobRecord> CraftJobs;

	UPROPERTY(Transient)
	int32 MaxActiveCraftJobs = 8;

	UPROPERTY(Transient)
	int32 MaxActiveCraftJobsPerOwner = 4;

	UPROPERTY(Transient)
	int32 MaxResolvedJobHistory = 256;

	TMap<FPGXCraftJobHandle, FTimerHandle> ActiveJobTimers;
};

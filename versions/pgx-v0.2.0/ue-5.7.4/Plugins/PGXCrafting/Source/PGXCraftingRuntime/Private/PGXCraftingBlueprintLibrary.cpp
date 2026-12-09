// Copyright PGX Framework. All Rights Reserved.

#include "PGXCraftingBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PGXCraftingSubsystem.h"

UPGXCraftingSubsystem* UPGXCraftingBlueprintLibrary::GetCraftingSubsystem(const UObject* WorldContextObject)
{
	if (!GEngine || !IsValid(WorldContextObject))
	{
		return nullptr;
	}
	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UPGXCraftingSubsystem>();
		}
	}
	return nullptr;
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::RegisterRecipe(const UObject* WorldContextObject, const FPGXCraftingRecipeDefinition& Recipe)
{
	if (UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->RegisterRecipe(Recipe);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), Recipe.RecipeTag);
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::RegisterRecipeAsset(const UObject* WorldContextObject, const UPGXRecipeDefinition* RecipeAsset)
{
	if (UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->RegisterRecipeAsset(RecipeAsset);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."));
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::UnregisterRecipe(const UObject* WorldContextObject, FGameplayTag RecipeTag)
{
	if (UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->UnregisterRecipe(RecipeTag);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), RecipeTag);
}

bool UPGXCraftingBlueprintLibrary::GetRecipe(const UObject* WorldContextObject, FGameplayTag RecipeTag, FPGXCraftingRecipeDefinition& OutRecipe)
{
	OutRecipe = FPGXCraftingRecipeDefinition();
	if (const UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->GetRecipe(RecipeTag, OutRecipe);
	}
	return false;
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::ValidateCraftRequest(const UObject* WorldContextObject, const FPGXCraftRequest& Request)
{
	if (const UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->ValidateCraftRequest(Request);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), Request.RecipeTag);
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::SimulateCraftWithSummary(const UObject* WorldContextObject, const FPGXCraftRequest& Request, FPGXCraftingSimulationSummary& OutSummary)
{
	OutSummary = FPGXCraftingSimulationSummary();
	if (const UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->SimulateCraftWithSummary(Request, OutSummary);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), Request.RecipeTag);
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::StartCraft(const UObject* WorldContextObject, const FPGXCraftRequest& Request)
{
	if (UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->StartCraft(Request);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), Request.RecipeTag);
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::CompleteCraft(const UObject* WorldContextObject, FPGXCraftJobHandle Handle, const FString& Message)
{
	if (UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->CompleteCraft(Handle, Message);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), FGameplayTag(), Handle);
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::CancelCraft(const UObject* WorldContextObject, FPGXCraftJobHandle Handle, const FString& Message)
{
	if (UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->CancelCraft(Handle, Message);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), FGameplayTag(), Handle);
}

FPGXCraftingResult UPGXCraftingBlueprintLibrary::FailCraft(const UObject* WorldContextObject, FPGXCraftJobHandle Handle, const FString& Message)
{
	if (UPGXCraftingSubsystem* Craft = GetCraftingSubsystem(WorldContextObject))
	{
		return Craft->FailCraft(Handle, Message);
	}
	return FPGXCraftingResult::Failure(EPGXCraftingResultCode::NotInitialized, EPGXCraftJobState::Failed, TEXT("Crafting subsystem unavailable."), FGameplayTag(), Handle);
}

bool UPGXCraftingBlueprintLibrary::IsValidJobHandle(const FPGXCraftJobHandle& Handle)
{
	return Handle.IsValid();
}

FPGXValidationResult UPGXCraftingBlueprintLibrary::ResultToValidationResult(const FPGXCraftingResult& Result)
{
	return Result.ToValidationResult();
}

// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXCraftingTypes.h"
#include "PGXCraftingBlueprintLibrary.generated.h"

class UPGXCraftingSubsystem;
class UPGXRecipeDefinition;

/**
 * EN: Blueprint facade library for PGXCrafting operations.
 * ES: Libreria Blueprint para operaciones de PGXCrafting.
 */
UCLASS()
class PGXCRAFTINGRUNTIME_API UPGXCraftingBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject"))
	static UPGXCraftingSubsystem* GetCraftingSubsystem(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject"))
	static FPGXCraftingResult RegisterRecipe(const UObject* WorldContextObject, const FPGXCraftingRecipeDefinition& Recipe);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject"))
	static FPGXCraftingResult RegisterRecipeAsset(const UObject* WorldContextObject, const UPGXRecipeDefinition* RecipeAsset);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject"))
	static FPGXCraftingResult UnregisterRecipe(const UObject* WorldContextObject, UPARAM(meta = (Categories = "PGX.Crafting.Recipe")) FGameplayTag RecipeTag);

	UFUNCTION(BlueprintPure, Category = "PGX|Crafting|Query", meta = (WorldContext = "WorldContextObject"))
	static bool GetRecipe(const UObject* WorldContextObject, UPARAM(meta = (Categories = "PGX.Crafting.Recipe")) FGameplayTag RecipeTag, FPGXCraftingRecipeDefinition& OutRecipe);

	UFUNCTION(BlueprintPure, Category = "PGX|Crafting|Query", meta = (WorldContext = "WorldContextObject"))
	static FPGXCraftingResult ValidateCraftRequest(const UObject* WorldContextObject, const FPGXCraftRequest& Request);

	UFUNCTION(BlueprintPure, Category = "PGX|Crafting|Query", meta = (WorldContext = "WorldContextObject"))
	static FPGXCraftingResult SimulateCraftWithSummary(const UObject* WorldContextObject, const FPGXCraftRequest& Request, FPGXCraftingSimulationSummary& OutSummary);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject"))
	static FPGXCraftingResult StartCraft(const UObject* WorldContextObject, const FPGXCraftRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject", AutoCreateRefTerm = "Message"))
	static FPGXCraftingResult CompleteCraft(const UObject* WorldContextObject, FPGXCraftJobHandle Handle, const FString& Message);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject", AutoCreateRefTerm = "Message"))
	static FPGXCraftingResult CancelCraft(const UObject* WorldContextObject, FPGXCraftJobHandle Handle, const FString& Message);

	UFUNCTION(BlueprintCallable, Category = "PGX|Crafting", meta = (WorldContext = "WorldContextObject", AutoCreateRefTerm = "Message"))
	static FPGXCraftingResult FailCraft(const UObject* WorldContextObject, FPGXCraftJobHandle Handle, const FString& Message);

	UFUNCTION(BlueprintPure, Category = "PGX|Crafting|Query")
	static bool IsValidJobHandle(const FPGXCraftJobHandle& Handle);

	UFUNCTION(BlueprintPure, Category = "PGX|Crafting|Query")
	static FPGXValidationResult ResultToValidationResult(const FPGXCraftingResult& Result);
};

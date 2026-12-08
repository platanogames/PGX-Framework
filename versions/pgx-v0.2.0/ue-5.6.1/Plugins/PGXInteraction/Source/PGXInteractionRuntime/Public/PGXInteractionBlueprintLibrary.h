// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXInteractionTypes.h"
#include "PGXInteractionBlueprintLibrary.generated.h"

class AActor;
class UPGXInteractionComponent;
class UPGXInteractionCondition;

/**
 * EN: Blueprint helper library for PGXInteraction operations.
 * ES: Libreria Blueprint para operaciones de PGXInteraction.
 */
UCLASS()
class PGXINTERACTIONRUNTIME_API UPGXInteractionBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	static FPGXInteractionResult RegisterTarget(
		UPGXInteractionComponent* Component,
		AActor* TargetActor,
		UPARAM(meta = (Categories = "PGX.Interaction.Target")) FGameplayTag TargetTag,
		FText PromptText,
		int32 Priority = 0);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	static FPGXInteractionResult UnregisterTarget(UPGXInteractionComponent* Component, FPGXInteractionHandle TargetHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	static FPGXInteractionResult BeginInteraction(
		UPGXInteractionComponent* Component,
		FPGXInteractionHandle TargetHandle,
		UPARAM(meta = (Categories = "PGX.Interaction.Action")) FGameplayTag ActionTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	static FPGXInteractionResult BeginInteractionRequest(UPGXInteractionComponent* Component, const FPGXInteractionActionRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	static FPGXInteractionResult CompleteInteraction(UPGXInteractionComponent* Component, FPGXInteractionHandle ActionHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	static FPGXInteractionResult CancelInteraction(UPGXInteractionComponent* Component, FPGXInteractionHandle ActionHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction|Query")
	static FPGXInteractionQueryResult QueryBestTargetFromOwner(UPGXInteractionComponent* Component, float MaxRange = -1.0f, bool bRequireInteractableInterface = true);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction|Query")
	static FPGXInteractionQueryResult UpdateFocus(UPGXInteractionComponent* Component, float MaxRange = -1.0f, bool bRequireInteractableInterface = true);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction|Prompt")
	static FPGXInteractionQueryResult BuildPromptSnapshot(
		UPGXInteractionComponent* Component,
		FPGXInteractionHandle TargetHandle,
		UPARAM(meta = (Categories = "PGX.Interaction.Action")) FGameplayTag ActionTag,
		float Distance = 0.0f);

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction|Query")
	static TArray<FPGXInteractableTarget> GetTargetsSnapshot(const UPGXInteractionComponent* Component);

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction|Debug")
	static TArray<FPGXInteractionRecord> GetInteractionRecordsSnapshot(const UPGXInteractionComponent* Component);

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction|Query")
	static FPGXValidationResult ResultToValidationResult(const FPGXInteractionResult& Result);
};

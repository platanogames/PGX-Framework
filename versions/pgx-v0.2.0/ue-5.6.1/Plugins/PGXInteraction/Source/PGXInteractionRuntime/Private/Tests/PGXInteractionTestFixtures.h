// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PGXInteractable.h"
#include "PGXInteractionCondition.h"
#include "PGXInteractionTestFixtures.generated.h"

class UPGXInteractionComponent;

UCLASS(NotPlaceable, NotBlueprintable, Hidden, Transient)
class APGXInteractionTestActor : public AActor, public IPGXInteractable
{
	GENERATED_BODY()

public:
	APGXInteractionTestActor();

	UPROPERTY()
	bool bAllowInteract = true;

	UPROPERTY()
	bool bCompleteOnInteract = false;

	UPROPERTY()
	int32 InteractCallCount = 0;

	UPROPERTY()
	TObjectPtr<AActor> LastInteractor = nullptr;

	UPROPERTY()
	FText InterfacePromptText;

	UPROPERTY()
	TObjectPtr<UPGXInteractionComponent> ReentrantComponent = nullptr;

	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual FText GetInteractionPromptText_Implementation() const override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
};

UCLASS(NotPlaceable, NotBlueprintable, Hidden, Transient)
class UPGXInteractionTestCondition : public UPGXInteractionCondition
{
	GENERATED_BODY()

public:
	UPROPERTY()
	bool bShouldPass = true;

	UPROPERTY()
	FGameplayTag ExpectedActionTag;

	UPROPERTY()
	mutable int32 EvaluationCount = 0;

	virtual bool EvaluateCondition_Implementation(AActor* Interactor) const override;
	virtual bool EvaluateConditionForTarget_Implementation(AActor* Interactor, AActor* TargetActor, FGameplayTag ActionTag) const override;
};

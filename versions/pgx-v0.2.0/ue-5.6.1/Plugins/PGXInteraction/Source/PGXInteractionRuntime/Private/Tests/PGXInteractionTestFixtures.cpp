// Copyright PGX Framework. All Rights Reserved.

#include "Tests/PGXInteractionTestFixtures.h"

#include "Components/SceneComponent.h"
#include "PGXInteractionComponent.h"

APGXInteractionTestActor::APGXInteractionTestActor()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
}

void APGXInteractionTestActor::OnInteract_Implementation(AActor* Interactor)
{
	++InteractCallCount;
	LastInteractor = Interactor;

	if (bCompleteOnInteract && IsValid(ReentrantComponent))
	{
		for (const FPGXInteractionRecord& Record : ReentrantComponent->GetInteractionRecordsSnapshot())
		{
			if (Record.State == EPGXInteractionActionState::Started)
			{
				ReentrantComponent->CompleteInteraction(Record.ActionHandle);
				break;
			}
		}
	}
}

FText APGXInteractionTestActor::GetInteractionPromptText_Implementation() const
{
	return InterfacePromptText;
}

bool APGXInteractionTestActor::CanInteract_Implementation(AActor* Interactor) const
{
	return bAllowInteract && IsValid(Interactor);
}

bool UPGXInteractionTestCondition::EvaluateCondition_Implementation(AActor* Interactor) const
{
	++EvaluationCount;
	return bShouldPass && IsValid(Interactor);
}

bool UPGXInteractionTestCondition::EvaluateConditionForTarget_Implementation(AActor* Interactor, AActor* TargetActor, FGameplayTag ActionTag) const
{
	++EvaluationCount;
	if (!bShouldPass || !IsValid(Interactor) || !IsValid(TargetActor))
	{
		return false;
	}
	if (ExpectedActionTag.IsValid() && ActionTag != ExpectedActionTag)
	{
		return false;
	}
	return true;
}

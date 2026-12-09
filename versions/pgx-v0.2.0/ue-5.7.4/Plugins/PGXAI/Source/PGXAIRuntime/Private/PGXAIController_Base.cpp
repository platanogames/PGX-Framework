// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAIController_Base.h"
#include "BrainComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "PGXAISubsystem.h"

APGXAIController_Base::APGXAIController_Base()
{
}

void APGXAIController_Base::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindTrackedPawn();
	StopActiveAIAndUnregister(TEXT("EndPlay"));
	Super::EndPlay(EndPlayReason);
}

void APGXAIController_Base::OnPossess(APawn* InPawn)
{
	UnbindTrackedPawn();
	Super::OnPossess(InPawn);
	if (IsValid(InPawn) && GetPawn() == InPawn)
	{
		TrackedPawn = InPawn;
		InPawn->OnDestroyed.AddUniqueDynamic(this, &APGXAIController_Base::OnTrackedPawnDestroyed);
	}
}

void APGXAIController_Base::OnUnPossess()
{
	UnbindTrackedPawn();
	if (UBrainComponent* Brain = GetBrainComponent())
	{
		Brain->StopLogic(TEXT("UnPossess"));
	}
	Super::OnUnPossess();
}

void APGXAIController_Base::ActivateFromPool()
{
	SetActorTickEnabled(true);
}

void APGXAIController_Base::DeactivateToPool()
{
	UnbindTrackedPawn();
	StopActiveAIAndUnregister(TEXT("DeactivatedToPool"));
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	UnPossess();
	SetActorTickEnabled(false);
}

void APGXAIController_Base::ResetForPool()
{
	DeactivateToPool();
}

void APGXAIController_Base::OnTrackedPawnDestroyed(AActor* DestroyedActor)
{
	if (TrackedPawn.Get() == DestroyedActor)
	{
		UnbindTrackedPawn();
		if (UBrainComponent* Brain = GetBrainComponent())
		{
			Brain->StopLogic(TEXT("PossessedPawnDestroyed"));
		}
		StopMovement();
		ClearFocus(EAIFocusPriority::Gameplay);
		UnPossess();
	}
}

void APGXAIController_Base::UnbindTrackedPawn()
{
	if (APawn* ActivePawn = TrackedPawn.Get())
	{
		ActivePawn->OnDestroyed.RemoveDynamic(this, &APGXAIController_Base::OnTrackedPawnDestroyed);
	}
	TrackedPawn.Reset();
}

void APGXAIController_Base::StopActiveAIAndUnregister(const TCHAR* Reason)
{
	if (UBrainComponent* Brain = GetBrainComponent())
	{
		Brain->StopLogic(Reason);
	}

	if (UWorld* World = GetWorld())
	{
		if (UPGXAISubsystem* AISubsystem = World->GetSubsystem<UPGXAISubsystem>())
		{
			const TArray<FPGXAIAgentHandle> Agents = AISubsystem->GetAgentSnapshot();
			for (const FPGXAIAgentHandle& Handle : Agents)
			{
				if (Handle.Controller.Get() == this)
				{
					AISubsystem->UnregisterAgent(Handle);
					break;
				}
			}
		}
	}
}

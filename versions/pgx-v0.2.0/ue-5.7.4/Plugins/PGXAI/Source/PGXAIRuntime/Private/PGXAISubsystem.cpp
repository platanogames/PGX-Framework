// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAISubsystem.h"
#include "PGXAIRuntime.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BrainComponent.h"
#include "Engine/World.h"
#include "Subsystems/PGXLogSubsystem.h"
#include "HAL/PlatformTime.h"

#include <limits>

void UPGXAISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	NextAgentId = 1;
	AgentRegistry.Reset();
	BehaviorTreeRunRegistry.Reset();
#if WITH_DEV_AUTOMATION_TESTS
	bForceNextBehaviorTreeRunResultForTesting = false;
	bForcedNextBehaviorTreeRunResultForTesting = false;
#endif

	PGX_LOG_INFO(LogPGXAI, TEXT("UPGXAISubsystem: Initialized (world: %s)"),
		GetWorld() ? *GetWorld()->GetName() : TEXT("<null>"));
}

void UPGXAISubsystem::Deinitialize()
{
	const int32 LeakedAgents = AgentRegistry.Num();
	if (LeakedAgents > 0)
	{
		PGX_LOG_WARNING(LogPGXAI,
			TEXT("UPGXAISubsystem: Deinitialize with %d agent(s) still registered. Owners should unregister during their EndPlay."),
			LeakedAgents);
	}

	for (const TPair<int32, FPGXAIAgentHandle>& Pair : AgentRegistry)
	{
		if (AAIController* Controller = Pair.Value.Controller.Get())
		{
			Controller->OnDestroyed.RemoveDynamic(this, &UPGXAISubsystem::OnTrackedControllerDestroyed);
			if (UBrainComponent* Brain = Controller->GetBrainComponent())
			{
				Brain->StopLogic(TEXT("AISubsystemDeinitialize"));
			}
		}
	}

	AgentRegistry.Reset();
	BehaviorTreeRunRegistry.Reset();
	NextAgentId = 1;
#if WITH_DEV_AUTOMATION_TESTS
	bForceNextBehaviorTreeRunResultForTesting = false;
	bForcedNextBehaviorTreeRunResultForTesting = false;
#endif

	PGX_LOG_INFO(LogPGXAI, TEXT("UPGXAISubsystem: Deinitialized"));

	Super::Deinitialize();
}

bool UPGXAISubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	if (!IsValid(World) || World->bIsTearingDown)
	{
		return false;
	}

	if (World->WorldType == EWorldType::EditorPreview
		|| World->WorldType == EWorldType::GamePreview
		|| World->WorldType == EWorldType::Inactive)
	{
		return false;
	}

	return true;
}

// ============================================================================
// Agent Registry (agent registry baseline)
// ============================================================================

FPGXAIResult UPGXAISubsystem::ValidateControllerForRegistration(AAIController* Controller) const
{
	if (!IsValid(Controller)
		|| Controller->IsActorBeingDestroyed()
		|| Controller->HasAnyFlags(RF_BeginDestroyed | RF_FinishDestroyed))
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidInput,
			TEXT("ValidateControllerForRegistration: Controller is null/invalid/destroying"));
	}

	UWorld* SubsystemWorld = GetWorld();
	UWorld* ControllerWorld = Controller->GetWorld();
	if (!SubsystemWorld || SubsystemWorld->bIsTearingDown || !ControllerWorld || ControllerWorld->bIsTearingDown)
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidWorld,
			TEXT("ValidateControllerForRegistration: Controller or subsystem world is invalid"));
	}

	if (ControllerWorld != SubsystemWorld)
	{
		PGX_LOG_WARNING(LogPGXAI, TEXT("UPGXAISubsystem::ValidateControllerForRegistration - world mismatch (controller=%s subsystem=%s)"),
			*ControllerWorld->GetName(), *SubsystemWorld->GetName());
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidWorld,
			FString::Printf(TEXT("Controller world '%s' does not match subsystem world '%s'"),
				*ControllerWorld->GetName(), *SubsystemWorld->GetName()));
	}

	return FPGXAIResult::MakeSuccess();
}

FPGXAIAgentHandle UPGXAISubsystem::RegisterAgent(AAIController* Controller, FPGXAIResult& OutResult)
{
	OutResult = ValidateControllerForRegistration(Controller);
	if (!OutResult.bSucceeded)
	{
		return FPGXAIAgentHandle();
	}

	// EN: Idempotency - return existing handle if this controller is already registered.
	// ES: Idempotencia - retornar handle existente si el controller ya esta registrado.
	for (const TPair<int32, FPGXAIAgentHandle>& Pair : AgentRegistry)
	{
		if (Pair.Value.Controller.Get() == Controller)
		{
			OutResult = FPGXAIResult::MakeSuccess();
			return Pair.Value;
		}
	}

	int32 AssignedId = NextAgentId;
	if (AssignedId <= 0 || AgentRegistry.Contains(AssignedId))
	{
		AssignedId = 1;
		while (AssignedId < std::numeric_limits<int32>::max() && AgentRegistry.Contains(AssignedId))
		{
			++AssignedId;
		}
		if (AgentRegistry.Contains(AssignedId))
		{
			OutResult = FPGXAIResult::MakeFailure(EPGXAIResultCode::Failure, TEXT("RegisterAgent: Agent id space exhausted."));
			return FPGXAIAgentHandle();
		}
	}
	NextAgentId = (AssignedId < std::numeric_limits<int32>::max()) ? (AssignedId + 1) : 1;

	FPGXAIAgentHandle NewHandle;
	NewHandle.AgentId = AssignedId;
	NewHandle.Controller = Controller;

	AgentRegistry.Add(NewHandle.AgentId, NewHandle);
	Controller->OnDestroyed.AddUniqueDynamic(this, &UPGXAISubsystem::OnTrackedControllerDestroyed);
	OutResult = FPGXAIResult::MakeSuccess();

	PGX_LOG_INFO(LogPGXAI, TEXT("UPGXAISubsystem::RegisterAgent - id=%d, controller=%s"),
		NewHandle.AgentId, *Controller->GetName());

	return NewHandle;
}

FPGXAIResult UPGXAISubsystem::UnregisterAgent(const FPGXAIAgentHandle& Handle)
{
	if (!Handle.IsValid())
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidInput,
			TEXT("UnregisterAgent: Handle is invalid (AgentId<=0)"));
	}

	const FPGXAIAgentHandle* Existing = AgentRegistry.Find(Handle.AgentId);
	if (!Existing)
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::NotFound,
			FString::Printf(TEXT("UnregisterAgent: AgentId=%d not registered"), Handle.AgentId));
	}

	if (Handle.Controller.IsValid() && Existing->Controller.IsValid() && Handle.Controller != Existing->Controller)
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidWorld,
			FString::Printf(TEXT("UnregisterAgent: Handle controller mismatch for AgentId=%d"), Handle.AgentId));
	}

	if (AAIController* Controller = Existing->Controller.Get())
	{
		Controller->OnDestroyed.RemoveDynamic(this, &UPGXAISubsystem::OnTrackedControllerDestroyed);
		if (UBrainComponent* Brain = Controller->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("AgentUnregistered"));
		}
	}

	AgentRegistry.Remove(Handle.AgentId);
	BehaviorTreeRunRegistry.Remove(Handle.AgentId);

	PGX_LOG_INFO(LogPGXAI, TEXT("UPGXAISubsystem::UnregisterAgent - id=%d"), Handle.AgentId);

	return FPGXAIResult::MakeSuccess();
}

TArray<FPGXAIAgentHandle> UPGXAISubsystem::GetAgentSnapshot() const
{
	TArray<FPGXAIAgentHandle> Snapshot;
	Snapshot.Reserve(AgentRegistry.Num());
	UWorld* SubsystemWorld = GetWorld();
	for (const TPair<int32, FPGXAIAgentHandle>& Pair : AgentRegistry)
	{
		// EN: Filter stale or destroying entries at snapshot time.
		// ES: Filtrar entradas stale o en destruccion al momento del snapshot.
		AAIController* Controller = Pair.Value.Controller.Get();
		if (IsValid(Controller)
			&& !Controller->IsActorBeingDestroyed()
			&& (!SubsystemWorld || Controller->GetWorld() == SubsystemWorld))
		{
			Snapshot.Add(Pair.Value);
		}
	}
	Snapshot.Sort([](const FPGXAIAgentHandle& A, const FPGXAIAgentHandle& B)
	{
		return A.AgentId < B.AgentId;
	});
	return Snapshot;
}

bool UPGXAISubsystem::FindAgent(int32 AgentId, FPGXAIAgentHandle& OutHandle) const
{
	const FPGXAIAgentHandle* Found = AgentRegistry.Find(AgentId);
	AAIController* Controller = Found ? Found->Controller.Get() : nullptr;
	if (Found && IsValid(Controller) && !Controller->IsActorBeingDestroyed())
	{
		OutHandle = *Found;
		return true;
	}
	OutHandle = FPGXAIAgentHandle();
	return false;
}


FPGXAIResult UPGXAISubsystem::TryRunBehaviorTreeForAgent(const FPGXAIAgentHandle& Handle, UBehaviorTree* BehaviorTree)
{
	if (!Handle.IsValid())
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidInput,
			TEXT("TryRunBehaviorTreeForAgent: Handle is invalid"));
	}

	FPGXAIAgentHandle RegisteredHandle;
	if (!FindAgent(Handle.AgentId, RegisteredHandle))
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::NotFound,
			FString::Printf(TEXT("TryRunBehaviorTreeForAgent: AgentId=%d not registered"), Handle.AgentId));
	}

	if (Handle.Controller.IsValid() && Handle.Controller != RegisteredHandle.Controller)
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidWorld,
			FString::Printf(TEXT("TryRunBehaviorTreeForAgent: AgentId=%d handle controller mismatch"), Handle.AgentId));
	}

	AAIController* Controller = RegisteredHandle.Controller.Get();
	if (!IsValid(Controller) || Controller->IsActorBeingDestroyed())
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::NotFound,
			FString::Printf(TEXT("TryRunBehaviorTreeForAgent: AgentId=%d controller is stale"), Handle.AgentId));
	}

	if (Controller->GetWorld() != GetWorld())
	{
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::InvalidWorld,
			TEXT("TryRunBehaviorTreeForAgent: Controller world does not match subsystem world."));
	}

	const double CurrentTimestamp = GetWorld() ? GetWorld()->GetTimeSeconds() : FPlatformTime::Seconds();

	if (!IsValid(BehaviorTree))
	{
		const FString DiagMsg = TEXT("BehaviorTree asset is null/invalid.");
		if (!BehaviorTreeRunRegistry.Contains(Handle.AgentId))
		{
			FPGXAIBehaviorTreeRunStatus Status;
			Status.AgentHandle = RegisteredHandle;
			Status.bRunAttempted = false;
			Status.bRunSucceeded = false;
			Status.LastResultCode = EPGXAIResultCode::BehaviorTreeUnavailable;
			Status.DiagnosticMessage = DiagMsg;
			Status.Timestamp = CurrentTimestamp;
			BehaviorTreeRunRegistry.Add(Handle.AgentId, Status);
		}
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::BehaviorTreeUnavailable, DiagMsg);
	}

	bool bRunSucceeded = false;
#if WITH_DEV_AUTOMATION_TESTS
	if (bForceNextBehaviorTreeRunResultForTesting)
	{
		bRunSucceeded = bForcedNextBehaviorTreeRunResultForTesting;
		bForceNextBehaviorTreeRunResultForTesting = false;
		bForcedNextBehaviorTreeRunResultForTesting = false;
	}
	else
#endif
	{
		bRunSucceeded = Controller->RunBehaviorTree(BehaviorTree);
	}

	FPGXAIBehaviorTreeRunStatus Status;
	Status.AgentHandle = RegisteredHandle;
	Status.BehaviorTree = BehaviorTree;
	Status.bRunAttempted = true;
	Status.bRunSucceeded = bRunSucceeded;
	Status.LastResultCode = bRunSucceeded ? EPGXAIResultCode::Success : EPGXAIResultCode::BehaviorTreeRunFailed;
	Status.DiagnosticMessage = bRunSucceeded ? TEXT("BehaviorTree run accepted.") : TEXT("AIController::RunBehaviorTree failed.");
	Status.Timestamp = CurrentTimestamp;
	BehaviorTreeRunRegistry.Add(Handle.AgentId, Status);

	if (!bRunSucceeded)
	{
		PGX_LOG_WARNING(LogPGXAI, TEXT("UPGXAISubsystem::TryRunBehaviorTreeForAgent - RunBehaviorTree failed (id=%d, bt=%s)"),
			Handle.AgentId, *GetNameSafe(BehaviorTree));
		return FPGXAIResult::MakeFailure(EPGXAIResultCode::BehaviorTreeRunFailed, Status.DiagnosticMessage);
	}

	PGX_LOG_INFO(LogPGXAI, TEXT("UPGXAISubsystem::TryRunBehaviorTreeForAgent - id=%d, bt=%s"),
		Handle.AgentId, *GetNameSafe(BehaviorTree));
	return FPGXAIResult::MakeSuccess();
}

bool UPGXAISubsystem::GetBehaviorTreeRunStatus(const FPGXAIAgentHandle& Handle, FPGXAIBehaviorTreeRunStatus& OutStatus) const
{
	if (!Handle.IsValid())
	{
		OutStatus = FPGXAIBehaviorTreeRunStatus();
		return false;
	}

	FPGXAIAgentHandle RegisteredHandle;
	if (!FindAgent(Handle.AgentId, RegisteredHandle))
	{
		OutStatus = FPGXAIBehaviorTreeRunStatus();
		return false;
	}

	if (Handle.Controller.IsValid() && Handle.Controller != RegisteredHandle.Controller)
	{
		OutStatus = FPGXAIBehaviorTreeRunStatus();
		return false;
	}

	const FPGXAIBehaviorTreeRunStatus* Found = BehaviorTreeRunRegistry.Find(Handle.AgentId);
	if (!Found)
	{
		OutStatus = FPGXAIBehaviorTreeRunStatus();
		return false;
	}

	OutStatus = *Found;
	return true;
}

int32 UPGXAISubsystem::CleanupStaleAgents()
{
	int32 RemovedCount = 0;
	UWorld* SubsystemWorld = GetWorld();
	for (auto It = AgentRegistry.CreateIterator(); It; ++It)
	{
		AAIController* Controller = It.Value().Controller.Get();
		const bool bStale = !IsValid(Controller)
			|| Controller->IsActorBeingDestroyed()
			|| (SubsystemWorld && Controller->GetWorld() != SubsystemWorld);
		if (bStale)
		{
			if (IsValid(Controller))
			{
				Controller->OnDestroyed.RemoveDynamic(this, &UPGXAISubsystem::OnTrackedControllerDestroyed);
				if (UBrainComponent* Brain = Controller->GetBrainComponent())
				{
					Brain->StopLogic(TEXT("AgentCleanedUp"));
				}
			}
			BehaviorTreeRunRegistry.Remove(It.Key());
			It.RemoveCurrent();
			++RemovedCount;
		}
	}
	return RemovedCount;
}

void UPGXAISubsystem::OnTrackedControllerDestroyed(AActor* DestroyedActor)
{
	AAIController* DestroyedController = Cast<AAIController>(DestroyedActor);
	if (!DestroyedController)
	{
		return;
	}

	for (auto It = AgentRegistry.CreateIterator(); It; ++It)
	{
		if (It.Value().Controller.Get() == DestroyedController)
		{
			DestroyedController->OnDestroyed.RemoveDynamic(this, &UPGXAISubsystem::OnTrackedControllerDestroyed);
			if (UBrainComponent* Brain = DestroyedController->GetBrainComponent())
			{
				Brain->StopLogic(TEXT("ControllerDestroyed"));
			}
			BehaviorTreeRunRegistry.Remove(It.Key());
			It.RemoveCurrent();
			break;
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
void UPGXAISubsystem::SetForceNextBehaviorTreeRunResultForTesting(bool bInForce, bool bInResult)
{
	bForceNextBehaviorTreeRunResultForTesting = bInForce;
	bForcedNextBehaviorTreeRunResultForTesting = bInResult;
}
#endif

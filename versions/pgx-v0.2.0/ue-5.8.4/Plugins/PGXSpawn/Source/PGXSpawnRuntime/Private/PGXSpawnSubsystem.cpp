// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnSubsystem.h"

#include "Components/ActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/MovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Interfaces/PGXPoolable.h"
#include "Logging/PGXLogMacros.h"
#include "Messages/PGXMessageSubsystem.h"
#include "NativeGameplayTags.h"
#include "PGXSpawnConfig.h"
#include "PGXSpawnPoint.h"
#include "PGXSpawnRuntime.h"
#include "PGXSpawnSettings.h"
#include "PGXSpawnVolume.h"
#include "PGXWaveDefinition.h"
#include "TimerManager.h"
#include "Utils/PGXConfigResolution.h"

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Spawn_Condition_PlayerDistance, "PGX.Spawn.Condition.PlayerDistance");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Spawn_Condition_MaxConcurrent, "PGX.Spawn.Condition.MaxConcurrent");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Spawn_Condition_TimeOfDay, "PGX.Spawn.Condition.TimeOfDay");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Spawn_Condition_GameplayTag, "PGX.Spawn.Condition.GameplayTag");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Spawn_Event_Changed, "PGX.Spawn.Event.Changed");
}

bool UPGXSpawnSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	if (!World)
	{
		return false;
	}

	if (World->WorldType == EWorldType::Editor
		|| World->WorldType == EWorldType::EditorPreview
		|| World->WorldType == EWorldType::Inactive)
	{
		return false;
	}

	return true;
}

void UPGXSpawnSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	bIsDeinitializing = false;
	bBudgetWarningActive = false;
	bUpdatingBudget = false;
	PeakConcurrentActors = 0;

	if (const UPGXSpawnSettings* Settings = GetDefault<UPGXSpawnSettings>())
	{
		if (UPGXSpawnConfig* Resolved = PGX::ResolveSingleConfig<UPGXSpawnConfig>(Settings->ActiveConfig, TEXT("Spawn")))
		{
			if (Resolved->IsConfigValid())
			{
				SpawnConfig = Resolved;
			}
			else
			{
				UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: Resolved ActiveConfig failed validation; falling back to transient defaults."));
			}
		}
	}

	if (!SpawnConfig)
	{
		SpawnConfig = NewObject<UPGXSpawnConfig>(this, UPGXSpawnConfig::StaticClass(), NAME_None, RF_Transient);
	}

	SpawnRecords.Reset();
	LastCleanedSpawnRecords.Reset();
	ActiveWaves.Reset();
	ObjectPoolBuckets.Reset();
	LiveManagedActors.Reset();
	RegisteredVolumes.Reset();
}

void UPGXSpawnSubsystem::Deinitialize()
{
	bIsDeinitializing = true;

	UWorld* World = GetWorld();
	const bool bWorldTearingDown = !IsValid(World) || World->bIsTearingDown || World->IsBeingCleanedUp();
	if (IsValid(World) && !bWorldTearingDown)
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		for (FPGXSpawnWaveRuntimeState& Wave : ActiveWaves)
		{
			TimerManager.ClearTimer(Wave.TimerHandle);
		}
	}
	ActiveWaves.Reset();

	TArray<FPGXSpawnPoolClassBucket> PoolToCleanup = MoveTemp(ObjectPoolBuckets);
	ObjectPoolBuckets.Reset();
	if (!bWorldTearingDown)
	{
		for (FPGXSpawnPoolClassBucket& Bucket : PoolToCleanup)
		{
			for (FPGXSpawnPooledActorEntry& Entry : Bucket.Entries)
			{
				if (AActor* Actor = Entry.Actor.Get(); IsValid(Actor) && !Actor->IsActorBeingDestroyed())
				{
					Actor->Destroy();
				}
			}
		}
	}

	for (const FPGXSpawnTrackedActor& Tracked : LiveManagedActors)
	{
		if (AActor* Actor = Tracked.Actor.Get(); IsValid(Actor))
		{
			Actor->OnDestroyed.RemoveDynamic(this, &UPGXSpawnSubsystem::HandleManagedActorDestroyed);
		}
	}
	LiveManagedActors.Reset();
	RegisteredVolumes.Reset();
	SpawnRecords.Reset();
	LastCleanedSpawnRecords.Reset();
	SpawnConfig = nullptr;

	Super::Deinitialize();
}

const UPGXSpawnConfig* UPGXSpawnSubsystem::GetEffectiveConfig() const
{
	return SpawnConfig ? SpawnConfig.Get() : GetDefault<UPGXSpawnConfig>();
}

double UPGXSpawnSubsystem::GetCurrentTimestampSeconds() const
{
	if (const UWorld* World = GetWorld())
	{
		return World->GetTimeSeconds();
	}
	return FPlatformTime::Seconds();
}

bool UPGXSpawnSubsystem::IsValidSpawnTransform(const FTransform& Transform)
{
	if (Transform.ContainsNaN())
	{
		return false;
	}

	const FVector Location = Transform.GetLocation();
	if (!FMath::IsFinite(Location.X) || !FMath::IsFinite(Location.Y) || !FMath::IsFinite(Location.Z))
	{
		return false;
	}

	const FVector Scale = Transform.GetScale3D();
	if (!FMath::IsFinite(Scale.X) || !FMath::IsFinite(Scale.Y) || !FMath::IsFinite(Scale.Z)
		|| FMath::IsNearlyZero(Scale.X) || FMath::IsNearlyZero(Scale.Y) || FMath::IsNearlyZero(Scale.Z))
	{
		return false;
	}

	const FQuat Rotation = Transform.GetRotation();
	if (Rotation.ContainsNaN()
		|| !FMath::IsFinite(Rotation.X) || !FMath::IsFinite(Rotation.Y)
		|| !FMath::IsFinite(Rotation.Z) || !FMath::IsFinite(Rotation.W)
		|| Rotation.SizeSquared() <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	return true;
}

FPGXSpawnResult UPGXSpawnSubsystem::ValidateSpawnRequest(const FPGXSpawnRequest& Request) const
{
	UClass* SpawnClass = Request.SpawnClass.Get();
	if (!SpawnClass)
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: request rejected because SpawnClass is missing"));
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidSpawnClass, EPGXSpawnRequestStatus::Failed, TEXT("Spawn class is missing."));
	}

	if (!SpawnClass->IsChildOf(AActor::StaticClass()) || SpawnClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: request rejected because SpawnClass '%s' is not spawnable"), *GetNameSafe(SpawnClass));
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidSpawnClass, EPGXSpawnRequestStatus::Failed, TEXT("Spawn class is not a concrete actor class."));
	}

	if (!IsValidSpawnTransform(Request.Transform))
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: request rejected because Transform is invalid"));
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidTransform, EPGXSpawnRequestStatus::Failed, TEXT("Spawn transform is invalid."));
	}

	const UPGXSpawnConfig* ActiveCfg = GetEffectiveConfig();
	if (ActiveCfg && ActiveCfg->GlobalConditions.Num() > 0)
	{
		if (!EvaluateConditions(Request, ActiveCfg->GlobalConditions))
		{
			UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: request rejected because GlobalConditions evaluation failed for class '%s'"),
				*SpawnClass->GetName());
			return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidRequest, EPGXSpawnRequestStatus::Failed, TEXT("Spawn condition evaluation failed."));
		}
	}

	if (GetActiveSpawnCount() >= GetMaxConcurrentSpawnBudget())
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: request rejected because active spawn budget is exhausted"));
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::BudgetExceeded, EPGXSpawnRequestStatus::Failed, TEXT("Spawn budget exhausted."));
	}

	return FPGXSpawnResult::Success(FPGXSpawnRequestHandle(), EPGXSpawnRequestStatus::Queued, nullptr, TEXT("Spawn request validated."));
}

FPGXSpawnResult UPGXSpawnSubsystem::ExecuteSpawnRequest(const FPGXSpawnRequest& Request)
{
	if (bIsDeinitializing)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("Spawn subsystem is deinitializing."));
	}

	const FPGXSpawnResult ValidationResult = ValidateSpawnRequest(Request);
	if (!ValidationResult.bSuccess)
	{
		return ValidationResult;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World) || World->bIsTearingDown || World->IsBeingCleanedUp())
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: ExecuteSpawnRequest rejected because world is invalid or tearing down."));
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("Spawn world is invalid or tearing down."));
	}

	AActor* PooledActor = AcquireFromPool(Request.SpawnClass, Request.Transform);
	if (PooledActor)
	{
		UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: ExecuteSpawnRequest reused pooled actor '%s' for class '%s'"),
			*PooledActor->GetName(), *Request.SpawnClass->GetName());

		const FPGXSpawnResult RegisterResult = RegisterSpawnRecord(Request, PooledActor);
		if (RegisterResult.bSuccess)
		{
			TrackManagedActor(PooledActor, Request.SourceTag);
			const FPGXSpawnResult CompleteResult = CompleteSpawnRecord(RegisterResult.Handle, EPGXSpawnResultCode::Success, PooledActor, TEXT("Spawn from pool (reused)."));
			OnActorSpawned.Broadcast(CompleteResult);
			return CompleteResult;
		}

		ReleaseToPool(PooledActor);
		return RegisterResult;
	}

	const FPGXSpawnResult Result = ExecuteSpawnRequestInWorld(World, Request);
	if (Result.bSuccess)
	{
		OnActorSpawned.Broadcast(Result);
	}
	return Result;
}

FPGXSpawnResult UPGXSpawnSubsystem::RegisterSpawnRecord(const FPGXSpawnRequest& Request, AActor* SpawnedActor)
{
	const FPGXSpawnResult ValidationResult = ValidateSpawnRequest(Request);
	if (!ValidationResult.bSuccess)
	{
		return ValidationResult;
	}

	const FPGXSpawnRequestHandle Handle = FPGXSpawnRequestHandle::NewHandle();
	FPGXSpawnRecord Record;
	Record.Handle = Handle;
	Record.Request = Request;
	Record.Status = EPGXSpawnRequestStatus::Running;
	Record.ResultCode = EPGXSpawnResultCode::Success;
	Record.SpawnedActor = SpawnedActor;
	Record.Message = SpawnedActor ? TEXT("Spawn actor registered.") : TEXT("Spawn request registered.");
	Record.CreatedTimeSeconds = GetCurrentTimestampSeconds();
	AppendLifecycleEvent(Record, EPGXSpawnLifecycleEventType::Requested, EPGXSpawnResultCode::Success, TEXT("Spawn request registered."));
	if (IsValid(SpawnedActor))
	{
		AppendLifecycleEvent(Record, EPGXSpawnLifecycleEventType::Spawned, EPGXSpawnResultCode::Success, TEXT("Spawn actor attached to record."));
	}
	SpawnRecords.Add(Handle.Id, Record);
	UpdateBudgetTracking();
	BroadcastSpawnEvent(Record);

	return FPGXSpawnResult::Success(Handle, Record.Status, SpawnedActor, Record.Message);
}

FPGXSpawnResult UPGXSpawnSubsystem::CompleteSpawnRecord(FPGXSpawnRequestHandle Handle, EPGXSpawnResultCode ResultCode, AActor* SpawnedActor, FString Message)
{
	if (!Handle.IsValid())
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::RecordNotFound, EPGXSpawnRequestStatus::Failed, TEXT("Spawn handle is invalid."), Handle);
	}

	FPGXSpawnRecord* Record = SpawnRecords.Find(Handle.Id);
	if (!Record)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::RecordNotFound, EPGXSpawnRequestStatus::Failed, TEXT("Spawn record was not found."), Handle);
	}

	if (!IsRecordActive(*Record))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::AlreadyCompleted, Record->Status, TEXT("Spawn record is already inactive."), Handle);
	}

	Record->ResultCode = ResultCode;
	Record->Status = (ResultCode == EPGXSpawnResultCode::Success) ? EPGXSpawnRequestStatus::Completed : EPGXSpawnRequestStatus::Failed;
	if (ResultCode == EPGXSpawnResultCode::Success)
	{
		Record->SpawnedActor = SpawnedActor ? SpawnedActor : Record->SpawnedActor;
	}
	else
	{
		Record->SpawnedActor.Reset();
	}
	Record->Message = Message.IsEmpty() ? TEXT("Spawn record completed.") : MoveTemp(Message);
	Record->CompletedTimeSeconds = GetCurrentTimestampSeconds();
	AppendLifecycleEvent(*Record,
		Record->Status == EPGXSpawnRequestStatus::Completed ? EPGXSpawnLifecycleEventType::Completed : EPGXSpawnLifecycleEventType::Failed,
		ResultCode,
		Record->Message);

	const FPGXSpawnRecord Snapshot = *Record;
	EnforceResolvedHistoryLimit();
	UpdateBudgetTracking();
	BroadcastSpawnEvent(Snapshot);

	if (Snapshot.Status == EPGXSpawnRequestStatus::Completed)
	{
		return FPGXSpawnResult::Success(Handle, Snapshot.Status, Snapshot.SpawnedActor.Get(), Snapshot.Message);
	}
	return FPGXSpawnResult::Failure(ResultCode, Snapshot.Status, Snapshot.Message, Handle);
}

FPGXSpawnResult UPGXSpawnSubsystem::CancelSpawnRecord(FPGXSpawnRequestHandle Handle, FString Message)
{
	if (!Handle.IsValid())
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::RecordNotFound, EPGXSpawnRequestStatus::Failed, TEXT("Spawn handle is invalid."), Handle);
	}

	FPGXSpawnRecord* Record = SpawnRecords.Find(Handle.Id);
	if (!Record)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::RecordNotFound, EPGXSpawnRequestStatus::Failed, TEXT("Spawn record was not found."), Handle);
	}

	if (!IsRecordActive(*Record))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::AlreadyCompleted, Record->Status, TEXT("Spawn record is already inactive."), Handle);
	}

	if (AActor* AttachedActor = Record->SpawnedActor.Get())
	{
		UntrackManagedActor(AttachedActor);
	}
	Record->SpawnedActor.Reset();
	Record->Status = EPGXSpawnRequestStatus::Cancelled;
	Record->ResultCode = EPGXSpawnResultCode::Success;
	Record->Message = Message.IsEmpty() ? TEXT("Spawn record cancelled.") : MoveTemp(Message);
	Record->CompletedTimeSeconds = GetCurrentTimestampSeconds();
	AppendLifecycleEvent(*Record, EPGXSpawnLifecycleEventType::Cancelled, EPGXSpawnResultCode::Success, Record->Message);

	const FPGXSpawnRecord Snapshot = *Record;
	EnforceResolvedHistoryLimit();
	UpdateBudgetTracking();
	BroadcastSpawnEvent(Snapshot);

	return FPGXSpawnResult::Success(Handle, Snapshot.Status, nullptr, Snapshot.Message);
}

int32 UPGXSpawnSubsystem::CleanupInactiveSpawnRecords()
{
	TArray<FPGXSpawnRecord> NewlyCleaned;
	const int32 BeforeCount = SpawnRecords.Num();
	for (auto It = SpawnRecords.CreateIterator(); It; ++It)
	{
		if (!IsRecordActive(It.Value()))
		{
			AppendLifecycleEvent(It.Value(), EPGXSpawnLifecycleEventType::Cleanup, It.Value().ResultCode, TEXT("Spawn record cleaned up."));
			NewlyCleaned.Add(It.Value());
			It.RemoveCurrent();
		}
	}
	if (NewlyCleaned.Num() > 0)
	{
		LastCleanedSpawnRecords = MoveTemp(NewlyCleaned);
	}
	return BeforeCount - SpawnRecords.Num();
}

void UPGXSpawnSubsystem::EnforceResolvedHistoryLimit()
{
	const int32 Limit = FMath::Max(MaxResolvedRecordHistory, 1);
	TArray<TPair<double, FGuid>> Resolved;
	for (const TPair<FGuid, FPGXSpawnRecord>& Pair : SpawnRecords)
	{
		if (!IsRecordActive(Pair.Value))
		{
			Resolved.Emplace(Pair.Value.CompletedTimeSeconds, Pair.Key);
		}
	}

	if (Resolved.Num() <= Limit)
	{
		return;
	}

	Resolved.StableSort([](const TPair<double, FGuid>& A, const TPair<double, FGuid>& B)
	{
		return A.Key < B.Key;
	});

	const int32 Excess = Resolved.Num() - Limit;
	for (int32 i = 0; i < Excess; ++i)
	{
		SpawnRecords.Remove(Resolved[i].Value);
	}
}

bool UPGXSpawnSubsystem::HasSpawnRecord(FPGXSpawnRequestHandle Handle) const
{
	return Handle.IsValid() && SpawnRecords.Contains(Handle.Id);
}

int32 UPGXSpawnSubsystem::GetActiveSpawnCount() const
{
	int32 LiveActorCount = 0;
	for (const FPGXSpawnTrackedActor& Tracked : LiveManagedActors)
	{
		if (const AActor* Actor = Tracked.Actor.Get(); IsValid(Actor) && !Actor->IsActorBeingDestroyed())
		{
			++LiveActorCount;
		}
	}

	int32 ActivePendingRecordCount = 0;
	for (const TPair<FGuid, FPGXSpawnRecord>& Pair : SpawnRecords)
	{
		if (IsRecordActive(Pair.Value))
		{
			const AActor* Actor = Pair.Value.SpawnedActor.Get();
			if (!Actor || !IsActorTracked(Actor))
			{
				++ActivePendingRecordCount;
			}
		}
	}

	return LiveActorCount + ActivePendingRecordCount;
}

int32 UPGXSpawnSubsystem::CountActiveForSourceTag(FGameplayTag SourceTag) const
{
	int32 Count = 0;
	for (const FPGXSpawnTrackedActor& Tracked : LiveManagedActors)
	{
		if (Tracked.SourceTag == SourceTag)
		{
			if (const AActor* Actor = Tracked.Actor.Get(); IsValid(Actor) && !Actor->IsActorBeingDestroyed())
			{
				++Count;
			}
		}
	}

	for (const TPair<FGuid, FPGXSpawnRecord>& Pair : SpawnRecords)
	{
		if (IsRecordActive(Pair.Value) && Pair.Value.Request.SourceTag == SourceTag)
		{
			const AActor* Actor = Pair.Value.SpawnedActor.Get();
			if (!Actor || !IsActorTracked(Actor))
			{
				++Count;
			}
		}
	}
	return Count;
}

int32 UPGXSpawnSubsystem::GetTotalSpawnRecordCount() const
{
	return SpawnRecords.Num();
}

TArray<FPGXSpawnRecord> UPGXSpawnSubsystem::GetSpawnRecordsSnapshot() const
{
	TArray<FPGXSpawnRecord> Snapshot;
	Snapshot.Reserve(SpawnRecords.Num());
	for (const TPair<FGuid, FPGXSpawnRecord>& Pair : SpawnRecords)
	{
		Snapshot.Add(Pair.Value);
	}
	Snapshot.StableSort([](const FPGXSpawnRecord& Left, const FPGXSpawnRecord& Right)
	{
		if (Left.CreatedTimeSeconds != Right.CreatedTimeSeconds)
		{
			return Left.CreatedTimeSeconds < Right.CreatedTimeSeconds;
		}
		return Left.Handle.Id < Right.Handle.Id;
	});
	return Snapshot;
}

TArray<FPGXSpawnRecord> UPGXSpawnSubsystem::GetLastCleanedSpawnRecordsSnapshot() const
{
	return LastCleanedSpawnRecords;
}

UPGXSpawnConfig* UPGXSpawnSubsystem::GetActiveSpawnConfig() const
{
	return SpawnConfig;
}

#if WITH_DEV_AUTOMATION_TESTS
void UPGXSpawnSubsystem::InjectTestSpawnConfig(UPGXSpawnConfig* InConfig)
{
	SpawnConfig = InConfig;
}

void UPGXSpawnSubsystem::ClearSpawnRecordsForTesting()
{
	if (UWorld* World = GetWorld(); IsValid(World) && !World->bIsTearingDown)
	{
		for (FPGXSpawnWaveRuntimeState& Wave : ActiveWaves)
		{
			World->GetTimerManager().ClearTimer(Wave.TimerHandle);
		}
	}
	ActiveWaves.Reset();
	for (const FPGXSpawnTrackedActor& Tracked : LiveManagedActors)
	{
		if (AActor* Actor = Tracked.Actor.Get(); IsValid(Actor))
		{
			Actor->OnDestroyed.RemoveDynamic(this, &UPGXSpawnSubsystem::HandleManagedActorDestroyed);
		}
	}
	LiveManagedActors.Reset();
	ObjectPoolBuckets.Reset();
	SpawnRecords.Reset();
	LastCleanedSpawnRecords.Reset();
	PeakConcurrentActors = 0;
	bBudgetWarningActive = false;
}

FPGXSpawnResult UPGXSpawnSubsystem::ExecuteSpawnRequestForTesting(UWorld* World, const FPGXSpawnRequest& Request)
{
	return ExecuteSpawnRequestInWorld(World, Request);
}

void UPGXSpawnSubsystem::SetForceNextSpawnActorFailureForTesting(bool bInForceFailure)
{
	bForceNextSpawnActorFailureForTesting = bInForceFailure;
}

bool UPGXSpawnSubsystem::StepWaveForTesting(FPGXSpawnRequestHandle WaveHandle)
{
	if (FindWaveIndex(WaveHandle) == INDEX_NONE)
	{
		return false;
	}
	ExecuteWaveSpawnTick(WaveHandle);
	return true;
}
#endif

bool UPGXSpawnSubsystem::IsRecordActive(const FPGXSpawnRecord& Record) const
{
	return Record.Status == EPGXSpawnRequestStatus::Queued || Record.Status == EPGXSpawnRequestStatus::Running;
}

int32 UPGXSpawnSubsystem::GetMaxConcurrentSpawnBudget() const
{
	const UPGXSpawnConfig* ActiveCfg = GetEffectiveConfig();
	return ActiveCfg ? FMath::Max(0, ActiveCfg->MaxConcurrentActors) : 0;
}

void UPGXSpawnSubsystem::TrackManagedActor(AActor* Actor, FGameplayTag SourceTag)
{
	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
	{
		return;
	}

	for (FPGXSpawnTrackedActor& Tracked : LiveManagedActors)
	{
		if (Tracked.Actor.Get() == Actor)
		{
			Tracked.SourceTag = SourceTag;
			return;
		}
	}

	FPGXSpawnTrackedActor Entry;
	Entry.Actor = Actor;
	Entry.SourceTag = SourceTag;
	LiveManagedActors.Add(Entry);
	Actor->OnDestroyed.AddUniqueDynamic(this, &UPGXSpawnSubsystem::HandleManagedActorDestroyed);
}

void UPGXSpawnSubsystem::UntrackManagedActor(const AActor* Actor)
{
	if (!Actor)
	{
		return;
	}

	if (AActor* MutableActor = const_cast<AActor*>(Actor); IsValid(MutableActor))
	{
		MutableActor->OnDestroyed.RemoveDynamic(this, &UPGXSpawnSubsystem::HandleManagedActorDestroyed);
	}

	LiveManagedActors.RemoveAll([Actor](const FPGXSpawnTrackedActor& Tracked)
	{
		return Tracked.Actor.Get() == Actor || !Tracked.Actor.IsValid();
	});
}

bool UPGXSpawnSubsystem::IsActorTracked(const AActor* Actor) const
{
	return LiveManagedActors.ContainsByPredicate([Actor](const FPGXSpawnTrackedActor& Tracked)
	{
		return Tracked.Actor.Get() == Actor;
	});
}

void UPGXSpawnSubsystem::HandleManagedActorDestroyed(AActor* DestroyedActor)
{
	UntrackManagedActor(DestroyedActor);
	UpdateBudgetTracking();
}

FPGXSpawnResult UPGXSpawnSubsystem::ExecuteSpawnRequestInWorld(UWorld* World, const FPGXSpawnRequest& Request)
{
	const FPGXSpawnResult ValidationResult = ValidateSpawnRequest(Request);
	if (!ValidationResult.bSuccess)
	{
		return ValidationResult;
	}

	if (!IsValid(World) || World->bIsTearingDown || World->IsBeingCleanedUp())
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: request rejected because UWorld is invalid or tearing down"));
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("Spawn world is invalid or tearing down."));
	}

	const FPGXSpawnResult RegisterResult = RegisterSpawnRecord(Request, nullptr);
	if (!RegisterResult.bSuccess)
	{
		return RegisterResult;
	}

#if WITH_DEV_AUTOMATION_TESTS
	if (bForceNextSpawnActorFailureForTesting)
	{
		bForceNextSpawnActorFailureForTesting = false;
		return CompleteSpawnRecord(RegisterResult.Handle, EPGXSpawnResultCode::SpawnActorFailed, nullptr, TEXT("SpawnActor failure forced by automation seam."));
	}
#endif

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = Request.CollisionHandling;
	SpawnParameters.Owner = Request.Owner.Get();
	SpawnParameters.Instigator = Request.Instigator.Get();
	SpawnParameters.Name = NAME_None;

	AActor* SpawnedActor = World->SpawnActor<AActor>(Request.SpawnClass.Get(), Request.Transform, SpawnParameters);
	if (!IsValid(SpawnedActor) || SpawnedActor->IsActorBeingDestroyed())
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: UWorld::SpawnActor returned null or self-destroyed actor for class '%s'"), *GetNameSafe(Request.SpawnClass.Get()));
		return CompleteSpawnRecord(RegisterResult.Handle, EPGXSpawnResultCode::SpawnActorFailed, nullptr, TEXT("UWorld::SpawnActor failed or actor destroyed during construction/BeginPlay."));
	}

	if (FPGXSpawnRecord* Record = SpawnRecords.Find(RegisterResult.Handle.Id))
	{
		Record->SpawnedActor = SpawnedActor;
		AppendLifecycleEvent(*Record, EPGXSpawnLifecycleEventType::Spawned, EPGXSpawnResultCode::Success, TEXT("UWorld::SpawnActor returned actor."));
	}

	TrackManagedActor(SpawnedActor, Request.SourceTag);
	return CompleteSpawnRecord(RegisterResult.Handle, EPGXSpawnResultCode::Success, SpawnedActor, TEXT("Actor spawned successfully."));
}

void UPGXSpawnSubsystem::AppendLifecycleEvent(FPGXSpawnRecord& Record, EPGXSpawnLifecycleEventType EventType, EPGXSpawnResultCode ResultCode, const FString& Message) const
{
	FPGXSpawnLifecycleEvent Event;
	Event.EventType = EventType;
	Event.ResultCode = ResultCode;
	Event.TimestampSeconds = GetCurrentTimestampSeconds();
	Event.Message = Message;
	Record.LifecycleEvents.Add(MoveTemp(Event));
}

// ========================================================================
// Wave scheduling and cancellation
// ========================================================================

FPGXSpawnResult UPGXSpawnSubsystem::StartWave(UPGXWaveDefinition* WaveDef)
{
	if (bIsDeinitializing)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("Spawn subsystem is deinitializing."));
	}

	if (!IsValid(WaveDef))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidRequest, EPGXSpawnRequestStatus::Failed, TEXT("WaveDef is null."));
	}

	if (WaveDef->TotalSpawnCount <= 0)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidRequest, EPGXSpawnRequestStatus::Failed, TEXT("WaveDef has TotalSpawnCount <= 0."));
	}

	UClass* SpawnClass = WaveDef->DefaultSpawnClass.Get();
	if (!SpawnClass || !SpawnClass->IsChildOf(AActor::StaticClass()) || SpawnClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidSpawnClass, EPGXSpawnRequestStatus::Failed, TEXT("WaveDef has missing or non-concrete DefaultSpawnClass."));
	}

	if (!FMath::IsFinite(WaveDef->SpawnInterval) || WaveDef->SpawnInterval < 0.0f)
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidRequest, EPGXSpawnRequestStatus::Failed, TEXT("WaveDef has non-finite or negative SpawnInterval."));
	}

	if (GetActiveSpawnCount() >= GetMaxConcurrentSpawnBudget())
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: StartWave rejected for '%s' because budget is full (%d/%d)."),
			*WaveDef->WaveName.ToString(), GetActiveSpawnCount(), GetMaxConcurrentSpawnBudget());
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::BudgetExceeded, EPGXSpawnRequestStatus::Failed, TEXT("Active spawn budget is full."));
	}

	UWorld* World = GetWorld();
	if (World && (World->bIsTearingDown || World->IsBeingCleanedUp()))
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidWorld, EPGXSpawnRequestStatus::Failed, TEXT("World is tearing down."));
	}

	FPGXSpawnWaveRuntimeState NewWave;
	NewWave.WaveHandle = FPGXSpawnRequestHandle::NewHandle();
	NewWave.WaveDef = WaveDef;
	NewWave.WaveTag = WaveDef->WaveTag;
	NewWave.SpawnedSoFar = 0;
	NewWave.StartedTime = GetCurrentTimestampSeconds();
	NewWave.LastSpawnTime = 0.0;
	NewWave.Status = EPGXSpawnRequestStatus::Running;

	const FPGXSpawnRequestHandle WaveHandle = NewWave.WaveHandle;
	const int32 NewIndex = ActiveWaves.Add(MoveTemp(NewWave));

	if (IsValid(World))
	{
		const float SafeInterval = FMath::Max(WaveDef->SpawnInterval, 0.01f);
		World->GetTimerManager().SetTimer(
			ActiveWaves[NewIndex].TimerHandle,
			FTimerDelegate::CreateUObject(this, &UPGXSpawnSubsystem::ExecuteWaveSpawnTick, WaveHandle),
			SafeInterval,
			true,
			SafeInterval);
	}

	UE_LOG(LogPGXSpawn, Log, TEXT("PGXSpawn: Wave '%s' started (index=%d, handle=%s, total=%d, interval=%.2fs)"),
		*WaveDef->WaveName.ToString(), NewIndex, *WaveHandle.Id.ToString(), WaveDef->TotalSpawnCount, WaveDef->SpawnInterval);

	return FPGXSpawnResult::Success(WaveHandle, EPGXSpawnRequestStatus::Running, nullptr, TEXT("Wave started."));
}

FPGXSpawnResult UPGXSpawnSubsystem::CancelWave(FGameplayTag WaveTag)
{
	if (!WaveTag.IsValid())
	{
		return FPGXSpawnResult::Failure(EPGXSpawnResultCode::InvalidRequest, EPGXSpawnRequestStatus::Failed, TEXT("WaveTag is empty or invalid."));
	}

	UWorld* World = GetWorld();
	FPGXSpawnRequestHandle LastCancelledHandle;
	int32 CancelledCount = 0;

	for (int32 Index = ActiveWaves.Num() - 1; Index >= 0; --Index)
	{
		if (ActiveWaves[Index].WaveTag == WaveTag)
		{
			FPGXSpawnWaveRuntimeState CancelledState = MoveTemp(ActiveWaves[Index]);
			ActiveWaves.RemoveAt(Index);

			if (IsValid(World) && !World->bIsTearingDown)
			{
				World->GetTimerManager().ClearTimer(CancelledState.TimerHandle);
			}

			CancelledState.Status = EPGXSpawnRequestStatus::Cancelled;
			LastCancelledHandle = CancelledState.WaveHandle;
			++CancelledCount;

			UE_LOG(LogPGXSpawn, Log, TEXT("PGXSpawn: Wave with tag '%s' cancelled (handle=%s, spawned=%d)."),
				*WaveTag.ToString(), *CancelledState.WaveHandle.Id.ToString(), CancelledState.SpawnedSoFar);
		}
	}

	if (CancelledCount > 0)
	{
		return FPGXSpawnResult::Success(LastCancelledHandle, EPGXSpawnRequestStatus::Cancelled, nullptr, TEXT("Wave cancelled."));
	}

	return FPGXSpawnResult::Failure(EPGXSpawnResultCode::RecordNotFound, EPGXSpawnRequestStatus::None, TEXT("No active wave with that tag."));
}

TArray<FPGXSpawnRecord> UPGXSpawnSubsystem::GetActiveWavesSnapshot() const
{
	TArray<FPGXSpawnRecord> Result;
	Result.Reserve(SpawnRecords.Num());

	for (const FPGXSpawnWaveRuntimeState& Wave : ActiveWaves)
	{
		for (const FPGXSpawnRequestHandle& Handle : Wave.SpawnedRecordHandles)
		{
			if (const FPGXSpawnRecord* Record = SpawnRecords.Find(Handle.Id))
			{
				Result.Add(*Record);
			}
		}
	}

	return Result;
}

TArray<FPGXSpawnWaveSnapshot> UPGXSpawnSubsystem::GetActiveWaveStatesSnapshot() const
{
	TArray<FPGXSpawnWaveSnapshot> Snapshots;
	Snapshots.Reserve(ActiveWaves.Num());
	for (const FPGXSpawnWaveRuntimeState& Wave : ActiveWaves)
	{
		Snapshots.Add(BuildWaveSnapshot(Wave));
	}
	return Snapshots;
}

int32 UPGXSpawnSubsystem::FindWaveIndex(FPGXSpawnRequestHandle WaveHandle) const
{
	if (!WaveHandle.IsValid())
	{
		return INDEX_NONE;
	}
	return ActiveWaves.IndexOfByPredicate([WaveHandle](const FPGXSpawnWaveRuntimeState& Wave)
	{
		return Wave.WaveHandle.Id == WaveHandle.Id;
	});
}

FPGXSpawnWaveSnapshot UPGXSpawnSubsystem::BuildWaveSnapshot(const FPGXSpawnWaveRuntimeState& Wave) const
{
	FPGXSpawnWaveSnapshot Snap;
	Snap.WaveHandle = Wave.WaveHandle;
	Snap.WaveTag = Wave.WaveTag;
	Snap.Status = Wave.Status;
	Snap.SpawnedSoFar = Wave.SpawnedSoFar;
	Snap.StartedTimeSeconds = Wave.StartedTime;
	if (const UPGXWaveDefinition* Def = Wave.WaveDef.Get())
	{
		Snap.WaveName = Def->WaveName;
		Snap.TotalSpawnCount = Def->TotalSpawnCount;
		Snap.SpawnInterval = Def->SpawnInterval;
	}
	return Snap;
}

void UPGXSpawnSubsystem::ExecuteWaveSpawnTick(FPGXSpawnRequestHandle WaveHandle)
{
	if (bIsDeinitializing)
	{
		return;
	}

	const int32 WaveIdx = FindWaveIndex(WaveHandle);
	if (WaveIdx == INDEX_NONE)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World) || World->bIsTearingDown || World->IsBeingCleanedUp())
	{
		return;
	}

	if (World->IsPaused())
	{
		return;
	}

	UPGXWaveDefinition* WaveDef = ActiveWaves[WaveIdx].WaveDef.Get();
	if (!IsValid(WaveDef) || WaveDef->TotalSpawnCount <= 0)
	{
		FPGXSpawnWaveRuntimeState FailedWave = MoveTemp(ActiveWaves[WaveIdx]);
		ActiveWaves.RemoveAt(WaveIdx);
		World->GetTimerManager().ClearTimer(FailedWave.TimerHandle);
		FailedWave.Status = EPGXSpawnRequestStatus::Failed;
		OnWaveFailed.Broadcast(BuildWaveSnapshot(FailedWave));
		return;
	}

	if (GetActiveSpawnCount() >= GetMaxConcurrentSpawnBudget())
	{
		UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: Wave tick paused for '%s' because budget is full (%d/%d)."),
			*WaveDef->WaveName.ToString(), GetActiveSpawnCount(), GetMaxConcurrentSpawnBudget());
		return;
	}

	FTransform SpawnTransform = FTransform::Identity;
	for (const TWeakObjectPtr<APGXSpawnVolume>& WeakVol : RegisteredVolumes)
	{
		if (const APGXSpawnVolume* Vol = WeakVol.Get(); IsValid(Vol))
		{
			SpawnTransform.SetLocation(Vol->GetRandomPointInVolume());
			break;
		}
	}

	FPGXSpawnRequest Request;
	Request.SpawnClass = WaveDef->DefaultSpawnClass;
	Request.Transform = SpawnTransform;
	Request.SourceTag = ActiveWaves[WaveIdx].WaveTag;
	Request.Priority = 0;

	const FPGXSpawnResult Validation = ValidateSpawnRequest(Request);
	if (!Validation.bSuccess)
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: Wave tick for '%s' failed validation: %s"),
			*WaveDef->WaveName.ToString(), *Validation.Message);
		FPGXSpawnWaveRuntimeState FailedWave = MoveTemp(ActiveWaves[WaveIdx]);
		ActiveWaves.RemoveAt(WaveIdx);
		World->GetTimerManager().ClearTimer(FailedWave.TimerHandle);
		FailedWave.Status = EPGXSpawnRequestStatus::Failed;
		OnWaveFailed.Broadcast(BuildWaveSnapshot(FailedWave));
		return;
	}

	const double Now = GetCurrentTimestampSeconds();
	const int32 TargetTotalCount = WaveDef->TotalSpawnCount;
	const FName WaveName = WaveDef->WaveName;

	const FPGXSpawnResult Execution = ExecuteSpawnRequest(Request);

	// Re-lookup wave after ExecuteSpawnRequest (SpawnActor BeginPlay or OnBudgetWarning may mutate ActiveWaves)
	const int32 PostIdx = FindWaveIndex(WaveHandle);
	if (PostIdx == INDEX_NONE)
	{
		return;
	}

	FPGXSpawnWaveRuntimeState& PostWave = ActiveWaves[PostIdx];
	if (Execution.bSuccess)
	{
		PostWave.SpawnedRecordHandles.Add(Execution.Handle);
		PostWave.SpawnedSoFar++;
		PostWave.LastSpawnTime = Now;

		UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: Wave tick for '%s' spawned %d/%d (handle=%s)"),
			*WaveName.ToString(), PostWave.SpawnedSoFar, TargetTotalCount, *Execution.Handle.Id.ToString());

		if (PostWave.SpawnedSoFar >= TargetTotalCount)
		{
			UE_LOG(LogPGXSpawn, Log, TEXT("PGXSpawn: Wave '%s' completed (spawned=%d)."),
				*WaveName.ToString(), PostWave.SpawnedSoFar);
			FPGXSpawnWaveRuntimeState CompletedWave = MoveTemp(ActiveWaves[PostIdx]);
			ActiveWaves.RemoveAt(PostIdx);
			World->GetTimerManager().ClearTimer(CompletedWave.TimerHandle);
			CompletedWave.Status = EPGXSpawnRequestStatus::Completed;
			OnWaveCompleted.Broadcast(BuildWaveSnapshot(CompletedWave));
		}
	}
	else
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: Wave '%s' spawn execution failed (%s); SpawnedSoFar remains %d/%d."),
			*WaveName.ToString(), *Execution.Message, PostWave.SpawnedSoFar, TargetTotalCount);
	}
}

int32 UPGXSpawnSubsystem::RegisterVolume(APGXSpawnVolume* Volume)
{
	if (!IsValid(Volume))
	{
		return 0;
	}

	RegisteredVolumes.RemoveAll([](const TWeakObjectPtr<APGXSpawnVolume>& WeakVol)
	{
		return !WeakVol.IsValid();
	});

	RegisteredVolumes.AddUnique(Volume);

	int32 PointsInside = 0;
	if (UWorld* World = GetWorld(); IsValid(World))
	{
		for (TActorIterator<APGXSpawnPoint> It(World); It; ++It)
		{
			if (const APGXSpawnPoint* Point = *It; IsValid(Point) && Volume->IsLocationInsideVolume(Point->GetActorLocation()))
			{
				++PointsInside;
			}
		}
	}
	return PointsInside;
}

FPGXSpawnDebugSnapshot UPGXSpawnSubsystem::GetDebugSnapshot() const
{
	const UPGXSpawnConfig* ActiveCfg = GetEffectiveConfig();
	const bool bPoolEnabled = ActiveCfg && ActiveCfg->bUsePoolingForSpawns;

	FPGXSpawnDebugSnapshot Snapshot;
	Snapshot.ActiveRecordCount = GetActiveSpawnCount();
	Snapshot.TotalRecordCount = GetTotalSpawnRecordCount();
	Snapshot.PeakConcurrentActors = PeakConcurrentActors;
	Snapshot.ActiveWaveCount = ActiveWaves.Num();
	Snapshot.PooledActorCount = 0;
	for (const FPGXSpawnPoolClassBucket& Bucket : ObjectPoolBuckets)
	{
		for (const FPGXSpawnPooledActorEntry& Entry : Bucket.Entries)
		{
			if (const AActor* Actor = Entry.Actor.Get(); IsValid(Actor) && !Actor->IsActorBeingDestroyed())
			{
				++Snapshot.PooledActorCount;
			}
		}
	}
	Snapshot.LastCleanedRecords = GetLastCleanedSpawnRecordsSnapshot();
	Snapshot.DiagnosticsText = bPoolEnabled
		? TEXT("Pool reuse and budget tracking active")
		: TEXT("Pool disabled; direct spawn and budget tracking active");
	return Snapshot;
}

void UPGXSpawnSubsystem::ReturnActorToPool(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return;
	}
	ReleaseToPool(Actor);
}

int32 UPGXSpawnSubsystem::PrewarmPoolForClass(TSubclassOf<AActor> SpawnClass, int32 Count)
{
	const UPGXSpawnConfig* ActiveCfg = GetEffectiveConfig();
	if (!ActiveCfg || !ActiveCfg->bUsePoolingForSpawns || !SpawnClass)
	{
		return 0;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World) || World->bIsTearingDown || World->IsBeingCleanedUp())
	{
		return 0;
	}

	const int32 TargetCount = (Count >= 0) ? Count : FMath::Max(0, ActiveCfg->ObjectPoolInitialSizePerClass);
	int32 Prewarmed = 0;
	for (int32 Index = 0; Index < TargetCount; ++Index)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = World->SpawnActor<AActor>(SpawnClass.Get(), FTransform::Identity, Params);
		if (IsValid(Actor) && !Actor->IsActorBeingDestroyed())
		{
			ReleaseToPool(Actor);
			if (IsActorInPool(Actor))
			{
				++Prewarmed;
			}
		}
	}
	return Prewarmed;
}

bool UPGXSpawnSubsystem::IsActorInPool(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}

	for (const FPGXSpawnPoolClassBucket& Bucket : ObjectPoolBuckets)
	{
		for (const FPGXSpawnPooledActorEntry& Entry : Bucket.Entries)
		{
			if (Entry.Actor.Get() == Actor)
			{
				return true;
			}
		}
	}
	return false;
}

AActor* UPGXSpawnSubsystem::AcquireFromPool(TSubclassOf<AActor> SpawnClass, const FTransform& TargetTransform)
{
	if (bIsDeinitializing || !SpawnClass)
	{
		return nullptr;
	}

	const UPGXSpawnConfig* ActiveCfg = GetEffectiveConfig();
	if (!ActiveCfg || !ActiveCfg->bUsePoolingForSpawns)
	{
		return nullptr;
	}

	FPGXSpawnPoolClassBucket* Bucket = ObjectPoolBuckets.FindByPredicate([SpawnClass](const FPGXSpawnPoolClassBucket& Item)
	{
		return Item.SpawnClass == SpawnClass;
	});
	if (!Bucket || Bucket->Entries.Num() == 0)
	{
		return nullptr;
	}

	while (Bucket->Entries.Num() > 0)
	{
		FPGXSpawnPooledActorEntry Entry = Bucket->Entries.Pop();
		AActor* Actor = Entry.Actor.Get();
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed() || Actor->GetWorld() != GetWorld())
		{
			continue;
		}

		// Teleport BEFORE re-enabling collision or physics/tick
		Actor->SetActorTransform(TargetTransform, /*bSweep*/ false, nullptr, ETeleportType::TeleportPhysics);

		TInlineComponentArray<UActorComponent*> Components(Actor);
		Actor->GetComponents(Components);
		for (int32 i = 0; i < Components.Num(); ++i)
		{
			if (UActorComponent* Comp = Components[i]; IsValid(Comp) && Entry.OriginalComponentTickStates.IsValidIndex(i))
			{
				Comp->SetComponentTickEnabled(Entry.OriginalComponentTickStates[i]);
			}
		}

		Actor->SetActorHiddenInGame(Entry.bOriginalHiddenInGame);
		Actor->SetActorEnableCollision(Entry.bOriginalCollisionEnabled);
		Actor->SetActorTickEnabled(Entry.bOriginalTickEnabled);

		if (APawn* Pawn = Cast<APawn>(Actor); IsValid(Pawn) && !Pawn->GetController())
		{
			Pawn->SpawnDefaultController();
		}

		if (IPGXPoolable* Poolable = Cast<IPGXPoolable>(Actor))
		{
			Poolable->ActivateFromPool();
		}

		return Actor;
	}

	return nullptr;
}

void UPGXSpawnSubsystem::ReleaseToPool(AActor* Actor)
{
	if (bIsDeinitializing || !IsValid(Actor) || Actor->HasAnyFlags(RF_ClassDefaultObject) || Actor->IsActorBeingDestroyed())
	{
		return;
	}

	const UPGXSpawnConfig* ActiveCfg = GetEffectiveConfig();
	if (!ActiveCfg || !ActiveCfg->bUsePoolingForSpawns)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World)
	{
		if (World->bIsTearingDown || World->IsBeingCleanedUp() || Actor->GetWorld() != World)
		{
			return;
		}
		if (World->PersistentLevel && Actor->GetLevel() != World->PersistentLevel)
		{
			UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: ReleaseToPool rejected actor '%s' not in PersistentLevel."), *Actor->GetName());
			return;
		}
	}

	if (IsActorInPool(Actor))
	{
		return;
	}

	UClass* ActorClass = Actor->GetClass();
	if (!ActorClass)
	{
		return;
	}

	UntrackManagedActor(Actor);

	if (IsValid(World))
	{
		World->GetTimerManager().ClearAllTimersForObject(Actor);
	}

	if (APawn* Pawn = Cast<APawn>(Actor))
	{
		if (AController* Controller = Pawn->GetController(); IsValid(Controller))
		{
			Controller->StopMovement();
			Pawn->DetachFromControllerPendingDestroy();
		}
	}

	if (IPGXPoolable* Poolable = Cast<IPGXPoolable>(Actor))
	{
		Poolable->DeactivateToPool();
		Poolable->ResetForPool();
	}

	FPGXSpawnPooledActorEntry Entry;
	Entry.Actor = Actor;
	Entry.bOriginalHiddenInGame = Actor->IsHidden();
	Entry.bOriginalCollisionEnabled = Actor->GetActorEnableCollision();
	Entry.bOriginalTickEnabled = Actor->IsActorTickEnabled();

	TInlineComponentArray<UActorComponent*> Components(Actor);
	Actor->GetComponents(Components);
	Entry.OriginalComponentTickStates.Reserve(Components.Num());
	for (UActorComponent* Comp : Components)
	{
		if (IsValid(Comp))
		{
			Entry.OriginalComponentTickStates.Add(Comp->IsComponentTickEnabled());
			Comp->SetComponentTickEnabled(false);

			if (UMovementComponent* MoveComp = Cast<UMovementComponent>(Comp))
			{
				MoveComp->StopMovementImmediately();
			}
			else if (UPrimitiveComponent* PrimComp = Cast<UPrimitiveComponent>(Comp))
			{
				if (PrimComp->IsSimulatingPhysics())
				{
					PrimComp->SetPhysicsLinearVelocity(FVector::ZeroVector);
					PrimComp->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
				}
				PrimComp->PutAllRigidBodiesToSleep();
			}
		}
		else
		{
			Entry.OriginalComponentTickStates.Add(false);
		}
	}

	Actor->SetActorHiddenInGame(true);
	Actor->SetActorEnableCollision(false);
	Actor->SetActorTickEnabled(false);

	FPGXSpawnPoolClassBucket* Bucket = ObjectPoolBuckets.FindByPredicate([ActorClass](const FPGXSpawnPoolClassBucket& Item)
	{
		return Item.SpawnClass == ActorClass;
	});
	if (!Bucket)
	{
		Bucket = &ObjectPoolBuckets.AddDefaulted_GetRef();
		Bucket->SpawnClass = ActorClass;
	}
	Bucket->Entries.Add(MoveTemp(Entry));

	UpdateBudgetTracking();

	UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: Actor '%s' released to pool (class='%s', pool size now %d)"),
		*Actor->GetName(), *ActorClass->GetName(), Bucket->Entries.Num());
}

void UPGXSpawnSubsystem::UpdateBudgetTracking()
{
	if (bUpdatingBudget || bIsDeinitializing)
	{
		return;
	}

	TGuardValue<bool> ReentrancyGuard(bUpdatingBudget, true);

	const int32 CurrentCount = GetActiveSpawnCount();
	if (CurrentCount > PeakConcurrentActors)
	{
		PeakConcurrentActors = CurrentCount;
	}

	const UPGXSpawnConfig* ActiveCfg = GetEffectiveConfig();
	if (!ActiveCfg)
	{
		return;
	}

	const int32 MaxBudget = GetMaxConcurrentSpawnBudget();
	const int32 Threshold = FMath::FloorToInt(static_cast<float>(MaxBudget) * ActiveCfg->BudgetWarningThresholdPercent);
	if (Threshold > 0 && CurrentCount >= Threshold)
	{
		if (!bBudgetWarningActive)
		{
			bBudgetWarningActive = true;
			UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: Budget warning fired (count=%d, max=%d, threshold=%d)"),
				CurrentCount, MaxBudget, Threshold);
			OnBudgetWarning.Broadcast(CurrentCount, MaxBudget);
		}
	}
	else
	{
		bBudgetWarningActive = false;
	}
}

void UPGXSpawnSubsystem::BroadcastSpawnEvent(const FPGXSpawnRecord& Record) const
{
	if (bIsDeinitializing)
	{
		return;
	}

	if (const UWorld* World = GetWorld(); IsValid(World) && !World->bIsTearingDown)
	{
		if (UGameInstance* GI = World->GetGameInstance(); IsValid(GI))
		{
			if (UPGXMessageSubsystem* MessageBus = GI->GetSubsystem<UPGXMessageSubsystem>(); IsValid(MessageBus))
			{
				FPGXSpawnChangeEvent EventPayload;
				EventPayload.SourceTag = Record.Request.SourceTag;
				EventPayload.Handle = Record.Handle;
				EventPayload.Status = Record.Status;
				EventPayload.ResultCode = Record.ResultCode;
				EventPayload.ActiveSpawnCount = GetActiveSpawnCount();
				EventPayload.MaxBudget = GetMaxConcurrentSpawnBudget();
				MessageBus->BroadcastMessage(TAG_PGX_Spawn_Event_Changed.GetTag(), EventPayload);
			}
		}
	}
}

// ========================================================================
// EN: condition implementation — Condition evaluator dispatcher
// ES: condition implementation — Dispatcher del evaluador de condiciones
// ========================================================================

void UPGXSpawnSubsystem::SetCurrentTimeOfDayHours(float InHour)
{
	if (FMath::IsFinite(InHour))
	{
		CurrentTimeOfDayHours = FMath::Fmod(FMath::Fmod(InHour, 24.0f) + 24.0f, 24.0f);
	}
}

bool UPGXSpawnSubsystem::EvaluateConditions(const FPGXSpawnRequest& Request, const TArray<FPGXSpawnConditionDefinition>& Conditions) const
{
	for (const FPGXSpawnConditionDefinition& Condition : Conditions)
	{
		if (!EvaluateCondition(Condition, Request))
		{
			UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: condition '%s' failed for class '%s'"),
				*Condition.ConditionTag.ToString(),
				Request.SpawnClass ? *Request.SpawnClass->GetName() : TEXT("null"));
			return false;
		}
	}
	return true;
}

bool UPGXSpawnSubsystem::EvaluateCondition(const FPGXSpawnConditionDefinition& Condition, const FPGXSpawnRequest& Request) const
{
	const FGameplayTag PlayerDistanceTag = TAG_PGX_Spawn_Condition_PlayerDistance;
	const FGameplayTag MaxConcurrentTag = TAG_PGX_Spawn_Condition_MaxConcurrent;
	const FGameplayTag TimeOfDayTag = TAG_PGX_Spawn_Condition_TimeOfDay;
	const FGameplayTag GameplayTagCheckTag = TAG_PGX_Spawn_Condition_GameplayTag;

	if (Condition.ConditionTag == PlayerDistanceTag)
	{
		const FPGXSpawnPlayerDistancePayload* Payload = Condition.Payload.GetPtr<FPGXSpawnPlayerDistancePayload>();
		if (!Payload || !FMath::IsFinite(Payload->MinDistance) || !FMath::IsFinite(Payload->MaxDistance)
			|| Payload->MinDistance < 0.0f || Payload->MaxDistance < Payload->MinDistance)
		{
			UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: PlayerDistance condition missing or invalid payload."));
			return false;
		}

		const UWorld* World = GetWorld();
		if (!IsValid(World))
		{
			return false;
		}

		double NearestDistSq = TNumericLimits<double>::Max();
		bool bFoundPlayer = false;
		const FVector SpawnLoc = Request.Transform.GetLocation();

		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* PC = It->Get(); IsValid(PC))
			{
				const AActor* ViewActor = PC->GetPawn() ? Cast<AActor>(PC->GetPawn()) : Cast<AActor>(PC);
				if (IsValid(ViewActor))
				{
					const double DistSq = FVector::DistSquared(SpawnLoc, ViewActor->GetActorLocation());
					NearestDistSq = FMath::Min(NearestDistSq, DistSq);
					bFoundPlayer = true;
				}
			}
		}

		if (!bFoundPlayer)
		{
			return false;
		}

		const double NearestDist = FMath::Sqrt(NearestDistSq);
		return NearestDist >= static_cast<double>(Payload->MinDistance)
			&& NearestDist <= static_cast<double>(Payload->MaxDistance);
	}

	if (Condition.ConditionTag == MaxConcurrentTag)
	{
		const FPGXSpawnMaxConcurrentPayload* Payload = Condition.Payload.GetPtr<FPGXSpawnMaxConcurrentPayload>();
		if (!Payload || Payload->Max < 0)
		{
			UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: MaxConcurrent condition missing or invalid payload."));
			return false;
		}
		const int32 CurrentCount = CountActiveForSourceTag(Request.SourceTag);
		const bool bPass = CurrentCount < Payload->Max;
		UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: MaxConcurrent condition (SourceTag=%s, current=%d, max=%d) -> %s"),
			*Request.SourceTag.ToString(), CurrentCount, Payload->Max, bPass ? TEXT("PASS") : TEXT("FAIL"));
		return bPass;
	}

	if (Condition.ConditionTag == TimeOfDayTag)
	{
		const FPGXSpawnTimeOfDayPayload* Payload = Condition.Payload.GetPtr<FPGXSpawnTimeOfDayPayload>();
		if (!Payload || !FMath::IsFinite(Payload->MinHour) || !FMath::IsFinite(Payload->MaxHour)
			|| Payload->MinHour < 0.0f || Payload->MaxHour > 24.0f)
		{
			UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: TimeOfDay condition missing or invalid payload."));
			return false;
		}

		if (Payload->MinHour <= Payload->MaxHour)
		{
			return CurrentTimeOfDayHours >= Payload->MinHour && CurrentTimeOfDayHours <= Payload->MaxHour;
		}
		// Wrap-around overnight window (e.g., MinHour = 22.0, MaxHour = 4.0)
		return CurrentTimeOfDayHours >= Payload->MinHour || CurrentTimeOfDayHours <= Payload->MaxHour;
	}

	if (Condition.ConditionTag == GameplayTagCheckTag)
	{
		const FPGXSpawnGameplayTagPayload* Payload = Condition.Payload.GetPtr<FPGXSpawnGameplayTagPayload>();
		if (!Payload || !Payload->RequiredTag.IsValid())
		{
			UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: GameplayTag condition missing or invalid payload."));
			return false;
		}
		const bool bPass = Request.SourceTag.MatchesTag(Payload->RequiredTag);
		UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: GameplayTag condition (request=%s, required=%s) -> %s"),
			*Request.SourceTag.ToString(), *Payload->RequiredTag.ToString(), bPass ? TEXT("PASS") : TEXT("FAIL"));
		return bPass;
	}

	// Unknown condition tag — pass by default (extensible framework)
	UE_LOG(LogPGXSpawn, Verbose, TEXT("PGXSpawn: unknown condition tag '%s' (no evaluator registered) — passing by default"),
		*Condition.ConditionTag.ToString());
	return true;
}

#if !UE_BUILD_SHIPPING
namespace
{
	FString RequestStatusToString(EPGXSpawnRequestStatus Status)
	{
		switch (Status)
		{
		case EPGXSpawnRequestStatus::None:		return TEXT("None");
		case EPGXSpawnRequestStatus::Queued:		return TEXT("Queued");
		case EPGXSpawnRequestStatus::Running:		return TEXT("Running");
		case EPGXSpawnRequestStatus::Completed:		return TEXT("Completed");
		case EPGXSpawnRequestStatus::Failed:		return TEXT("Failed");
		case EPGXSpawnRequestStatus::Cancelled:		return TEXT("Cancelled");
		case EPGXSpawnRequestStatus::Expired:		return TEXT("Expired");
		default: return TEXT("Unknown");
		}
	}
}

void UPGXSpawnSubsystem::HandleConsoleList(const TArray<FString>& Args)
{
	PGX_LOG_INFO(LogPGXSpawn, TEXT("PGXSpawn: === Spawn records (%d) ==="), SpawnRecords.Num());
	for (const TPair<FGuid, FPGXSpawnRecord>& Pair : SpawnRecords)
	{
		const FPGXSpawnRecord& Record = Pair.Value;
		PGX_LOG_INFO(LogPGXSpawn, TEXT("  handle=%s status=%s class=%s src=%s msg=%s"),
			*Record.Handle.Id.ToString(),
			*RequestStatusToString(Record.Status),
			Record.Request.SpawnClass ? *Record.Request.SpawnClass->GetName() : TEXT("null"),
			*Record.Request.SourceTag.ToString(),
			*Record.Message);
	}
}

void UPGXSpawnSubsystem::HandleConsoleCleanup(const TArray<FString>& Args)
{
	const int32 CleanedCount = CleanupInactiveSpawnRecords();
	PGX_LOG_INFO(LogPGXSpawn, TEXT("PGXSpawn: Console cleanup removed %d inactive records."), CleanedCount);
}

void UPGXSpawnSubsystem::HandleConsoleBudget(const TArray<FString>& Args)
{
	const int32 Current = GetActiveSpawnCount();
	const int32 Max = GetMaxConcurrentSpawnBudget();
	PGX_LOG_INFO(LogPGXSpawn, TEXT("PGXSpawn: Budget state — current=%d / peak=%d / max=%d"), Current, PeakConcurrentActors, Max);
}

void UPGXSpawnSubsystem::HandleConsoleWaves(const TArray<FString>& Args)
{
	PGX_LOG_INFO(LogPGXSpawn, TEXT("PGXSpawn: === Active waves (%d) ==="), ActiveWaves.Num());
	for (int32 Index = 0; Index < ActiveWaves.Num(); ++Index)
	{
		const FPGXSpawnWaveRuntimeState& Wave = ActiveWaves[Index];
		PGX_LOG_INFO(LogPGXSpawn, TEXT("  wave[%d] handle=%s tag=%s spawned=%d status=%s"),
			Index,
			*Wave.WaveHandle.Id.ToString(),
			*Wave.WaveTag.ToString(),
			Wave.SpawnedSoFar,
			*RequestStatusToString(Wave.Status));
	}
}

void UPGXSpawnSubsystem::HandleConsoleTriggerPoint(const TArray<FString>& Args)
{
	if (Args.Num() < 1)
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: pgx.spawn.triggerpoint requires a SpawnPoint name argument."));
		return;
	}
	const FString PointName = Args[0];

	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: pgx.spawn.triggerpoint failed — no World."));
		return;
	}

	for (TActorIterator<APGXSpawnPoint> It(World); It; ++It)
	{
		APGXSpawnPoint* Point = *It;
		if (IsValid(Point) && Point->GetName() == PointName)
		{
			const FPGXSpawnResult TriggerResult = Point->TriggerSpawn();
			PGX_LOG_INFO(LogPGXSpawn, TEXT("PGXSpawn: pgx.spawn.triggerpoint '%s' -> %s (%s)"),
				*PointName, TriggerResult.bSuccess ? TEXT("OK") : TEXT("FAIL"), *TriggerResult.Message);
			return;
		}
	}

	UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: pgx.spawn.triggerpoint failed — no SpawnPoint named '%s' found in current World."),
		*PointName);
}

void UPGXSpawnSubsystem::HandleConsolePoolClear(const TArray<FString>& Args)
{
	int32 DestroyedCount = 0;
	UWorld* World = GetWorld();
	const bool bCanDestroy = IsValid(World) && !World->bIsTearingDown;
	for (FPGXSpawnPoolClassBucket& Bucket : ObjectPoolBuckets)
	{
		if (bCanDestroy)
		{
			for (FPGXSpawnPooledActorEntry& Entry : Bucket.Entries)
			{
				if (AActor* Actor = Entry.Actor.Get(); IsValid(Actor) && !Actor->IsActorBeingDestroyed())
				{
					Actor->Destroy();
					++DestroyedCount;
				}
			}
		}
		Bucket.Entries.Reset();
	}
	ObjectPoolBuckets.Reset();
	PGX_LOG_INFO(LogPGXSpawn, TEXT("PGXSpawn: Console pool.clear destroyed %d pooled actors."), DestroyedCount);
}
#endif // !UE_BUILD_SHIPPING

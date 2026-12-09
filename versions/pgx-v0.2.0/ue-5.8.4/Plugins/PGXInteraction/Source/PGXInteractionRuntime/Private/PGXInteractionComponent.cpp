// Copyright PGX Framework. All Rights Reserved.

#include "PGXInteractionComponent.h"
#include "PGXInteractionSpatialChecks.h"

#include "Dom/JsonObject.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Observability/PGXCoreObservability.h"
#include "PGXInteractable.h"
#include "PGXInteractionCondition.h"
#include "PGXInteractionRuntime.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Tags/PGXInteractionTags.h"
#include "Templates/TypeCompatibleBytes.h"
#include "TimerManager.h"

namespace PGXInteractionInternal
{
	bool IsUsableActor(const AActor* Actor)
	{
		return IsValid(Actor)
			&& !Actor->HasAnyFlags(RF_ClassDefaultObject)
			&& !Actor->IsActorBeingDestroyed();
	}

	bool IsStrictFiniteFloat(float V)
	{
		return (BitCast<uint32>(V) & 0x7F800000U) != 0x7F800000U;
	}

	bool IsValidFiniteLocation(const FVector& Location)
	{
		return !Location.ContainsNaN()
			&& (BitCast<uint64>(Location.X) & 0x7FF0000000000000ULL) != 0x7FF0000000000000ULL
			&& (BitCast<uint64>(Location.Y) & 0x7FF0000000000000ULL) != 0x7FF0000000000000ULL
			&& (BitCast<uint64>(Location.Z) & 0x7FF0000000000000ULL) != 0x7FF0000000000000ULL;
	}

	bool TryMeasureCandidate(const FVector& Origin, const FVector& TargetLocation,
		double EffectiveRangeSq, double& OutDistanceSq, EPGXInteractionResultCode& OutFailCode)
	{
		if (!IsValidFiniteLocation(TargetLocation))
		{
			OutFailCode = EPGXInteractionResultCode::InvalidTarget;
			return false;
		}

		OutDistanceSq = FVector::DistSquared(Origin, TargetLocation);
		if (!FMath::IsFinite(OutDistanceSq) || OutDistanceSq > EffectiveRangeSq)
		{
			OutFailCode = EPGXInteractionResultCode::TargetOutOfRange;
			return false;
		}
		return true;
	}

}

UPGXInteractionComponent::UPGXInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UPGXInteractionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UPGXInteractionComponent, InteractionRange);
	DOREPLIFETIME(UPGXInteractionComponent, RegisteredTargets);
	DOREPLIFETIME(UPGXInteractionComponent, InteractionRecords);
}

void UPGXInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const bool bBroadcast = EndPlayReason != EEndPlayReason::Destroyed && EndPlayReason != EEndPlayReason::LevelTransition && EndPlayReason != EEndPlayReason::EndPlayInEditor;
	CleanupComponentState(bBroadcast);
	Super::EndPlay(EndPlayReason);
}

void UPGXInteractionComponent::OnUnregister()
{
	CleanupComponentState(false);
	Super::OnUnregister();
}

void UPGXInteractionComponent::CleanupComponentState(bool bBroadcastEvents)
{
	UWorld* World = GetWorld();
	if (IsValid(World) && !World->bIsTearingDown)
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		for (TPair<FPGXInteractionHandle, FTimerHandle>& Pair : ActiveHoldTimers)
		{
			TimerManager.ClearTimer(Pair.Value);
		}
	}
	ActiveHoldTimers.Reset();

	for (const FPGXInteractableTarget& Target : RegisteredTargets)
	{
		if (AActor* BoundActor = Target.TargetActor.Get(); IsValid(BoundActor))
		{
			BoundActor->OnDestroyed.RemoveDynamic(this, &UPGXInteractionComponent::HandleTargetActorDestroyed);
		}
	}

	TArray<FPGXInteractionRecord> CancelledRecords;
	const double NowSeconds = GetCurrentTimeSeconds();
	for (FPGXInteractionRecord& Record : InteractionRecords)
	{
		if (IsRecordActive(Record))
		{
			Record.State = EPGXInteractionActionState::Cancelled;
			Record.ResultCode = EPGXInteractionResultCode::Success;
			Record.Message = TEXT("Interaction component torn down; active action cancelled.");
			Record.ResolvedTimeSeconds = NowSeconds;
			CancelledRecords.Add(Record);
		}
	}

	if (bBroadcastEvents)
	{
		AActor* OwnerActor = GetOwner();
		for (const FPGXInteractionRecord& CancelledRecord : CancelledRecords)
		{
			const FPGXInteractableTarget* Target = FindTarget(CancelledRecord.TargetHandle);
			BroadcastLifecycleEvent(
				CancelledRecord,
				EPGXInteractionActionState::Cancelled,
				OwnerActor,
				Target ? Target->TargetActor.Get() : nullptr,
				Target ? Target->TargetTag : FGameplayTag());
		}
	}

	if (FocusedTargetHandle.IsValid())
	{
		FocusedTargetHandle = FPGXInteractionHandle();
		if (bBroadcastEvents)
		{
			BroadcastFocusEvent(FPGXInteractionPromptSnapshot());
		}
	}

	RegisteredTargets.Reset();
}

bool UPGXInteractionComponent::HasMutationAuthority() const
{
	if (const UWorld* World = GetWorld())
	{
		if (World->GetNetMode() == NM_Client)
		{
			const AActor* OwnerActor = GetOwner();
			return !IsValid(OwnerActor) || OwnerActor->HasAuthority();
		}
	}
	return true;
}

bool UPGXInteractionComponent::HasSameWorldContext(const AActor* Interactor, const AActor* TargetActor) const
{
	const UWorld* CompWorld = GetWorld();
	const UWorld* TargetWorld = TargetActor ? TargetActor->GetWorld() : nullptr;
	const UWorld* InteractorWorld = Interactor ? Interactor->GetWorld() : nullptr;

	if (CompWorld && TargetActor && TargetWorld != CompWorld)
	{
		return false;
	}
	if (CompWorld && Interactor && InteractorWorld != CompWorld)
	{
		return false;
	}
	if (Interactor && TargetActor && InteractorWorld != TargetWorld)
	{
		return false;
	}
	return true;
}

double UPGXInteractionComponent::GetCurrentTimeSeconds() const
{
	if (const UWorld* World = GetWorld())
	{
		return World->GetTimeSeconds();
	}
	return FPlatformTime::Seconds();
}

FPGXInteractionResult UPGXInteractionComponent::RegisterTarget(AActor* TargetActor, FGameplayTag TargetTag, FText PromptText, int32 Priority)
{
	return RegisterTargetConfigured(TargetActor, TargetTag, MoveTemp(PromptText), Priority, nullptr, FGameplayTag(), 0.0f);
}

FPGXInteractionResult UPGXInteractionComponent::RegisterTargetConfigured(
	AActor* TargetActor,
	FGameplayTag TargetTag,
	FText PromptText,
	int32 Priority,
	const UPGXInteractionCondition* Condition,
	FGameplayTag DefaultActionTag,
	float HoldDurationSeconds)
{
	if (!HasMutationAuthority())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::Unauthorized, EPGXInteractionActionState::Failed, TEXT("Client lacks authority to register interaction target."));
	}

	if (!PGXInteractionInternal::IsUsableActor(TargetActor))
	{
		UE_LOG(LogPGXInteraction, Warning, TEXT("RegisterTarget rejected invalid, destroying, or CDO target actor."));
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidTarget, EPGXInteractionActionState::Failed, TEXT("Invalid interaction target."));
	}

	if (!HasSameWorldContext(GetOwner(), TargetActor))
	{
		UE_LOG(LogPGXInteraction, Warning, TEXT("RegisterTarget rejected cross-world target actor."));
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::WorldMismatch, EPGXInteractionActionState::Failed, TEXT("Target actor belongs to a different world context."));
	}

	if (Condition != nullptr && !IsValid(Condition))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::ConditionFailed, EPGXInteractionActionState::Failed, TEXT("Invalid interaction condition."));
	}

	if (!FMath::IsFinite(HoldDurationSeconds) || HoldDurationSeconds < 0.0f)
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidAction, EPGXInteractionActionState::Failed, TEXT("Hold duration must be finite and non-negative."));
	}

	if (const FPGXInteractableTarget* ExistingTarget = FindTargetByActor(TargetActor))
	{
		UE_LOG(LogPGXInteraction, Warning, TEXT("RegisterTarget rejected duplicate registration for actor %s."), *TargetActor->GetName());
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::AlreadyActive, EPGXInteractionActionState::None, TEXT("Interaction target actor is already registered."), FPGXInteractionHandle(), ExistingTarget->Handle);
	}

	FPGXInteractableTarget Target;
	Target.Handle = FPGXInteractionHandle::NewHandle();
	Target.TargetActor = TargetActor;
	Target.TargetTag = TargetTag;
	Target.DefaultActionTag = DefaultActionTag;
	Target.PromptText = MoveTemp(PromptText);
	Target.Priority = Priority;
	Target.Condition = Condition;
	Target.HoldDurationSeconds = HoldDurationSeconds;
	RegisteredTargets.Add(Target);

	TargetActor->OnDestroyed.AddUniqueDynamic(this, &UPGXInteractionComponent::HandleTargetActorDestroyed);

	return FPGXInteractionResult::Success(FPGXInteractionHandle(), Target.Handle, EPGXInteractionActionState::None, TEXT("Interaction target registered."));
}

FPGXInteractionResult UPGXInteractionComponent::UnregisterTarget(FPGXInteractionHandle TargetHandle)
{
	if (!HasMutationAuthority())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::Unauthorized, EPGXInteractionActionState::Failed, TEXT("Client lacks authority to unregister interaction target."), FPGXInteractionHandle(), TargetHandle);
	}

	if (!TargetHandle.IsValid())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidTarget, EPGXInteractionActionState::Failed, TEXT("Invalid target handle."), FPGXInteractionHandle(), TargetHandle);
	}

	const int32 TargetIndex = RegisteredTargets.IndexOfByPredicate([TargetHandle](const FPGXInteractableTarget& Target)
	{
		return Target.Handle.Id == TargetHandle.Id;
	});

	if (TargetIndex == INDEX_NONE)
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::TargetNotRegistered, EPGXInteractionActionState::Failed, TEXT("Interaction target not registered."), FPGXInteractionHandle(), TargetHandle);
	}

	const FPGXInteractableTarget RemovedTarget = RegisteredTargets[TargetIndex];
	RegisteredTargets.RemoveAt(TargetIndex);

	if (AActor* BoundActor = RemovedTarget.TargetActor.Get(); IsValid(BoundActor))
	{
		BoundActor->OnDestroyed.RemoveDynamic(this, &UPGXInteractionComponent::HandleTargetActorDestroyed);
	}

	FPGXInteractionHandle CancelledActionHandle;
	TArray<FPGXInteractionRecord> CancelledRecords;
	const double NowSeconds = GetCurrentTimeSeconds();
	for (FPGXInteractionRecord& Record : InteractionRecords)
	{
		if (Record.TargetHandle.Id == TargetHandle.Id && IsRecordActive(Record))
		{
			Record.State = EPGXInteractionActionState::Cancelled;
			Record.ResultCode = EPGXInteractionResultCode::Success;
			Record.Message = TEXT("Interaction target unregistered; action cancelled.");
			Record.ResolvedTimeSeconds = NowSeconds;
			ClearHoldTimer(Record.ActionHandle);
			if (!CancelledActionHandle.IsValid())
			{
				CancelledActionHandle = Record.ActionHandle;
			}
			CancelledRecords.Add(Record);
		}
	}

	EnforceResolvedHistoryLimit();

	if (FocusedTargetHandle == TargetHandle)
	{
		FocusedTargetHandle = FPGXInteractionHandle();
		BroadcastFocusEvent(FPGXInteractionPromptSnapshot());
	}

	AActor* OwnerActor = GetOwner();
	AActor* TargetActor = RemovedTarget.TargetActor.Get();
	for (const FPGXInteractionRecord& CancelledRecord : CancelledRecords)
	{
		BroadcastLifecycleEvent(CancelledRecord, EPGXInteractionActionState::Cancelled, OwnerActor, TargetActor, RemovedTarget.TargetTag);
	}

	const EPGXInteractionActionState ResultState = CancelledActionHandle.IsValid()
		? EPGXInteractionActionState::Cancelled
		: EPGXInteractionActionState::None;

	return FPGXInteractionResult::Success(
		CancelledActionHandle,
		TargetHandle,
		ResultState,
		CancelledActionHandle.IsValid() ? TEXT("Interaction target unregistered and active action cancelled.") : TEXT("Interaction target unregistered."));
}

void UPGXInteractionComponent::HandleTargetActorDestroyed(AActor* DestroyedActor)
{
	TArray<FPGXInteractionHandle> HandlesToRemove;
	for (const FPGXInteractableTarget& Target : RegisteredTargets)
	{
		const AActor* RegisteredActor = Target.TargetActor.Get();
		if (RegisteredActor == DestroyedActor || !IsValid(RegisteredActor))
		{
			HandlesToRemove.Add(Target.Handle);
		}
	}

	for (const FPGXInteractionHandle& Handle : HandlesToRemove)
	{
		UnregisterTarget(Handle);
	}
}

FPGXInteractionResult UPGXInteractionComponent::ValidateTarget(FPGXInteractionHandle TargetHandle) const
{
	if (!TargetHandle.IsValid())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::TargetNotRegistered, EPGXInteractionActionState::Failed, TEXT("Interaction target not registered."), FPGXInteractionHandle(), TargetHandle);
	}

	const FPGXInteractableTarget* Target = FindTarget(TargetHandle);
	if (!Target)
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::TargetNotRegistered, EPGXInteractionActionState::Failed, TEXT("Interaction target not registered."), FPGXInteractionHandle(), TargetHandle);
	}

	AActor* TargetActor = Target->TargetActor.Get();
	if (!PGXInteractionInternal::IsUsableActor(TargetActor))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidTarget, EPGXInteractionActionState::Failed, TEXT("Interaction target actor is invalid."), FPGXInteractionHandle(), TargetHandle);
	}

	if (!HasSameWorldContext(GetOwner(), TargetActor))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::WorldMismatch, EPGXInteractionActionState::Failed, TEXT("Interaction target actor is in a different world."), FPGXInteractionHandle(), TargetHandle);
	}

	return FPGXInteractionResult::Success(FPGXInteractionHandle(), TargetHandle, EPGXInteractionActionState::None, TEXT("Interaction target valid."));
}

FPGXInteractionResult UPGXInteractionComponent::BeginInteraction(FPGXInteractionHandle TargetHandle, FGameplayTag ActionTag)
{
	if (!HasMutationAuthority())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::Unauthorized, EPGXInteractionActionState::Failed, TEXT("Client lacks authority to begin interaction."), FPGXInteractionHandle(), TargetHandle);
	}

	const FPGXInteractionResult TargetResult = ValidateTarget(TargetHandle);
	if (!TargetResult.bSuccess)
	{
		return TargetResult;
	}
	if (!ActionTag.IsValid())
	{
		UE_LOG(LogPGXInteraction, Warning, TEXT("BeginInteraction rejected invalid ActionTag."));
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidAction, EPGXInteractionActionState::Failed, TEXT("Invalid interaction action tag."), FPGXInteractionHandle(), TargetHandle);
	}

	const FPGXInteractableTarget* Target = FindTarget(TargetHandle);
	if (!Target)
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::TargetNotRegistered, EPGXInteractionActionState::Failed, TEXT("Interaction target not registered."), FPGXInteractionHandle(), TargetHandle);
	}

	AActor* TargetActor = Target->TargetActor.Get();
	AActor* OwnerActor = GetOwner();
	const FGameplayTag TargetTag = Target->TargetTag;
	const TObjectPtr<const UPGXInteractionCondition> TargetCondition = Target->Condition;
	const float TargetHoldDuration = Target->HoldDurationSeconds;

	for (const FPGXInteractionRecord& Record : InteractionRecords)
	{
		if (IsRecordActive(Record))
		{
			if (Record.TargetHandle.Id == TargetHandle.Id)
			{
				return FPGXInteractionResult::Failure(EPGXInteractionResultCode::AlreadyActive, Record.State, TEXT("Interaction already active for target."), Record.ActionHandle, TargetHandle);
			}
			const FPGXInteractableTarget* OtherTarget = FindTarget(Record.TargetHandle);
			if (OtherTarget && OtherTarget->TargetActor.Get() == TargetActor)
			{
				return FPGXInteractionResult::Failure(EPGXInteractionResultCode::AlreadyActive, Record.State, TEXT("Interaction already active for target actor."), Record.ActionHandle, TargetHandle);
			}
		}
	}

	if (IsValid(OwnerActor) && OwnerActor->GetRootComponent() && TargetActor->GetRootComponent())
	{
		const double EffectiveRange = (FMath::IsFinite(InteractionRange) && InteractionRange >= 0.0f) ? static_cast<double>(InteractionRange) : 0.0;
		const FVector OwnerLoc = OwnerActor->GetActorLocation();
		const FVector TargetLoc = TargetActor->GetActorLocation();
		if (!PGXInteractionInternal::IsValidFiniteLocation(OwnerLoc) || !PGXInteractionInternal::IsValidFiniteLocation(TargetLoc)
			|| FVector::DistSquared(OwnerLoc, TargetLoc) > FMath::Square(EffectiveRange))
		{
			return FPGXInteractionResult::Failure(EPGXInteractionResultCode::TargetOutOfRange, EPGXInteractionActionState::Failed, TEXT("Interaction target is out of range."), FPGXInteractionHandle(), TargetHandle);
		}
	}

	const bool bImplementsInteractable = TargetActor->GetClass()->ImplementsInterface(UPGXInteractable::StaticClass());
	if (bRequireInteractableForBegin && !bImplementsInteractable)
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidInterface, EPGXInteractionActionState::Failed, TEXT("Interaction target does not implement IPGXInteractable."), FPGXInteractionHandle(), TargetHandle);
	}

	if (bImplementsInteractable)
	{
		AActor* EffectiveInteractor = OwnerActor ? OwnerActor : TargetActor;
		if (!IPGXInteractable::Execute_CanInteract(TargetActor, EffectiveInteractor))
		{
			return FPGXInteractionResult::Failure(EPGXInteractionResultCode::ConditionFailed, EPGXInteractionActionState::Failed, TEXT("Target CanInteract rejected interaction."), FPGXInteractionHandle(), TargetHandle);
		}
	}

	if (TargetCondition != nullptr)
	{
		if (!IsValid(TargetCondition))
		{
			return FPGXInteractionResult::Failure(EPGXInteractionResultCode::ConditionFailed, EPGXInteractionActionState::Failed, TEXT("Interaction condition is invalid."), FPGXInteractionHandle(), TargetHandle);
		}
		if (IsValid(OwnerActor))
		{
			if (!TargetCondition->EvaluateConditionForTarget(OwnerActor, TargetActor, ActionTag))
			{
				return FPGXInteractionResult::Failure(EPGXInteractionResultCode::ConditionFailed, EPGXInteractionActionState::Failed, TEXT("Interaction condition failed."), FPGXInteractionHandle(), TargetHandle);
			}
		}
		else if (!TargetCondition->EvaluateConditionForTarget(TargetActor, TargetActor, ActionTag))
		{
			return FPGXInteractionResult::Failure(EPGXInteractionResultCode::ConditionFailed, EPGXInteractionActionState::Failed, TEXT("Interaction condition failed."), FPGXInteractionHandle(), TargetHandle);
		}
	}

	FPGXInteractionRecord Record;
	Record.ActionHandle = FPGXInteractionHandle::NewHandle();
	Record.TargetHandle = TargetHandle;
	Record.ActionTag = ActionTag;
	Record.State = EPGXInteractionActionState::Started;
	Record.ResultCode = EPGXInteractionResultCode::Success;
	Record.Message = TEXT("Interaction started.");
	Record.StartedTimeSeconds = GetCurrentTimeSeconds();

	const FPGXInteractionHandle ActionHandle = Record.ActionHandle;
	InteractionRecords.Add(Record);

	if (TargetHoldDuration > 0.0f && FMath::IsFinite(TargetHoldDuration))
	{
		if (UWorld* World = GetWorld(); IsValid(World) && !World->bIsTearingDown)
		{
			FTimerHandle HoldHandle;
			World->GetTimerManager().SetTimer(
				HoldHandle,
				FTimerDelegate::CreateUObject(this, &UPGXInteractionComponent::HandleHoldTimerExpired, ActionHandle),
				TargetHoldDuration,
				false);
			ActiveHoldTimers.Add(ActionHandle, HoldHandle);
		}
	}

	BroadcastLifecycleEvent(Record, EPGXInteractionActionState::Started, OwnerActor, TargetActor, TargetTag);

	if (bImplementsInteractable && PGXInteractionInternal::IsUsableActor(TargetActor))
	{
		IPGXInteractable::Execute_OnInteract(TargetActor, OwnerActor ? OwnerActor : TargetActor);
	}

	if (const FPGXInteractionRecord* PostCallbackRecord = FindRecord(ActionHandle))
	{
		return FPGXInteractionResult::Success(ActionHandle, PostCallbackRecord->TargetHandle, PostCallbackRecord->State, PostCallbackRecord->Message);
	}

	return FPGXInteractionResult::Success(ActionHandle, TargetHandle, EPGXInteractionActionState::Started, TEXT("Interaction started."));
}

FPGXInteractionResult UPGXInteractionComponent::BeginInteractionRequest(const FPGXInteractionActionRequest& Request)
{
	if (!Request.IsValid())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidAction, EPGXInteractionActionState::Failed, TEXT("Invalid interaction action request."), FPGXInteractionHandle(), Request.TargetHandle);
	}

	if (FPGXInteractableTarget* Target = FindTargetMutable(Request.TargetHandle))
	{
		if (Request.HoldDurationSeconds > 0.0f)
		{
			Target->HoldDurationSeconds = Request.HoldDurationSeconds;
		}
	}

	return BeginInteraction(Request.TargetHandle, Request.ActionTag);
}

void UPGXInteractionComponent::HandleHoldTimerExpired(FPGXInteractionHandle ActionHandle)
{
	ActiveHoldTimers.Remove(ActionHandle);

	const FPGXInteractionRecord* Record = FindRecord(ActionHandle);
	if (!Record || !IsRecordActive(*Record))
	{
		return;
	}

	if (bCancelActiveHoldOnRangeExit)
	{
		const FPGXInteractableTarget* Target = FindTarget(Record->TargetHandle);
		AActor* OwnerActor = GetOwner();
		AActor* TargetActor = Target ? Target->TargetActor.Get() : nullptr;
		if (!PGXInteractionInternal::IsUsableActor(TargetActor))
		{
			CancelInteraction(ActionHandle);
			return;
		}

		if (IsValid(OwnerActor) && OwnerActor->GetRootComponent() && TargetActor->GetRootComponent())
		{
			const double EffectiveRange = (FMath::IsFinite(InteractionRange) && InteractionRange >= 0.0f) ? static_cast<double>(InteractionRange) : 0.0;
			if (FVector::DistSquared(OwnerActor->GetActorLocation(), TargetActor->GetActorLocation()) > FMath::Square(EffectiveRange))
			{
				CancelInteraction(ActionHandle);
				return;
			}
		}
	}

	CompleteInteraction(ActionHandle);
}

void UPGXInteractionComponent::ClearHoldTimer(FPGXInteractionHandle ActionHandle)
{
	FTimerHandle TimerHandle;
	if (ActiveHoldTimers.RemoveAndCopyValue(ActionHandle, TimerHandle))
	{
		if (UWorld* World = GetWorld(); IsValid(World))
		{
			World->GetTimerManager().ClearTimer(TimerHandle);
		}
	}
}

FPGXInteractionResult UPGXInteractionComponent::CompleteInteraction(FPGXInteractionHandle ActionHandle)
{
	if (!HasMutationAuthority())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::Unauthorized, EPGXInteractionActionState::Failed, TEXT("Client lacks authority to complete interaction."), ActionHandle);
	}

	FPGXInteractionRecord* Record = FindRecordMutable(ActionHandle);
	if (!Record)
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::NoActiveAction, EPGXInteractionActionState::Failed, TEXT("Interaction action not found."), ActionHandle);
	}
	if (!IsRecordActive(*Record))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::AlreadyResolved, Record->State, TEXT("Interaction action already resolved."), ActionHandle, Record->TargetHandle);
	}

	const FPGXInteractionHandle TargetHandle = Record->TargetHandle;
	const FPGXInteractableTarget* Target = FindTarget(TargetHandle);
	if (!Target)
	{
		Record->State = EPGXInteractionActionState::Cancelled;
		Record->ResultCode = EPGXInteractionResultCode::TargetNotRegistered;
		Record->Message = TEXT("Interaction target is no longer registered.");
		Record->ResolvedTimeSeconds = GetCurrentTimeSeconds();
		ClearHoldTimer(ActionHandle);
		const FPGXInteractionRecord Snapshot = *Record;
		EnforceResolvedHistoryLimit();
		BroadcastLifecycleEvent(Snapshot, EPGXInteractionActionState::Cancelled, GetOwner(), nullptr, FGameplayTag());
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::TargetNotRegistered, EPGXInteractionActionState::Cancelled, Snapshot.Message, ActionHandle, TargetHandle);
	}

	AActor* TargetActor = Target->TargetActor.Get();
	if (!PGXInteractionInternal::IsUsableActor(TargetActor))
	{
		Record->State = EPGXInteractionActionState::Cancelled;
		Record->ResultCode = EPGXInteractionResultCode::InvalidTarget;
		Record->Message = TEXT("Interaction target actor was destroyed or is invalid.");
		Record->ResolvedTimeSeconds = GetCurrentTimeSeconds();
		ClearHoldTimer(ActionHandle);
		const FPGXInteractionRecord Snapshot = *Record;
		EnforceResolvedHistoryLimit();
		BroadcastLifecycleEvent(Snapshot, EPGXInteractionActionState::Cancelled, GetOwner(), nullptr, Target->TargetTag);
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidTarget, EPGXInteractionActionState::Cancelled, Snapshot.Message, ActionHandle, TargetHandle);
	}

	Record->State = EPGXInteractionActionState::Completed;
	Record->ResultCode = EPGXInteractionResultCode::Success;
	Record->Message = TEXT("Interaction completed.");
	Record->ResolvedTimeSeconds = GetCurrentTimeSeconds();
	ClearHoldTimer(ActionHandle);

	const FPGXInteractionRecord Snapshot = *Record;
	const FGameplayTag TargetTag = Target->TargetTag;
	EnforceResolvedHistoryLimit();
	BroadcastLifecycleEvent(Snapshot, EPGXInteractionActionState::Completed, GetOwner(), TargetActor, TargetTag);
	return FPGXInteractionResult::Success(ActionHandle, TargetHandle, Snapshot.State, Snapshot.Message);
}

FPGXInteractionResult UPGXInteractionComponent::CancelInteraction(FPGXInteractionHandle ActionHandle)
{
	if (!HasMutationAuthority())
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::Unauthorized, EPGXInteractionActionState::Failed, TEXT("Client lacks authority to cancel interaction."), ActionHandle);
	}

	FPGXInteractionRecord* Record = FindRecordMutable(ActionHandle);
	if (!Record)
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::NoActiveAction, EPGXInteractionActionState::Failed, TEXT("Interaction action not found."), ActionHandle);
	}
	if (!IsRecordActive(*Record))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::AlreadyResolved, Record->State, TEXT("Interaction action already resolved."), ActionHandle, Record->TargetHandle);
	}

	Record->State = EPGXInteractionActionState::Cancelled;
	Record->ResultCode = EPGXInteractionResultCode::Success;
	Record->Message = TEXT("Interaction cancelled.");
	Record->ResolvedTimeSeconds = GetCurrentTimeSeconds();
	ClearHoldTimer(ActionHandle);

	const FPGXInteractionRecord Snapshot = *Record;
	const FPGXInteractableTarget* Target = FindTarget(Snapshot.TargetHandle);
	AActor* TargetActor = Target ? Target->TargetActor.Get() : nullptr;
	const FGameplayTag TargetTag = Target ? Target->TargetTag : FGameplayTag();

	EnforceResolvedHistoryLimit();
	BroadcastLifecycleEvent(Snapshot, EPGXInteractionActionState::Cancelled, GetOwner(), TargetActor, TargetTag);
	return FPGXInteractionResult::Success(ActionHandle, Snapshot.TargetHandle, Snapshot.State, Snapshot.Message);
}

void UPGXInteractionComponent::EnforceResolvedHistoryLimit()
{
	const int32 Limit = FMath::Max(MaxResolvedRecordHistory, 1);
	int32 ResolvedCount = 0;
	for (const FPGXInteractionRecord& Record : InteractionRecords)
	{
		if (!IsRecordActive(Record))
		{
			++ResolvedCount;
		}
	}

	int32 ToRemove = ResolvedCount - Limit;
	if (ToRemove <= 0)
	{
		return;
	}

	for (int32 Index = 0; Index < InteractionRecords.Num() && ToRemove > 0;)
	{
		if (!IsRecordActive(InteractionRecords[Index]))
		{
			InteractionRecords.RemoveAt(Index);
			--ToRemove;
		}
		else
		{
			++Index;
		}
	}
}

int32 UPGXInteractionComponent::CleanupResolvedInteractions()
{
	const int32 BeforeCount = InteractionRecords.Num();
	InteractionRecords.RemoveAll([this](const FPGXInteractionRecord& Record)
	{
		return !IsRecordActive(Record);
	});
	return BeforeCount - InteractionRecords.Num();
}

FPGXInteractionResult UPGXInteractionComponent::EvaluateConditionTyped(const UPGXInteractionCondition* Condition, AActor* Interactor) const
{
	return EvaluateConditionForTargetTyped(Condition, Interactor, nullptr, FGameplayTag());
}

FPGXInteractionResult UPGXInteractionComponent::EvaluateConditionForTargetTyped(
	const UPGXInteractionCondition* Condition,
	AActor* Interactor,
	AActor* TargetActor,
	FGameplayTag ActionTag) const
{
	if (!PGXInteractionInternal::IsUsableActor(Interactor))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::InvalidInteractor, EPGXInteractionActionState::Failed, TEXT("Invalid interactor actor."));
	}
	if (!Condition)
	{
		return FPGXInteractionResult::Success(FPGXInteractionHandle(), FPGXInteractionHandle(), EPGXInteractionActionState::None, TEXT("No interaction condition supplied."));
	}
	if (!IsValid(Condition))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::ConditionFailed, EPGXInteractionActionState::Failed, TEXT("Interaction condition object is invalid."));
	}

	const bool bConditionPassed = TargetActor
		? Condition->EvaluateConditionForTarget(Interactor, TargetActor, ActionTag)
		: Condition->EvaluateCondition(Interactor);
	return bConditionPassed
		? FPGXInteractionResult::Success(FPGXInteractionHandle(), FPGXInteractionHandle(), EPGXInteractionActionState::None, TEXT("Interaction condition passed."))
		: FPGXInteractionResult::Failure(EPGXInteractionResultCode::ConditionFailed, EPGXInteractionActionState::Failed, TEXT("Interaction condition failed."));
}

bool UPGXInteractionComponent::PassesSpatialChecks(
	const AActor* Interactor,
	const AActor* TargetActor,
	FVector Origin,
	double EffectiveRangeSq,
	double& OutDistanceSq,
	EPGXInteractionResultCode& OutFailCode) const
{
	const FVector TargetLocation = TargetActor->GetActorLocation();
	if (!PGXInteractionInternal::TryMeasureCandidate(Origin, TargetLocation, EffectiveRangeSq, OutDistanceSq, OutFailCode))
	{
		return false;
	}

	if (FMath::IsFinite(MaxFacingAngleDegrees) && MaxFacingAngleDegrees > 0.0f && MaxFacingAngleDegrees < 180.0f && OutDistanceSq > KINDA_SMALL_NUMBER)
	{
		const FVector Forward = Interactor->GetActorForwardVector().GetSafeNormal();
		const FVector ToTarget = (TargetLocation - Origin).GetSafeNormal();
		if (!Forward.IsNearlyZero() && !ToTarget.IsNearlyZero())
		{
			const double CosThreshold = FMath::Cos(FMath::DegreesToRadians(static_cast<double>(MaxFacingAngleDegrees)));
			if (FVector::DotProduct(Forward, ToTarget) < CosThreshold)
			{
				OutFailCode = EPGXInteractionResultCode::TargetOutOfRange;
				return false;
			}
		}
	}

	if (bCheckLineOfSight)
	{
		if (const UWorld* World = GetWorld(); IsValid(World) && !World->bIsTearingDown)
		{
			FHitResult HitResult;
			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PGXInteractionLOS), false);
			QueryParams.AddIgnoredActor(Interactor);
			QueryParams.AddIgnoredActor(TargetActor);
			if (const AActor* OwnerActor = GetOwner())
			{
				QueryParams.AddIgnoredActor(OwnerActor);
			}
			if (World->LineTraceSingleByChannel(HitResult, Origin, TargetLocation, ECC_Visibility, QueryParams))
			{
				if (HitResult.GetActor() != TargetActor)
				{
					OutFailCode = EPGXInteractionResultCode::TargetOutOfRange;
					return false;
				}
			}
		}
	}

	return true;
}

FPGXInteractionQueryResult UPGXInteractionComponent::QueryBestTargetFromOwner(float MaxRange, bool bRequireInteractableInterface) const
{
	AActor* OwnerActor = GetOwner();
	if (!PGXInteractionInternal::IsUsableActor(OwnerActor))
	{
		UE_LOG(LogPGXInteraction, Warning, TEXT("QueryBestTargetFromOwner rejected missing or invalid owner."));
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::OwnerMissing, TEXT("Interaction component has no valid owner actor."));
	}

	if (!IsValid(GetWorld()))
	{
		UE_LOG(LogPGXInteraction, Warning, TEXT("QueryBestTargetFromOwner rejected unavailable world."));
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::WorldUnavailable, TEXT("Interaction component has no valid world."));
	}

	return QueryBestTargetFromLocation(OwnerActor, OwnerActor->GetActorLocation(), MaxRange, bRequireInteractableInterface);
}

FPGXInteractionQueryResult UPGXInteractionComponent::QueryBestTargetFromLocation(AActor* Interactor, FVector Origin, float MaxRange, bool bRequireInteractableInterface) const
{
	if (!PGXInteractionInternal::IsUsableActor(Interactor))
	{
		UE_LOG(LogPGXInteraction, Warning, TEXT("QueryBestTargetFromLocation rejected invalid or CDO interactor."));
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidInteractor, TEXT("Invalid interactor actor."));
	}

	if (!PGXInteractionInternal::IsValidFiniteLocation(Origin))
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidInteractor, TEXT("Query origin contains non-finite coordinates."));
	}

	if (!PGXInteractionInternal::IsStrictFiniteFloat(MaxRange))
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidAction, TEXT("Query MaxRange must be finite and non-negative, or -1 to use component range."));
	}

	const bool bUseCustomRange = (MaxRange != -1.0f);
	if (bUseCustomRange && MaxRange < 0.0f)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidAction, TEXT("Query MaxRange must be finite and non-negative, or -1 to use component range."));
	}

	if (!bUseCustomRange && (!PGXInteractionInternal::IsStrictFiniteFloat(InteractionRange) || InteractionRange < 0.0f))
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidAction, TEXT("Component InteractionRange is non-finite or negative."));
	}

	const double EffectiveRange = bUseCustomRange ? static_cast<double>(MaxRange) : static_cast<double>(InteractionRange);
	const double EffectiveRangeSq = FMath::Square(EffectiveRange);
	const FPGXInteractableTarget* BestTarget = nullptr;
	double BestDistanceSq = TNumericLimits<double>::Max();
	bool bSawValidActor = false;
	bool bSawOutOfRangeTarget = false;
	bool bSawInvalidInterfaceTarget = false;
	bool bSawConditionFailed = false;
	bool bSawWorldMismatch = false;

	for (const FPGXInteractableTarget& Target : RegisteredTargets)
	{
		AActor* TargetActor = Target.TargetActor.Get();
		if (!PGXInteractionInternal::IsUsableActor(TargetActor))
		{
			continue;
		}

		if (!HasSameWorldContext(Interactor, TargetActor))
		{
			bSawWorldMismatch = true;
			continue;
		}

		bSawValidActor = true;

		double DistanceSq = 0.0;
		EPGXInteractionResultCode SpatialFailCode = EPGXInteractionResultCode::TargetOutOfRange;
		if (!PassesSpatialChecks(Interactor, TargetActor, Origin, EffectiveRangeSq, DistanceSq, SpatialFailCode))
		{
			if (SpatialFailCode == EPGXInteractionResultCode::TargetOutOfRange)
			{
				bSawOutOfRangeTarget = true;
			}
			continue;
		}

		const bool bImplementsInteractable = TargetActor->GetClass()->ImplementsInterface(UPGXInteractable::StaticClass());
		if (bRequireInteractableInterface && !bImplementsInteractable)
		{
			bSawInvalidInterfaceTarget = true;
			continue;
		}

		if (bImplementsInteractable && !IPGXInteractable::Execute_CanInteract(TargetActor, Interactor))
		{
			bSawConditionFailed = true;
			continue;
		}

		if (Target.Condition != nullptr)
		{
			const FGameplayTag EvalActionTag = Target.DefaultActionTag.IsValid()
				? Target.DefaultActionTag
				: TAG_PGX_Interaction_Action_Default.GetTag();
			if (!IsValid(Target.Condition) || !Target.Condition->EvaluateConditionForTarget(Interactor, TargetActor, EvalActionTag))
			{
				bSawConditionFailed = true;
				continue;
			}
		}

		const bool bBetterPriority = !BestTarget || Target.Priority > BestTarget->Priority;
		const bool bSamePriorityCloser = BestTarget && Target.Priority == BestTarget->Priority && DistanceSq < BestDistanceSq;
		const bool bTieBreaker = BestTarget && Target.Priority == BestTarget->Priority && FMath::IsNearlyEqual(DistanceSq, BestDistanceSq) && Target.Handle.Id < BestTarget->Handle.Id;
		if (bBetterPriority || bSamePriorityCloser || bTieBreaker)
		{
			BestTarget = &Target;
			BestDistanceSq = DistanceSq;
		}
	}

	if (BestTarget)
	{
		const FGameplayTag ResolvedActionTag = BestTarget->DefaultActionTag.IsValid()
			? BestTarget->DefaultActionTag
			: TAG_PGX_Interaction_Action_Default.GetTag();
		return BuildPromptSnapshot(BestTarget->Handle, ResolvedActionTag, static_cast<float>(FMath::Sqrt(BestDistanceSq)));
	}

	if (bSawConditionFailed)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::ConditionFailed, TEXT("Candidate target failed interaction conditions or CanInteract."));
	}

	if (bSawInvalidInterfaceTarget)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidInterface, TEXT("Candidate target does not implement PGXInteractable."));
	}

	if (bSawOutOfRangeTarget)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::TargetOutOfRange, TEXT("No interaction target is inside configured range."));
	}

	if (bSawWorldMismatch)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::WorldMismatch, TEXT("No interaction target belongs to the interactor world."));
	}

	if (!bSawValidActor)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::NoTargetFound, TEXT("No valid interaction targets are registered."));
	}

	return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::NoTargetFound, TEXT("No interaction target matched the query."));
}

FPGXInteractionQueryResult UPGXInteractionComponent::UpdateFocus(float MaxRange, bool bRequireInteractableInterface)
{
	const FPGXInteractionQueryResult QueryResult = QueryBestTargetFromOwner(MaxRange, bRequireInteractableInterface);
	const FPGXInteractionHandle NewFocusHandle = QueryResult.bSuccess ? QueryResult.PromptSnapshot.TargetHandle : FPGXInteractionHandle();
	if (NewFocusHandle != FocusedTargetHandle)
	{
		FocusedTargetHandle = NewFocusHandle;
		BroadcastFocusEvent(QueryResult.bSuccess ? QueryResult.PromptSnapshot : FPGXInteractionPromptSnapshot());
	}
	return QueryResult;
}

FPGXInteractionQueryResult UPGXInteractionComponent::BuildPromptSnapshot(FPGXInteractionHandle TargetHandle, FGameplayTag ActionTag, float Distance) const
{
	if (!FMath::IsFinite(Distance) || Distance < 0.0f)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidAction, TEXT("Distance must be finite and non-negative."), TargetHandle);
	}

	if (!TargetHandle.IsValid())
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::TargetNotRegistered, TEXT("Interaction target not registered."), TargetHandle);
	}

	const FPGXInteractableTarget* Target = FindTarget(TargetHandle);
	if (!Target)
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::TargetNotRegistered, TEXT("Interaction target not registered."), TargetHandle);
	}

	AActor* TargetActor = Target->TargetActor.Get();
	if (!PGXInteractionInternal::IsUsableActor(TargetActor))
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::InvalidTarget, TEXT("Interaction target actor is invalid."), TargetHandle);
	}

	FText ResolvedPromptText = Target->PromptText;
	if (ResolvedPromptText.IsEmpty() && TargetActor->GetClass()->ImplementsInterface(UPGXInteractable::StaticClass()))
	{
		ResolvedPromptText = IPGXInteractable::Execute_GetInteractionPromptText(TargetActor);
	}

	const FGameplayTag ResolvedActionTag = ActionTag.IsValid()
		? ActionTag
		: (Target->DefaultActionTag.IsValid() ? Target->DefaultActionTag : TAG_PGX_Interaction_Action_Default.GetTag());

	FPGXInteractionPromptSnapshot Snapshot;
	Snapshot.bHasPrompt = !ResolvedPromptText.IsEmpty();
	Snapshot.bPresentationOnly = true;
	Snapshot.TargetHandle = Target->Handle;
	Snapshot.TargetTag = Target->TargetTag;
	Snapshot.ActionTag = ResolvedActionTag;
	Snapshot.PromptText = MoveTemp(ResolvedPromptText);
	Snapshot.Distance = Distance;
	Snapshot.Priority = Target->Priority;
	return FPGXInteractionQueryResult::Success(MoveTemp(Snapshot), TEXT("Interaction prompt snapshot built."));
}

bool UPGXInteractionComponent::HasTarget(FPGXInteractionHandle TargetHandle) const
{
	return FindTarget(TargetHandle) != nullptr;
}

int32 UPGXInteractionComponent::GetRegisteredTargetCount() const
{
	return RegisteredTargets.Num();
}

int32 UPGXInteractionComponent::GetActiveInteractionCount() const
{
	int32 ActiveCount = 0;
	for (const FPGXInteractionRecord& Record : InteractionRecords)
	{
		if (IsRecordActive(Record))
		{
			++ActiveCount;
		}
	}
	return ActiveCount;
}

int32 UPGXInteractionComponent::GetInteractionRecordCount() const
{
	return InteractionRecords.Num();
}

TArray<FPGXInteractableTarget> UPGXInteractionComponent::GetTargetsSnapshot() const
{
	TArray<FPGXInteractableTarget> Snapshot = RegisteredTargets;
	Snapshot.StableSort([](const FPGXInteractableTarget& Left, const FPGXInteractableTarget& Right)
	{
		if (Left.Priority != Right.Priority)
		{
			return Left.Priority > Right.Priority;
		}
		return Left.Handle.Id < Right.Handle.Id;
	});
	return Snapshot;
}

TArray<FPGXInteractionRecord> UPGXInteractionComponent::GetInteractionRecordsSnapshot() const
{
	return InteractionRecords;
}

FPGXInteractableTarget* UPGXInteractionComponent::FindTargetMutable(FPGXInteractionHandle TargetHandle)
{
	if (!TargetHandle.IsValid())
	{
		return nullptr;
	}
	return RegisteredTargets.FindByPredicate([TargetHandle](const FPGXInteractableTarget& Target)
	{
		return Target.Handle.Id == TargetHandle.Id;
	});
}

const FPGXInteractableTarget* UPGXInteractionComponent::FindTarget(FPGXInteractionHandle TargetHandle) const
{
	if (!TargetHandle.IsValid())
	{
		return nullptr;
	}
	return RegisteredTargets.FindByPredicate([TargetHandle](const FPGXInteractableTarget& Target)
	{
		return Target.Handle.Id == TargetHandle.Id;
	});
}

const FPGXInteractableTarget* UPGXInteractionComponent::FindTargetByActor(const AActor* TargetActor) const
{
	if (!IsValid(TargetActor))
	{
		return nullptr;
	}
	return RegisteredTargets.FindByPredicate([TargetActor](const FPGXInteractableTarget& Target)
	{
		return Target.TargetActor.Get() == TargetActor;
	});
}

FPGXInteractionRecord* UPGXInteractionComponent::FindRecordMutable(FPGXInteractionHandle ActionHandle)
{
	if (!ActionHandle.IsValid())
	{
		return nullptr;
	}
	return InteractionRecords.FindByPredicate([ActionHandle](const FPGXInteractionRecord& Record)
	{
		return Record.ActionHandle.Id == ActionHandle.Id;
	});
}

const FPGXInteractionRecord* UPGXInteractionComponent::FindRecord(FPGXInteractionHandle ActionHandle) const
{
	if (!ActionHandle.IsValid())
	{
		return nullptr;
	}
	return InteractionRecords.FindByPredicate([ActionHandle](const FPGXInteractionRecord& Record)
	{
		return Record.ActionHandle.Id == ActionHandle.Id;
	});
}

bool UPGXInteractionComponent::IsRecordActive(const FPGXInteractionRecord& Record) const
{
	return Record.State == EPGXInteractionActionState::Requested || Record.State == EPGXInteractionActionState::Started;
}

void UPGXInteractionComponent::BroadcastLifecycleEvent(
	const FPGXInteractionRecord& Record,
	EPGXInteractionActionState EventState,
	AActor* Interactor,
	AActor* TargetActor,
	FGameplayTag TargetTag)
{
	switch (EventState)
	{
	case EPGXInteractionActionState::Started:
		OnInteractionStartedNative.Broadcast(Record);
		OnInteractionStarted.Broadcast(Record);
		break;
	case EPGXInteractionActionState::Completed:
		OnInteractionCompletedNative.Broadcast(Record);
		OnInteractionCompleted.Broadcast(Record);
		break;
	case EPGXInteractionActionState::Cancelled:
		OnInteractionCancelledNative.Broadcast(Record);
		OnInteractionCancelled.Broadcast(Record);
		break;
	default:
		break;
	}

	if (UWorld* World = GetWorld(); IsValid(World) && !World->bIsTearingDown)
	{
		if (UGameInstance* GI = World->GetGameInstance(); IsValid(GI))
		{
			if (UPGXMessageSubsystem* MessageBus = GI->GetSubsystem<UPGXMessageSubsystem>(); IsValid(MessageBus))
			{
				FPGXInteractionChangeEvent EventPayload;
				EventPayload.EventTag = TAG_PGX_Interaction_Event_Changed.GetTag();
				EventPayload.ActionHandle = Record.ActionHandle;
				EventPayload.TargetHandle = Record.TargetHandle;
				EventPayload.TargetTag = TargetTag;
				EventPayload.ActionTag = Record.ActionTag;
				EventPayload.State = Record.State;
				EventPayload.ResultCode = Record.ResultCode;
				EventPayload.Interactor = Interactor;
				EventPayload.TargetActor = TargetActor;
				EventPayload.TimestampSeconds = GetCurrentTimeSeconds();
				MessageBus->BroadcastMessage(TAG_PGX_Interaction_Event_Changed.GetTag(), EventPayload);
			}
		}
	}
}

void UPGXInteractionComponent::BroadcastFocusEvent(const FPGXInteractionPromptSnapshot& Snapshot)
{
	OnFocusChangedNative.Broadcast(Snapshot);
	OnFocusChanged.Broadcast(Snapshot);

	if (UWorld* World = GetWorld(); IsValid(World) && !World->bIsTearingDown)
	{
		if (UGameInstance* GI = World->GetGameInstance(); IsValid(GI))
		{
			if (UPGXMessageSubsystem* MessageBus = GI->GetSubsystem<UPGXMessageSubsystem>(); IsValid(MessageBus))
			{
				MessageBus->BroadcastMessage(TAG_PGX_Interaction_Event_FocusChanged.GetTag(), Snapshot);
			}
		}
	}
}

FPGXJsonValue UPGXInteractionComponent::ToJson() const
{
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXInteractionRuntime"));
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetNumberField(TEXT("InteractionRange"), FMath::IsFinite(InteractionRange) ? InteractionRange : 200.0f);
	DataObj->SetBoolField(TEXT("bCheckLineOfSight"), bCheckLineOfSight);
	DataObj->SetNumberField(TEXT("MaxFacingAngleDegrees"), FMath::IsFinite(MaxFacingAngleDegrees) ? MaxFacingAngleDegrees : 180.0f);
	DataObj->SetBoolField(TEXT("bCancelActiveHoldOnRangeExit"), bCancelActiveHoldOnRangeExit);
	DataObj->SetBoolField(TEXT("bRequireInteractableForBegin"), bRequireInteractableForBegin);
	DataObj->SetNumberField(TEXT("MaxResolvedRecordHistory"), MaxResolvedRecordHistory);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	FPGXJsonValue Out;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXInteractionComponent::FromJson(const FPGXJsonValue& Json)
{
	const FPGXValidationResult EnvelopeCheck = PGXCoreObservability::ValidateJsonEnvelope(Json);
	if (!EnvelopeCheck.bValid)
	{
		return EnvelopeCheck;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MalformedJson"),
			TEXT("JsonString"),
			NSLOCTEXT("PGXInteraction", "ComponentMalformedJson", "Malformed JSON payload for UPGXInteractionComponent"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchema"),
			TEXT("schema"),
			NSLOCTEXT("PGXInteraction", "ComponentMissingSchema", "Missing schema object"));
	}

	FString ParsedType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	if (!ParsedType.IsEmpty() && ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("SchemaTypeMismatch"),
			TEXT("schema.type"),
			FText::Format(NSLOCTEXT("PGXInteraction", "ComponentTypeMismatch", "Schema type mismatch: expected {0}"), FText::FromString(GetClass()->GetName())));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (RootObj->TryGetObjectField(TEXT("data"), DataObj) && DataObj && DataObj->IsValid())
	{
		double ParsedRange = InteractionRange;
		if ((*DataObj)->TryGetNumberField(TEXT("InteractionRange"), ParsedRange))
		{
			if (!FMath::IsFinite(ParsedRange) || ParsedRange < 0.0)
			{
				return FPGXValidationResult::MakeFailure(
					TEXT("InvalidRange"),
					TEXT("InteractionRange"),
					NSLOCTEXT("PGXInteraction", "InvalidInteractionRange", "InteractionRange must be finite and non-negative"));
			}
		}

		double ParsedAngle = MaxFacingAngleDegrees;
		if ((*DataObj)->TryGetNumberField(TEXT("MaxFacingAngleDegrees"), ParsedAngle))
		{
			if (!FMath::IsFinite(ParsedAngle) || ParsedAngle < 0.0 || ParsedAngle > 180.0)
			{
				return FPGXValidationResult::MakeFailure(
					TEXT("InvalidAngle"),
					TEXT("MaxFacingAngleDegrees"),
					NSLOCTEXT("PGXInteraction", "InvalidFacingAngle", "MaxFacingAngleDegrees must be in [0, 180]"));
			}
		}

		double ParsedHistory = MaxResolvedRecordHistory;
		if ((*DataObj)->TryGetNumberField(TEXT("MaxResolvedRecordHistory"), ParsedHistory))
		{
			if (!FMath::IsFinite(ParsedHistory) || ParsedHistory < 1.0 || ParsedHistory > 4096.0)
			{
				return FPGXValidationResult::MakeFailure(
					TEXT("InvalidHistoryLimit"),
					TEXT("MaxResolvedRecordHistory"),
					NSLOCTEXT("PGXInteraction", "InvalidHistoryLimit", "MaxResolvedRecordHistory must be in [1, 4096]"));
			}
		}

		if ((*DataObj)->HasField(TEXT("InteractionRange")))
		{
			InteractionRange = static_cast<float>(ParsedRange);
		}
		if ((*DataObj)->HasField(TEXT("MaxFacingAngleDegrees")))
		{
			MaxFacingAngleDegrees = static_cast<float>(ParsedAngle);
		}
		if ((*DataObj)->HasField(TEXT("MaxResolvedRecordHistory")))
		{
			MaxResolvedRecordHistory = FMath::RoundToInt(ParsedHistory);
		}

		bool BoolVal = false;
		if ((*DataObj)->TryGetBoolField(TEXT("bCheckLineOfSight"), BoolVal))
		{
			bCheckLineOfSight = BoolVal;
		}
		if ((*DataObj)->TryGetBoolField(TEXT("bCancelActiveHoldOnRangeExit"), BoolVal))
		{
			bCancelActiveHoldOnRangeExit = BoolVal;
		}
		if ((*DataObj)->TryGetBoolField(TEXT("bRequireInteractableForBegin"), BoolVal))
		{
			bRequireInteractableForBegin = BoolVal;
		}
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXInteractionComponent::GetSchemaVersion() const
{
	return FName(TEXT("1.0.0"));
}

FPGXSchemaDescriptor UPGXInteractionComponent::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

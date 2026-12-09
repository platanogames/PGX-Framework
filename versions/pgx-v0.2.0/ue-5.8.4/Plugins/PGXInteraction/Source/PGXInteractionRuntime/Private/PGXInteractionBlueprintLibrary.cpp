// Copyright PGX Framework. All Rights Reserved.

#include "PGXInteractionBlueprintLibrary.h"
#include "PGXInteractionComponent.h"

FPGXInteractionResult UPGXInteractionBlueprintLibrary::RegisterTarget(
	UPGXInteractionComponent* Component,
	AActor* TargetActor,
	FGameplayTag TargetTag,
	FText PromptText,
	int32 Priority)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::OwnerMissing, EPGXInteractionActionState::Failed, TEXT("Interaction component is null or invalid."));
	}
	return Component->RegisterTarget(TargetActor, TargetTag, MoveTemp(PromptText), Priority);
}

FPGXInteractionResult UPGXInteractionBlueprintLibrary::UnregisterTarget(UPGXInteractionComponent* Component, FPGXInteractionHandle TargetHandle)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::OwnerMissing, EPGXInteractionActionState::Failed, TEXT("Interaction component is null or invalid."), FPGXInteractionHandle(), TargetHandle);
	}
	return Component->UnregisterTarget(TargetHandle);
}

FPGXInteractionResult UPGXInteractionBlueprintLibrary::BeginInteraction(
	UPGXInteractionComponent* Component,
	FPGXInteractionHandle TargetHandle,
	FGameplayTag ActionTag)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::OwnerMissing, EPGXInteractionActionState::Failed, TEXT("Interaction component is null or invalid."), FPGXInteractionHandle(), TargetHandle);
	}
	return Component->BeginInteraction(TargetHandle, ActionTag);
}

FPGXInteractionResult UPGXInteractionBlueprintLibrary::BeginInteractionRequest(UPGXInteractionComponent* Component, const FPGXInteractionActionRequest& Request)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::OwnerMissing, EPGXInteractionActionState::Failed, TEXT("Interaction component is null or invalid."), FPGXInteractionHandle(), Request.TargetHandle);
	}
	return Component->BeginInteractionRequest(Request);
}

FPGXInteractionResult UPGXInteractionBlueprintLibrary::CompleteInteraction(UPGXInteractionComponent* Component, FPGXInteractionHandle ActionHandle)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::OwnerMissing, EPGXInteractionActionState::Failed, TEXT("Interaction component is null or invalid."), ActionHandle);
	}
	return Component->CompleteInteraction(ActionHandle);
}

FPGXInteractionResult UPGXInteractionBlueprintLibrary::CancelInteraction(UPGXInteractionComponent* Component, FPGXInteractionHandle ActionHandle)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionResult::Failure(EPGXInteractionResultCode::OwnerMissing, EPGXInteractionActionState::Failed, TEXT("Interaction component is null or invalid."), ActionHandle);
	}
	return Component->CancelInteraction(ActionHandle);
}

FPGXInteractionQueryResult UPGXInteractionBlueprintLibrary::QueryBestTargetFromOwner(UPGXInteractionComponent* Component, float MaxRange, bool bRequireInteractableInterface)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::OwnerMissing, TEXT("Interaction component is null or invalid."));
	}
	return Component->QueryBestTargetFromOwner(MaxRange, bRequireInteractableInterface);
}

FPGXInteractionQueryResult UPGXInteractionBlueprintLibrary::UpdateFocus(UPGXInteractionComponent* Component, float MaxRange, bool bRequireInteractableInterface)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::OwnerMissing, TEXT("Interaction component is null or invalid."));
	}
	return Component->UpdateFocus(MaxRange, bRequireInteractableInterface);
}

FPGXInteractionQueryResult UPGXInteractionBlueprintLibrary::BuildPromptSnapshot(
	UPGXInteractionComponent* Component,
	FPGXInteractionHandle TargetHandle,
	FGameplayTag ActionTag,
	float Distance)
{
	if (!IsValid(Component))
	{
		return FPGXInteractionQueryResult::Failure(EPGXInteractionResultCode::OwnerMissing, TEXT("Interaction component is null or invalid."), TargetHandle);
	}
	return Component->BuildPromptSnapshot(TargetHandle, ActionTag, Distance);
}

TArray<FPGXInteractableTarget> UPGXInteractionBlueprintLibrary::GetTargetsSnapshot(const UPGXInteractionComponent* Component)
{
	return IsValid(Component) ? Component->GetTargetsSnapshot() : TArray<FPGXInteractableTarget>();
}

TArray<FPGXInteractionRecord> UPGXInteractionBlueprintLibrary::GetInteractionRecordsSnapshot(const UPGXInteractionComponent* Component)
{
	return IsValid(Component) ? Component->GetInteractionRecordsSnapshot() : TArray<FPGXInteractionRecord>();
}

FPGXValidationResult UPGXInteractionBlueprintLibrary::ResultToValidationResult(const FPGXInteractionResult& Result)
{
	return Result.ToValidationResult();
}

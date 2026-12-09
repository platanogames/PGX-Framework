// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAsyncAction_LoadFromSlot.h"
#include "PGXSaveSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Utils/FPGXSubsystemResolver.h"

// EN: Async latent action for loading a context from a specific slot
// ES: Accion latente async para cargar un contexto desde un slot especifico

UPGXAsyncAction_LoadFromSlot* UPGXAsyncAction_LoadFromSlot::LoadFromSlotAsync(
	UObject* WorldContextObject,
	FGameplayTag ContextTag,
	const FString& SlotName)
{
	UPGXAsyncAction_LoadFromSlot* Action = NewObject<UPGXAsyncAction_LoadFromSlot>();
	Action->RequestedContextTag = ContextTag;
	Action->RequestedSlotName = SlotName;
	Action->RegisteredWorldContext = WorldContextObject;
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

UWorld* UPGXAsyncAction_LoadFromSlot::GetWorld() const
{
	if (GEngine && RegisteredWorldContext.IsValid())
	{
		return GEngine->GetWorldFromContextObject(RegisteredWorldContext.Get(), EGetWorldErrorMode::ReturnNull);
	}
	return Super::GetWorld();
}

void UPGXAsyncAction_LoadFromSlot::Activate()
{
	const UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		OnFailure.Broadcast(RequestedSlotName, EPGXSaveResult::Failed);
		SetReadyToDestroy();
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	if (!IsValid(GI))
	{
		OnFailure.Broadcast(RequestedSlotName, EPGXSaveResult::Failed);
		SetReadyToDestroy();
		return;
	}

	UPGXSaveSubsystem* SaveSub = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI);
	if (!IsValid(SaveSub))
	{
		OnFailure.Broadcast(RequestedSlotName, EPGXSaveResult::Failed);
		SetReadyToDestroy();
		return;
	}

	CachedSaveSubsystem = SaveSub;
	TWeakObjectPtr<UPGXAsyncAction_LoadFromSlot> WeakThis(this);
	TWeakObjectPtr<UPGXSaveSubsystem> WeakSub(SaveSub);

	CompletedHandle = SaveSub->OnAsyncOperationCompletedNative.AddLambda(
		[WeakThis, WeakSub](const FGuid& OpHandle, EPGXSaveOperation /*Op*/, const FString& SlotName, EPGXSaveResult Result, UPGXSaveGame* /*SaveGame*/)
		{
			UPGXAsyncAction_LoadFromSlot* Self = WeakThis.Get();
			if (!Self || OpHandle != Self->PendingOperationHandle)
			{
				return;
			}

			if (UPGXSaveSubsystem* Sub = WeakSub.Get())
			{
				Sub->OnAsyncOperationCompletedNative.Remove(Self->CompletedHandle);
			}
			Self->CompletedHandle.Reset();

			if (Result == EPGXSaveResult::Success)
			{
				Self->OnSuccess.Broadcast(SlotName);
			}
			else
			{
				Self->OnFailure.Broadcast(SlotName, Result);
			}

			Self->SetReadyToDestroy();
		});

	EPGXSaveResult ImmediateError = EPGXSaveResult::Failed;
	PendingOperationHandle = SaveSub->LoadContextAsyncWithHandle(
		RequestedContextTag, RequestedSlotName, TEXT("UPGXAsyncAction_LoadFromSlot"),
		EPGXSaveOperation::Load, &ImmediateError);
	if (!PendingOperationHandle.IsValid())
	{
		if (CompletedHandle.IsValid())
		{
			SaveSub->OnAsyncOperationCompletedNative.Remove(CompletedHandle);
			CompletedHandle.Reset();
		}
		OnFailure.Broadcast(RequestedSlotName, ImmediateError);
		SetReadyToDestroy();
	}
}

void UPGXAsyncAction_LoadFromSlot::BeginDestroy()
{
	if (CompletedHandle.IsValid())
	{
		if (UPGXSaveSubsystem* SaveSub = CachedSaveSubsystem.Get())
		{
			SaveSub->OnAsyncOperationCompletedNative.Remove(CompletedHandle);
		}
		CompletedHandle.Reset();
	}

	Super::BeginDestroy();
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAsyncAction_Load.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveConfig.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Utils/FPGXSubsystemResolver.h"

// EN: Async latent action for loading with auto-resolved slot name
// ES: Accion latente async para cargar con slot auto-resuelto

UPGXAsyncAction_Load* UPGXAsyncAction_Load::LoadAsync(
	UObject* WorldContextObject,
	FGameplayTag ContextTag)
{
	UPGXAsyncAction_Load* Action = NewObject<UPGXAsyncAction_Load>();
	Action->RequestedContextTag = ContextTag;
	Action->RegisteredWorldContext = WorldContextObject;
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

UWorld* UPGXAsyncAction_Load::GetWorld() const
{
	if (GEngine && RegisteredWorldContext.IsValid())
	{
		return GEngine->GetWorldFromContextObject(RegisteredWorldContext.Get(), EGetWorldErrorMode::ReturnNull);
	}
	return Super::GetWorld();
}

void UPGXAsyncAction_Load::Activate()
{
	const UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		OnFailed.Broadcast(EPGXSaveResult::Failed);
		SetReadyToDestroy();
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	if (!IsValid(GI))
	{
		OnFailed.Broadcast(EPGXSaveResult::Failed);
		SetReadyToDestroy();
		return;
	}

	UPGXSaveSubsystem* SaveSub = FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(GI);
	if (!IsValid(SaveSub))
	{
		OnFailed.Broadcast(EPGXSaveResult::Failed);
		SetReadyToDestroy();
		return;
	}

	const UPGXSaveConfig* Config = SaveSub->GetContextConfig(RequestedContextTag);
	if (!Config)
	{
		OnFailed.Broadcast(EPGXSaveResult::ContextNotFound);
		SetReadyToDestroy();
		return;
	}

	ResolvedSlotName = (Config->SaveMode == EPGXSaveMode::SingleSlot)
		? TEXT("Save")
		: Config->QuickSaveSlotName;

	CachedSaveSubsystem = SaveSub;
	TWeakObjectPtr<UPGXAsyncAction_Load> WeakThis(this);
	TWeakObjectPtr<UPGXSaveSubsystem> WeakSub(SaveSub);

	CompletedHandle = SaveSub->OnAsyncOperationCompletedNative.AddLambda(
		[WeakThis, WeakSub](const FGuid& OpHandle, EPGXSaveOperation /*Op*/, const FString& /*SlotName*/, EPGXSaveResult Result, UPGXSaveGame* /*SaveGame*/)
		{
			UPGXAsyncAction_Load* Self = WeakThis.Get();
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
				Self->OnCompleted.Broadcast();
			}
			else
			{
				Self->OnFailed.Broadcast(Result);
			}

			Self->SetReadyToDestroy();
		});

	EPGXSaveResult ImmediateError = EPGXSaveResult::Failed;
	PendingOperationHandle = SaveSub->LoadContextAsyncWithHandle(
		RequestedContextTag, ResolvedSlotName, TEXT("UPGXAsyncAction_Load"),
		EPGXSaveOperation::Load, &ImmediateError);
	if (!PendingOperationHandle.IsValid())
	{
		if (CompletedHandle.IsValid())
		{
			SaveSub->OnAsyncOperationCompletedNative.Remove(CompletedHandle);
			CompletedHandle.Reset();
		}
		OnFailed.Broadcast(ImmediateError);
		SetReadyToDestroy();
	}
}

void UPGXAsyncAction_Load::BeginDestroy()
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

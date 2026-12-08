// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXScreenManager.h"

#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "PGXScreen.h"
#include "PGXScreenDefinition.h"
#include "PGXUIRuntime.h"
#include "Tags/PGXUITags.h"

void UPGXScreenManager::Initialize(int32 InMaxStackDepth)
{
	Clear(false);
	MaxStackDepth = FMath::Clamp(InMaxStackDepth, 1, 32);
}

FPGXUIResult UPGXScreenManager::PushScreen(FGameplayTag ScreenTag, FString DebugName, int32 Layer)
{
	return PushScreenEx(ScreenTag, MoveTemp(DebugName), Layer, false, nullptr, nullptr);
}

FPGXUIResult UPGXScreenManager::PushScreenEx(
	FGameplayTag ScreenTag,
	FString DebugName,
	int32 Layer,
	bool bIsModal,
	UUserWidget* Widget,
	APlayerController* OwningPlayer)
{
	PruneInvalidScreens();

	if (!ScreenTag.IsValid() || !ScreenTag.MatchesTag(TAG_PGX_UI_Screen.GetTag()))
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXScreenManager] PushScreen rejected invalid or non-Screen tag '%s'."),
			*ScreenTag.ToString());
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidScreen, TEXT("Screen tag is invalid or outside PGX.UI.Screen."));
	}

	if (Widget != nullptr && !IsValid(Widget))
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXScreenManager] PushScreenEx rejected invalid/destroyed widget instance."));
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidWidgetClass, TEXT("Widget instance is invalid or pending destruction."));
	}

	if ((IsValid(Widget) || IsValid(OwningPlayer)) && IsRunningDedicatedServer())
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXScreenManager] PushScreenEx cannot mount UI widgets on a Dedicated Server."));
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidScreen, TEXT("UI widget presentation is unavailable on Dedicated Server."));
	}

	if (GetOpenScreenCount() >= MaxStackDepth)
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGXScreenManager] PushScreen rejected because screen stack is full (%d/%d)."),
			GetOpenScreenCount(), MaxStackDepth);
		return FPGXUIResult::Failure(EPGXUIResultCode::StackOverflow, TEXT("Screen stack depth limit reached."));
	}

	FPGXUIScreenEntry Entry;
	Entry.ScreenHandle = FPGXUIHandle::NewHandle();
	Entry.ScreenTag = ScreenTag;
	Entry.Layer = Layer;
	Entry.State = EPGXUIScreenState::Open;
	Entry.DebugName = DebugName.IsEmpty() ? ScreenTag.ToString() : MoveTemp(DebugName);
	Entry.bIsModal = bIsModal;
	Entry.OpenedTimeSeconds = FPlatformTime::Seconds();
	ScreenStack.Add(Entry);

	if (IsValid(Widget) || IsValid(OwningPlayer))
	{
		FPGXManagedScreenWidgetSlot Slot;
		Slot.ScreenHandle = Entry.ScreenHandle;
		Slot.Widget = Widget;
		Slot.OwningPlayerController = OwningPlayer;

		if (IsValid(Widget) && !IsRunningDedicatedServer() && GEngine && GEngine->GameViewport)
		{
			if (!Widget->IsInViewport())
			{
				if (IsValid(OwningPlayer) && OwningPlayer->IsLocalController())
				{
					Widget->SetOwningPlayer(OwningPlayer);
					Widget->AddToPlayerScreen(Layer);
				}
				else
				{
					Widget->AddToViewport(Layer);
				}
			}
			Slot.bWasAddedToViewport = Widget->IsInViewport();
		}

		if (UPGXScreen* PGXScreen = Cast<UPGXScreen>(Widget))
		{
			PGXScreen->OnScreenOpened();
		}

		AttachedWidgets.Add(Slot);
	}

	ReevaluateInputMode(OwningPlayer);
	NotifyScreenOpened(Entry);

	return FPGXUIResult::Success(Entry.ScreenHandle, TEXT("Screen pushed."));
}

FPGXUIResult UPGXScreenManager::OpenScreenFromDefinition(const UPGXScreenDefinition* Definition, APlayerController* OwningPlayer)
{
	if (!IsValid(Definition))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidScreen, TEXT("ScreenDefinition is null or invalid."));
	}

	if (IsRunningDedicatedServer())
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidScreen, TEXT("Cannot open screens on Dedicated Server."));
	}

	if (!Definition->ScreenTag.IsValid() || !Definition->ScreenTag.MatchesTag(TAG_PGX_UI_Screen.GetTag()))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidScreen, TEXT("ScreenDefinition ScreenTag is invalid."));
	}

	int32 ResolvedLayer = Definition->LayerOrder;
	if (Definition->LayerTag.MatchesTag(TAG_PGX_UI_Screen_Layer_Modal.GetTag()))
	{
		ResolvedLayer = FMath::Max(ResolvedLayer, 100);
	}
	else if (Definition->LayerTag.MatchesTag(TAG_PGX_UI_Screen_Layer_Menu.GetTag()))
	{
		ResolvedLayer = FMath::Max(ResolvedLayer, 10);
	}

	UUserWidget* CreatedWidget = nullptr;
	if (!Definition->WidgetClass.IsNull())
	{
		UClass* WidgetClass = Definition->WidgetClass.LoadSynchronous();
		if (!IsValid(WidgetClass) || !WidgetClass->IsChildOf(UUserWidget::StaticClass()))
		{
			return FPGXUIResult::Failure(EPGXUIResultCode::InvalidWidgetClass, TEXT("ScreenDefinition WidgetClass failed to resolve to a UUserWidget subclass."));
		}

		UObject* WidgetOuter = IsValid(OwningPlayer) ? static_cast<UObject*>(OwningPlayer) : static_cast<UObject*>(this);
		if (IsValid(OwningPlayer) && OwningPlayer->IsLocalController() && GEngine && GEngine->GameViewport)
		{
			CreatedWidget = CreateWidget<UUserWidget>(OwningPlayer, WidgetClass);
		}
		else if (UWorld* OuterWorld = WidgetOuter->GetWorld(); IsValid(OuterWorld) && OuterWorld->IsGameWorld())
		{
			CreatedWidget = CreateWidget<UUserWidget>(OuterWorld, WidgetClass);
		}
		else
		{
			CreatedWidget = NewObject<UUserWidget>(WidgetOuter, WidgetClass, NAME_None, RF_Transient);
		}
	}

	const FString DebugName = !Definition->DisplayName.IsEmpty()
		? Definition->DisplayName.ToString()
		: Definition->GetName();

	return PushScreenEx(Definition->ScreenTag, DebugName, ResolvedLayer, Definition->bIsModal, CreatedWidget, OwningPlayer);
}

FPGXUIResult UPGXScreenManager::PopScreen()
{
	PruneInvalidScreens();

	const int32 BestIndex = FindBestPopScreenIndex();
	if (BestIndex == INDEX_NONE)
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::StackUnderflow, TEXT("Screen stack is empty."));
	}

	FPGXUIScreenEntry ClosedEntry = ScreenStack[BestIndex];
	ClosedEntry.State = EPGXUIScreenState::Closed;
	ClosedEntry.ClosedTimeSeconds = FPlatformTime::Seconds();
	const FPGXUIHandle Handle = ClosedEntry.ScreenHandle;
	ScreenStack.RemoveAt(BestIndex);

	APlayerController* OwningPC = nullptr;
	TeardownWidgetSlot(Handle, OwningPC);
	ReevaluateInputMode(OwningPC);
	NotifyScreenClosed(ClosedEntry);

	return FPGXUIResult::Success(Handle, TEXT("Screen popped."));
}

FPGXUIResult UPGXScreenManager::CloseScreen(FPGXUIHandle ScreenHandle)
{
	PruneInvalidScreens();

	if (!ScreenHandle.IsValid())
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidScreen, TEXT("Screen handle is invalid."), ScreenHandle);
	}

	const int32 FoundIndex = ScreenStack.IndexOfByPredicate([ScreenHandle](const FPGXUIScreenEntry& Entry)
	{
		return Entry.ScreenHandle.Id == ScreenHandle.Id && Entry.State == EPGXUIScreenState::Open;
	});

	if (FoundIndex == INDEX_NONE)
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InvalidScreen, TEXT("Screen handle was not open."), ScreenHandle);
	}

	FPGXUIScreenEntry ClosedEntry = ScreenStack[FoundIndex];
	ClosedEntry.State = EPGXUIScreenState::Closed;
	ClosedEntry.ClosedTimeSeconds = FPlatformTime::Seconds();
	ScreenStack.RemoveAt(FoundIndex);

	APlayerController* OwningPC = nullptr;
	TeardownWidgetSlot(ScreenHandle, OwningPC);
	ReevaluateInputMode(OwningPC);
	NotifyScreenClosed(ClosedEntry);

	return FPGXUIResult::Success(ScreenHandle, TEXT("Screen closed."));
}

int32 UPGXScreenManager::CloseScreensForPlayer(APlayerController* OwningPlayer)
{
	PruneInvalidScreens();
	if (!IsValid(OwningPlayer))
	{
		return 0;
	}

	TArray<FPGXUIHandle> HandlesToClose;
	for (const FPGXManagedScreenWidgetSlot& Slot : AttachedWidgets)
	{
		if (Slot.OwningPlayerController.Get() == OwningPlayer)
		{
			HandlesToClose.Add(Slot.ScreenHandle);
		}
	}

	int32 ClosedCount = 0;
	for (const FPGXUIHandle& Handle : HandlesToClose)
	{
		if (CloseScreen(Handle).bSuccess)
		{
			++ClosedCount;
		}
	}
	return ClosedCount;
}

int32 UPGXScreenManager::PruneInvalidScreens()
{
	TArray<FPGXUIScreenEntry> PrunedEntries;
	TSet<APlayerController*> AffectedPCs;

	for (int32 SlotIdx = AttachedWidgets.Num() - 1; SlotIdx >= 0; --SlotIdx)
	{
		const FPGXManagedScreenWidgetSlot& Slot = AttachedWidgets[SlotIdx];
		const bool bWidgetMissingOrDestroyed = (Slot.Widget == nullptr) || !IsValid(Slot.Widget);
		const bool bWidgetExternallyDetached = !bWidgetMissingOrDestroyed && Slot.bWasAddedToViewport && !Slot.Widget->IsInViewport();

		// Only treat null widget as invalid if no OwningPlayerController-only placeholder was intended:
		// when a widget pointer was registered (non-null) or added to viewport, external destruction/detachment closes the screen.
		const bool bHasInvalidWidget = bWidgetExternallyDetached || (!Slot.Widget && Slot.bWasAddedToViewport) || (Slot.Widget && !IsValid(Slot.Widget));
		const bool bHasDeadPC = Slot.OwningPlayerController.IsStale();

		if (bHasInvalidWidget || (bWidgetMissingOrDestroyed && bHasDeadPC))
		{
			if (APlayerController* PC = Slot.OwningPlayerController.Get())
			{
				AffectedPCs.Add(PC);
			}

			const int32 StackIdx = ScreenStack.IndexOfByPredicate([&Slot](const FPGXUIScreenEntry& Entry)
			{
				return Entry.ScreenHandle.Id == Slot.ScreenHandle.Id;
			});
			if (StackIdx != INDEX_NONE)
			{
				FPGXUIScreenEntry Entry = ScreenStack[StackIdx];
				Entry.State = EPGXUIScreenState::Closed;
				Entry.ClosedTimeSeconds = FPlatformTime::Seconds();
				PrunedEntries.Add(Entry);
				ScreenStack.RemoveAt(StackIdx);
			}
			AttachedWidgets.RemoveAt(SlotIdx);
		}
	}

	for (APlayerController* PC : AffectedPCs)
	{
		ReevaluateInputMode(PC);
	}
	if (AffectedPCs.Num() == 0 && PrunedEntries.Num() > 0)
	{
		ReevaluateInputMode(nullptr);
	}

	for (const FPGXUIScreenEntry& Pruned : PrunedEntries)
	{
		NotifyScreenClosed(Pruned);
	}
	return PrunedEntries.Num();
}

bool UPGXScreenManager::HasScreen(FPGXUIHandle ScreenHandle) const
{
	return FindOpenScreen(ScreenHandle) != nullptr;
}

int32 UPGXScreenManager::GetOpenScreenCount() const
{
	int32 OpenCount = 0;
	for (const FPGXUIScreenEntry& Entry : ScreenStack)
	{
		if (Entry.State == EPGXUIScreenState::Open)
		{
			++OpenCount;
		}
	}
	return OpenCount;
}

int32 UPGXScreenManager::GetMaxStackDepth() const
{
	return MaxStackDepth;
}

bool UPGXScreenManager::GetTopScreen(FPGXUIScreenEntry& OutEntry) const
{
	const int32 BestIndex = FindBestPopScreenIndex();
	if (BestIndex == INDEX_NONE)
	{
		OutEntry = FPGXUIScreenEntry();
		return false;
	}
	OutEntry = ScreenStack[BestIndex];
	return true;
}

bool UPGXScreenManager::HasActiveModalScreen() const
{
	for (const FPGXUIScreenEntry& Entry : ScreenStack)
	{
		if (Entry.State == EPGXUIScreenState::Open && Entry.bIsModal)
		{
			return true;
		}
	}
	return false;
}

EPGXUIInputFocusMode UPGXScreenManager::GetEffectiveInputFocusMode() const
{
	return EffectiveInputFocusMode;
}

TArray<FPGXUIScreenEntry> UPGXScreenManager::GetScreenStackSnapshot() const
{
	return ScreenStack;
}

void UPGXScreenManager::Clear(bool bClearDelegates)
{
	TArray<FPGXUIScreenEntry> ClosedEntries = MoveTemp(ScreenStack);
	TArray<FPGXManagedScreenWidgetSlot> SlotsToClean = MoveTemp(AttachedWidgets);
	ScreenStack.Reset();
	AttachedWidgets.Reset();

	TSet<APlayerController*> RestoredPCs;
	for (FPGXManagedScreenWidgetSlot& Slot : SlotsToClean)
	{
		if (IsValid(Slot.Widget))
		{
			if (UPGXScreen* PGXScreen = Cast<UPGXScreen>(Slot.Widget))
			{
				PGXScreen->OnScreenClosed();
			}
			Slot.Widget->RemoveFromParent();
		}
		if (APlayerController* PC = Slot.OwningPlayerController.Get(); IsValid(PC))
		{
			RestoredPCs.Add(PC);
		}
	}

	if (RestoredPCs.Num() > 0)
	{
		for (APlayerController* PC : RestoredPCs)
		{
			ReevaluateInputMode(PC);
		}
	}
	else
	{
		ReevaluateInputMode(nullptr);
	}

	if (bClearDelegates)
	{
		OnScreenOpened.Clear();
		OnScreenClosed.Clear();
		OnScreenOpenedNative.Clear();
		OnScreenClosedNative.Clear();
	}
	else
	{
		const double Now = FPlatformTime::Seconds();
		for (int32 Index = ClosedEntries.Num() - 1; Index >= 0; --Index)
		{
			ClosedEntries[Index].State = EPGXUIScreenState::Closed;
			ClosedEntries[Index].ClosedTimeSeconds = Now;
			NotifyScreenClosed(ClosedEntries[Index]);
		}
	}

	SavedMouseCursorByPC.Reset();
}

FPGXUIScreenEntry* UPGXScreenManager::FindOpenScreen(FPGXUIHandle ScreenHandle)
{
	return ScreenStack.FindByPredicate([ScreenHandle](const FPGXUIScreenEntry& Entry)
	{
		return ScreenHandle.IsValid() && Entry.ScreenHandle.Id == ScreenHandle.Id && Entry.State == EPGXUIScreenState::Open;
	});
}

const FPGXUIScreenEntry* UPGXScreenManager::FindOpenScreen(FPGXUIHandle ScreenHandle) const
{
	return ScreenStack.FindByPredicate([ScreenHandle](const FPGXUIScreenEntry& Entry)
	{
		return ScreenHandle.IsValid() && Entry.ScreenHandle.Id == ScreenHandle.Id && Entry.State == EPGXUIScreenState::Open;
	});
}

int32 UPGXScreenManager::FindBestPopScreenIndex() const
{
	int32 BestIndex = INDEX_NONE;
	int32 BestLayer = TNumericLimits<int32>::Lowest();

	// EN: Reverse scan selects highest layer, breaking ties in favor of most recently pushed (LIFO).
	// ES: Busqueda inversa selecciona la capa mas alta, desempatando por LIFO.
	for (int32 Index = ScreenStack.Num() - 1; Index >= 0; --Index)
	{
		const FPGXUIScreenEntry& Entry = ScreenStack[Index];
		if (Entry.State == EPGXUIScreenState::Open && Entry.Layer > BestLayer)
		{
			BestLayer = Entry.Layer;
			BestIndex = Index;
		}
	}
	return BestIndex;
}

void UPGXScreenManager::TeardownWidgetSlot(FPGXUIHandle ScreenHandle, APlayerController*& OutPC)
{
	OutPC = nullptr;
	for (int32 Index = AttachedWidgets.Num() - 1; Index >= 0; --Index)
	{
		if (AttachedWidgets[Index].ScreenHandle.Id == ScreenHandle.Id)
		{
			FPGXManagedScreenWidgetSlot Slot = AttachedWidgets[Index];
			AttachedWidgets.RemoveAt(Index);

			OutPC = Slot.OwningPlayerController.Get();
			if (IsValid(Slot.Widget))
			{
				if (UPGXScreen* PGXScreen = Cast<UPGXScreen>(Slot.Widget))
				{
					PGXScreen->OnScreenClosed();
				}
				Slot.Widget->RemoveFromParent();
			}
			break;
		}
	}
}

void UPGXScreenManager::ReevaluateInputMode(APlayerController* PreferredPC)
{
	const EPGXUIInputFocusMode PreviousMode = EffectiveInputFocusMode;
	EffectiveInputFocusMode = HasActiveModalScreen() ? EPGXUIInputFocusMode::UIOnly : EPGXUIInputFocusMode::GameOnly;

	for (auto It = SavedMouseCursorByPC.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}

	APlayerController* TargetPC = IsValid(PreferredPC) ? PreferredPC : nullptr;
	if (!TargetPC)
	{
		for (const FPGXManagedScreenWidgetSlot& Slot : AttachedWidgets)
		{
			if (APlayerController* Candidate = Slot.OwningPlayerController.Get(); IsValid(Candidate))
			{
				TargetPC = Candidate;
				break;
			}
		}
	}

	if (!IsValid(TargetPC) || !TargetPC->IsLocalController() || IsRunningDedicatedServer())
	{
		return;
	}

	if (EffectiveInputFocusMode == EPGXUIInputFocusMode::UIOnly)
	{
		if (!SavedMouseCursorByPC.Contains(TargetPC))
		{
			SavedMouseCursorByPC.Add(TargetPC, TargetPC->bShowMouseCursor);
		}
		TargetPC->SetShowMouseCursor(true);

		if (!IsRunningCommandlet() && GEngine && GEngine->GameViewport && FSlateApplication::IsInitialized())
		{
			FInputModeUIOnly UIOnlyMode;
			FPGXUIScreenEntry TopEntry;
			if (GetTopScreen(TopEntry))
			{
				for (const FPGXManagedScreenWidgetSlot& Slot : AttachedWidgets)
				{
					if (Slot.ScreenHandle.Id == TopEntry.ScreenHandle.Id && IsValid(Slot.Widget))
					{
						UIOnlyMode.SetWidgetToFocus(Slot.Widget->TakeWidget());
						break;
					}
				}
			}
			TargetPC->SetInputMode(UIOnlyMode);
		}
	}
	else if (PreviousMode == EPGXUIInputFocusMode::UIOnly || SavedMouseCursorByPC.Contains(TargetPC))
	{
		bool bOriginalCursor = false;
		if (const bool* SavedCursor = SavedMouseCursorByPC.Find(TargetPC))
		{
			bOriginalCursor = *SavedCursor;
			SavedMouseCursorByPC.Remove(TargetPC);
		}
		TargetPC->SetShowMouseCursor(bOriginalCursor);

		if (!IsRunningCommandlet() && GEngine && GEngine->GameViewport && FSlateApplication::IsInitialized())
		{
			FInputModeGameOnly GameOnlyMode;
			TargetPC->SetInputMode(GameOnlyMode);
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
	}
}

void UPGXScreenManager::NotifyScreenOpened(const FPGXUIScreenEntry& Entry)
{
	OnScreenOpenedNative.Broadcast(Entry);
	OnScreenOpened.Broadcast(Entry);
}

void UPGXScreenManager::NotifyScreenClosed(const FPGXUIScreenEntry& Entry)
{
	OnScreenClosedNative.Broadcast(Entry);
	OnScreenClosed.Broadcast(Entry);
}

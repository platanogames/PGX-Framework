// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXUITypes.h"
#include "UObject/Object.h"
#include "PGXScreenManager.generated.h"

class APlayerController;
class UPGXScreenDefinition;
class UUserWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXUIScreenEventSignature, const FPGXUIScreenEntry&, ScreenEntry);
DECLARE_MULTICAST_DELEGATE_OneParam(FPGXUIScreenEventNative, const FPGXUIScreenEntry&);

/** EN: Internal GC-safe slot tracking an optionally attached live widget / ES: Slot interno para widget adjunto */
USTRUCT()
struct FPGXManagedScreenWidgetSlot
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	FPGXUIHandle ScreenHandle;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> Widget = nullptr;

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> OwningPlayerController;

	UPROPERTY(Transient)
	bool bWasAddedToViewport = false;
};

/**
 * EN: Screen stack manager.
 *     Handles bounded screen push/pop state, optional managed UUserWidget viewport lifecycle,
 *     modal focus/input-mode restoration, and external widget destruction pruning.
 *
 * ES: Manager de stack de pantallas.
 *     Maneja estado de stack acotado, ciclo de vida opcional de UUserWidget en viewport,
 *     restauracion de foco/modo de input modal, y limpieza de widgets destruidos externamente.
 */
UCLASS(BlueprintType)
class PGXUIRUNTIME_API UPGXScreenManager : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(int32 InMaxStackDepth);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult PushScreen(FGameplayTag ScreenTag, FString DebugName, int32 Layer = 0);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult PushScreenEx(
		FGameplayTag ScreenTag,
		FString DebugName,
		int32 Layer,
		bool bIsModal,
		UUserWidget* Widget = nullptr,
		APlayerController* OwningPlayer = nullptr);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult OpenScreenFromDefinition(const UPGXScreenDefinition* Definition, APlayerController* OwningPlayer = nullptr);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult PopScreen();

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	FPGXUIResult CloseScreen(FPGXUIHandle ScreenHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	int32 CloseScreensForPlayer(APlayerController* OwningPlayer);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI")
	int32 PruneInvalidScreens();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	bool HasScreen(FPGXUIHandle ScreenHandle) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	int32 GetOpenScreenCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	int32 GetMaxStackDepth() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	bool GetTopScreen(FPGXUIScreenEntry& OutEntry) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	bool HasActiveModalScreen() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	EPGXUIInputFocusMode GetEffectiveInputFocusMode() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|UI")
	TArray<FPGXUIScreenEntry> GetScreenStackSnapshot() const;

	void Clear(bool bClearDelegates = false);

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUIScreenEventSignature OnScreenOpened;

	UPROPERTY(BlueprintAssignable, Category = "PGX|UI|Delegates")
	FPGXUIScreenEventSignature OnScreenClosed;

	FPGXUIScreenEventNative OnScreenOpenedNative;
	FPGXUIScreenEventNative OnScreenClosedNative;

private:
	FPGXUIScreenEntry* FindOpenScreen(FPGXUIHandle ScreenHandle);
	const FPGXUIScreenEntry* FindOpenScreen(FPGXUIHandle ScreenHandle) const;
	int32 FindBestPopScreenIndex() const;
	void TeardownWidgetSlot(FPGXUIHandle ScreenHandle, APlayerController*& OutPC);
	void ReevaluateInputMode(APlayerController* PreferredPC);
	void NotifyScreenOpened(const FPGXUIScreenEntry& Entry);
	void NotifyScreenClosed(const FPGXUIScreenEntry& Entry);

	UPROPERTY(Transient)
	TArray<FPGXUIScreenEntry> ScreenStack;

	UPROPERTY(Transient)
	TArray<FPGXManagedScreenWidgetSlot> AttachedWidgets;

	UPROPERTY(Transient)
	int32 MaxStackDepth = 10;

	UPROPERTY(Transient)
	EPGXUIInputFocusMode EffectiveInputFocusMode = EPGXUIInputFocusMode::GameOnly;

	TMap<TWeakObjectPtr<APlayerController>, bool> SavedMouseCursorByPC;
};
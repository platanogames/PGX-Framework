// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXUIBlueprintLibrary.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PGXNotificationManager.h"
#include "PGXScreenDefinition.h"
#include "PGXScreenManager.h"
#include "PGXUIConfig.h"
#include "PGXUISubsystem.h"
#include "PGXWidgetPool.h"
#include "Utils/FPGXSubsystemResolver.h"

namespace PGXUIBPLib
{
	UGameInstance* ResolveGameInstance(const UObject* WorldContextObject)
	{
		if (!WorldContextObject)
		{
			return nullptr;
		}
		if (const UGameInstance* ConstGI = Cast<UGameInstance>(WorldContextObject))
		{
			return const_cast<UGameInstance*>(ConstGI);
		}
		if (const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr)
		{
			return World->GetGameInstance();
		}
		const UWorld* FallbackWorld = FPGXSubsystemResolver::GetWorldFromContext(WorldContextObject);
		return FallbackWorld ? FallbackWorld->GetGameInstance() : nullptr;
	}

	UPGXUISubsystem* ResolveUISubsystem(const UObject* WorldContextObject)
	{
		return FPGXSubsystemResolver::GetGISubsystem<UPGXUISubsystem>(ResolveGameInstance(WorldContextObject));
	}
}

FPGXUIResult UPGXUIBlueprintLibrary::PushScreen(const UObject* WorldContextObject, FGameplayTag ScreenTag, const FString& DebugName, int32 Layer, bool bIsModal, UUserWidget* Widget, APlayerController* OwningPlayer)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXScreenManager* Mgr = IsValid(Sub) ? Sub->GetScreenManager() : nullptr;
	if (!IsValid(Mgr))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXScreenManager unavailable."));
	}
	return Mgr->PushScreenEx(ScreenTag, DebugName, Layer, bIsModal, Widget, OwningPlayer);
}

FPGXUIResult UPGXUIBlueprintLibrary::OpenScreenFromDefinition(const UObject* WorldContextObject, const UPGXScreenDefinition* Definition, APlayerController* OwningPlayer)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXScreenManager* Mgr = IsValid(Sub) ? Sub->GetScreenManager() : nullptr;
	if (!IsValid(Mgr))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXScreenManager unavailable."));
	}
	return Mgr->OpenScreenFromDefinition(Definition, OwningPlayer);
}

FPGXUIResult UPGXUIBlueprintLibrary::PopScreen(const UObject* WorldContextObject)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXScreenManager* Mgr = IsValid(Sub) ? Sub->GetScreenManager() : nullptr;
	if (!IsValid(Mgr))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXScreenManager unavailable."));
	}
	return Mgr->PopScreen();
}

FPGXUIResult UPGXUIBlueprintLibrary::CloseScreen(const UObject* WorldContextObject, FPGXUIHandle ScreenHandle)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXScreenManager* Mgr = IsValid(Sub) ? Sub->GetScreenManager() : nullptr;
	if (!IsValid(Mgr))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXScreenManager unavailable."));
	}
	return Mgr->CloseScreen(ScreenHandle);
}

FPGXUIResult UPGXUIBlueprintLibrary::EnqueueNotification(const UObject* WorldContextObject, const FPGXUINotificationRequest& Request)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXNotificationManager* Mgr = IsValid(Sub) ? Sub->GetNotificationManager() : nullptr;
	if (!IsValid(Mgr))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXNotificationManager unavailable."));
	}
	return Mgr->EnqueueNotification(Request);
}

FPGXUIResult UPGXUIBlueprintLibrary::DismissNotification(const UObject* WorldContextObject, FPGXUIHandle NotificationHandle)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXNotificationManager* Mgr = IsValid(Sub) ? Sub->GetNotificationManager() : nullptr;
	if (!IsValid(Mgr))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXNotificationManager unavailable."));
	}
	return Mgr->DismissNotification(NotificationHandle);
}

FPGXUIResult UPGXUIBlueprintLibrary::AcquirePooledWidget(const UObject* WorldContextObject, TSubclassOf<UUserWidget> WidgetClass, const FString& DebugName)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXWidgetPool* Pool = IsValid(Sub) ? Sub->GetWidgetPool() : nullptr;
	if (!IsValid(Pool))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXWidgetPool unavailable."));
	}
	return Pool->AcquireWidget(WidgetClass, DebugName);
}

FPGXUIResult UPGXUIBlueprintLibrary::ReleasePooledWidget(const UObject* WorldContextObject, FPGXUIHandle WidgetHandle)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	UPGXWidgetPool* Pool = IsValid(Sub) ? Sub->GetWidgetPool() : nullptr;
	if (!IsValid(Pool))
	{
		return FPGXUIResult::Failure(EPGXUIResultCode::InternalError, TEXT("PGXWidgetPool unavailable."));
	}
	return Pool->ReleaseWidget(WidgetHandle);
}

UPGXScreenManager* UPGXUIBlueprintLibrary::GetScreenManager(const UObject* WorldContextObject)
{
	const UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetScreenManager() : nullptr;
}

UPGXNotificationManager* UPGXUIBlueprintLibrary::GetNotificationManager(const UObject* WorldContextObject)
{
	const UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetNotificationManager() : nullptr;
}

UPGXWidgetPool* UPGXUIBlueprintLibrary::GetWidgetPool(const UObject* WorldContextObject)
{
	const UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetWidgetPool() : nullptr;
}

UPGXUIConfig* UPGXUIBlueprintLibrary::GetActiveUIConfig(const UObject* WorldContextObject)
{
	const UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->GetUIConfig() : nullptr;
}

EPGXUIInputFocusMode UPGXUIBlueprintLibrary::GetEffectiveInputFocusMode(const UObject* WorldContextObject)
{
	const UPGXScreenManager* Mgr = GetScreenManager(WorldContextObject);
	return IsValid(Mgr) ? Mgr->GetEffectiveInputFocusMode() : EPGXUIInputFocusMode::GameOnly;
}

bool UPGXUIBlueprintLibrary::PublishViewSnapshot(const UObject* WorldContextObject, const FPGXUIViewSnapshot& Snapshot)
{
	UPGXUISubsystem* Sub = PGXUIBPLib::ResolveUISubsystem(WorldContextObject);
	return IsValid(Sub) ? Sub->PublishViewSnapshot(Snapshot) : false;
}

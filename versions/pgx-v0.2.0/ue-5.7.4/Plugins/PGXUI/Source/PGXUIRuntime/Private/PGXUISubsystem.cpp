// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXUISubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "PGXNotificationManager.h"
#include "PGXScreenManager.h"
#include "PGXUIConfig.h"
#include "PGXUIRuntime.h"
#include "PGXUISettings.h"
#include "PGXWidgetPool.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Subsystems/PGXLogSubsystem.h"
#include "Tags/PGXUITags.h"

bool UPGXUISubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (IsRunningDedicatedServer())
	{
		return false;
	}
	return Super::ShouldCreateSubsystem(Outer);
}

void UPGXUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UPGXLogSubsystem>();
	UPGXProfileSubsystem* ProfileSubsystem = Cast<UPGXProfileSubsystem>(
		Collection.InitializeDependency<UPGXProfileSubsystem>());

	bDeinitialized = false;
	bIsSuspended = false;
	ViewSnapshots.Reset();
	DelegateGuards.Reset();
	ScreenManager = nullptr;
	NotificationManager = nullptr;
	WidgetPool = nullptr;
	UIConfig = nullptr;

	const UPGXUISettings* Settings = GetDefault<UPGXUISettings>();
	if (Settings && !Settings->ActiveConfig.IsNull())
	{
		UIConfig = Settings->ActiveConfig.LoadSynchronous();
		if (!IsValid(UIConfig))
		{
			UE_LOG(LogPGXUI, Warning,
				TEXT("[PGXUISubsystem] ActiveConfig '%s' failed to load; falling back to default transient config."),
				*Settings->ActiveConfig.ToSoftObjectPath().ToString());
		}
		else if (Settings->bVerboseConfigResolution)
		{
			UE_LOG(LogPGXUI, Log, TEXT("[PGXUISubsystem] Loaded ActiveConfig '%s'."), *UIConfig->GetPathName());
		}
	}
	else if (Settings && Settings->bVerboseConfigResolution)
	{
		UE_LOG(LogPGXUI, Log, TEXT("[PGXUISubsystem] ActiveConfig unset; initializing default transient config."));
	}

	EnsureRuntimeObjects();
	ApplyConfigToManagers();

	if (UGameInstance* GI = GetGameInstance())
	{
		GI->OnLocalPlayerRemovedEvent.AddUObject(this, &UPGXUISubsystem::HandleLocalPlayerRemoved);
		DelegateGuards.Add(MakeUnique<FPGXDelegateGuard>([WeakGI = TWeakObjectPtr<UGameInstance>(GI), this]()
		{
			if (WeakGI.IsValid())
			{
				WeakGI->OnLocalPlayerRemovedEvent.RemoveAll(this);
			}
		}));
	}

#if !UE_BUILD_SHIPPING
	const bool bAllowConsole = !ProfileSubsystem || ProfileSubsystem->IsCapabilityEnabled(FName(TEXT("ConsoleCommands")));
	if (bAllowConsole)
	{
		ConsoleCommands = MakeUnique<FPGXConsoleCommandRegistry>();
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.ui.status"),
			TEXT("Log PGX UI subsystem status."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXUISubsystem::ConsoleCmdStatus));
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.ui.screens"),
			TEXT("Log PGX UI open screens."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXUISubsystem::ConsoleCmdScreens));
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.ui.notifications"),
			TEXT("Log PGX UI queued notifications."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXUISubsystem::ConsoleCmdNotifications));
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.ui.pool"),
			TEXT("Log PGX UI widget pool status."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXUISubsystem::ConsoleCmdPool));
	}
#endif

	UE_LOG(LogPGXUI, Log, TEXT("[PGXUISubsystem] Initialized (StackDepth=%d, PoolCapacity=%d)."),
		IsValid(ScreenManager) ? ScreenManager->GetMaxStackDepth() : 0,
		IsValid(WidgetPool) ? WidgetPool->GetCapacity() : 0);
}

void UPGXUISubsystem::Deinitialize()
{
#if !UE_BUILD_SHIPPING
	ConsoleCommands.Reset();
#endif
	DelegateGuards.Reset();
	bDeinitialized = true;

	OnViewSnapshotPublished.Clear();
	OnSuspensionChanged.Clear();

	if (IsValid(ScreenManager))
	{
		ScreenManager->Clear(true);
	}
	if (IsValid(NotificationManager))
	{
		NotificationManager->Clear(true);
	}
	if (IsValid(WidgetPool))
	{
		WidgetPool->Clear(true);
	}

	ViewSnapshots.Reset();
	ScreenManager = nullptr;
	NotificationManager = nullptr;
	WidgetPool = nullptr;
	UIConfig = nullptr;
	bIsSuspended = false;

	Super::Deinitialize();
}

UPGXScreenManager* UPGXUISubsystem::GetScreenManager() const
{
	return IsValid(ScreenManager) ? ScreenManager.Get() : nullptr;
}

UPGXNotificationManager* UPGXUISubsystem::GetNotificationManager() const
{
	return IsValid(NotificationManager) ? NotificationManager.Get() : nullptr;
}

UPGXWidgetPool* UPGXUISubsystem::GetWidgetPool() const
{
	return IsValid(WidgetPool) ? WidgetPool.Get() : nullptr;
}

UPGXUIConfig* UPGXUISubsystem::GetUIConfig() const
{
	return IsValid(UIConfig) ? UIConfig.Get() : nullptr;
}

void UPGXUISubsystem::SetUIConfig(UPGXUIConfig* NewConfig)
{
	if (bDeinitialized)
	{
		return;
	}

	if (IsValid(NewConfig))
	{
		UIConfig = NewConfig;
	}
	else
	{
		UIConfig = NewObject<UPGXUIConfig>(this, UPGXUIConfig::StaticClass(), NAME_None, RF_Transient);
	}

	EnsureRuntimeObjects();
	ApplyConfigToManagers();
}

bool UPGXUISubsystem::PublishViewSnapshot(const FPGXUIViewSnapshot& Snapshot)
{
	if (bDeinitialized || !Snapshot.SourceTag.IsValid() || !Snapshot.SourceTag.MatchesTag(TAG_PGX_UI_View.GetTag()))
	{
		return false;
	}

	FPGXUIViewSnapshot Stored = Snapshot;
	if (Stored.TimestampSeconds <= 0.0 || !FMath::IsFinite(Stored.TimestampSeconds))
	{
		Stored.TimestampSeconds = FPlatformTime::Seconds();
	}

	ViewSnapshots.Add(Stored.SourceTag, Stored);
	OnViewSnapshotPublished.Broadcast(Stored);
	return true;
}

bool UPGXUISubsystem::GetViewSnapshot(FGameplayTag SourceTag, FPGXUIViewSnapshot& OutSnapshot) const
{
	if (const FPGXUIViewSnapshot* Found = ViewSnapshots.Find(SourceTag))
	{
		OutSnapshot = *Found;
		return true;
	}
	OutSnapshot = FPGXUIViewSnapshot();
	return false;
}

TArray<FPGXUIViewSnapshot> UPGXUISubsystem::GetAllViewSnapshots() const
{
	TArray<FPGXUIViewSnapshot> Result;
	ViewSnapshots.GenerateValueArray(Result);
	return Result;
}

void UPGXUISubsystem::SetUISuspended(bool bInSuspended)
{
	if (bDeinitialized || bIsSuspended == bInSuspended)
	{
		return;
	}
	bIsSuspended = bInSuspended;
	OnSuspensionChanged.Broadcast(bIsSuspended);
}

bool UPGXUISubsystem::IsUISuspended() const
{
	return bIsSuspended;
}

#if WITH_DEV_AUTOMATION_TESTS
void UPGXUISubsystem::InjectTestUIConfig(UPGXUIConfig* InConfig)
{
	SetUIConfig(InConfig);
}

void UPGXUISubsystem::ResetUIManagersForTesting()
{
	if (bDeinitialized)
	{
		return;
	}
	EnsureRuntimeObjects();
	ApplyConfigToManagers();
}
#endif

void UPGXUISubsystem::EnsureRuntimeObjects()
{
	if (!IsValid(UIConfig))
	{
		UIConfig = NewObject<UPGXUIConfig>(this, UPGXUIConfig::StaticClass(), NAME_None, RF_Transient);
	}
	if (!IsValid(ScreenManager))
	{
		ScreenManager = NewObject<UPGXScreenManager>(this, UPGXScreenManager::StaticClass(), NAME_None, RF_Transient);
	}
	if (!IsValid(NotificationManager))
	{
		NotificationManager = NewObject<UPGXNotificationManager>(this, UPGXNotificationManager::StaticClass(), NAME_None, RF_Transient);
	}
	if (!IsValid(WidgetPool))
	{
		WidgetPool = NewObject<UPGXWidgetPool>(this, UPGXWidgetPool::StaticClass(), NAME_None, RF_Transient);
	}
}

void UPGXUISubsystem::ApplyConfigToManagers()
{
	EnsureRuntimeObjects();

	const int32 StackDepth = IsValid(UIConfig) ? UIConfig->MaxScreenStackDepth : 10;
	const float DisplayTime = IsValid(UIConfig) ? UIConfig->NotificationDisplayTime : 3.0f;
	const int32 PoolCapacity = IsValid(UIConfig)
		? (UIConfig->WidgetPoolInitialSize > 0 ? UIConfig->WidgetPoolInitialSize : UIConfig->WidgetPoolMaxCapacity)
		: 16;

	ScreenManager->Initialize(StackDepth);
	NotificationManager->Initialize(DisplayTime);
	WidgetPool->Initialize(PoolCapacity);
}

void UPGXUISubsystem::HandleLocalPlayerRemoved(ULocalPlayer* RemovedLocalPlayer)
{
	if (bDeinitialized || !RemovedLocalPlayer || !IsValid(ScreenManager))
	{
		return;
	}

	if (APlayerController* PC = RemovedLocalPlayer->PlayerController.Get())
	{
		ScreenManager->CloseScreensForPlayer(PC);
	}
	ScreenManager->PruneInvalidScreens();
}

#if !UE_BUILD_SHIPPING
void UPGXUISubsystem::ConsoleCmdStatus()
{
	UE_LOG(LogPGXUI, Log,
		TEXT("[PGXUISubsystem] Status: Config='%s' Screens=%d Notifications=%d PoolAcquired=%d/%d Suspended=%s"),
		IsValid(UIConfig) ? *UIConfig->GetName() : TEXT("None"),
		IsValid(ScreenManager) ? ScreenManager->GetOpenScreenCount() : 0,
		IsValid(NotificationManager) ? NotificationManager->GetQueuedNotificationCount() : 0,
		IsValid(WidgetPool) ? WidgetPool->GetAcquiredCount() : 0,
		IsValid(WidgetPool) ? WidgetPool->GetCapacity() : 0,
		bIsSuspended ? TEXT("Y") : TEXT("N"));
}

void UPGXUISubsystem::ConsoleCmdScreens()
{
	if (!IsValid(ScreenManager))
	{
		return;
	}
	const TArray<FPGXUIScreenEntry> Entries = ScreenManager->GetScreenStackSnapshot();
	UE_LOG(LogPGXUI, Log, TEXT("[PGXUISubsystem] Screen Stack (%d):"), Entries.Num());
	for (const FPGXUIScreenEntry& Entry : Entries)
	{
		UE_LOG(LogPGXUI, Log, TEXT("  - %s (Layer=%d Modal=%s Debug='%s')"),
			*Entry.ScreenTag.ToString(), Entry.Layer, Entry.bIsModal ? TEXT("Y") : TEXT("N"), *Entry.DebugName);
	}
}

void UPGXUISubsystem::ConsoleCmdNotifications()
{
	if (!IsValid(NotificationManager))
	{
		return;
	}
	const TArray<FPGXUINotificationEntry> Entries = NotificationManager->GetNotificationQueueSnapshot();
	UE_LOG(LogPGXUI, Log, TEXT("[PGXUISubsystem] Notification Queue (%d):"), Entries.Num());
	for (const FPGXUINotificationEntry& Entry : Entries)
	{
		UE_LOG(LogPGXUI, Log, TEXT("  - %s (Priority=%d Time=%.1fs Msg='%s')"),
			*Entry.Request.NotificationTag.ToString(), Entry.Request.Priority,
			Entry.Request.DisplayTimeSeconds, *Entry.Request.Message.ToString());
	}
}

void UPGXUISubsystem::ConsoleCmdPool()
{
	if (!IsValid(WidgetPool))
	{
		return;
	}
	UE_LOG(LogPGXUI, Log, TEXT("[PGXUISubsystem] Widget Pool: Acquired=%d Available=%d Capacity=%d"),
		WidgetPool->GetAcquiredCount(), WidgetPool->GetAvailableCount(), WidgetPool->GetCapacity());
}
#endif

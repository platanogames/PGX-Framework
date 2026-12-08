// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilitySubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilityConfig.h"
#include "PGXAbilityRuntime.h"
#include "PGXAbilitySettings.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Subsystems/PGXLogSubsystem.h"

void UPGXAbilitySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UPGXLogSubsystem>();
	UPGXProfileSubsystem* ProfileSubsystem = Cast<UPGXProfileSubsystem>(
		Collection.InitializeDependency<UPGXProfileSubsystem>());

	bDeinitialized = false;
	ComponentRegistry.Reset();
	RecentEffectHistory.Reset();
	ActiveConfig = nullptr;

	DiscoverConfig();

#if !UE_BUILD_SHIPPING
	const bool bAllowConsole = !ProfileSubsystem || ProfileSubsystem->IsCapabilityEnabled(FName(TEXT("ConsoleCommands")));
	if (bAllowConsole)
	{
		ConsoleCommands = MakeUnique<FPGXConsoleCommandRegistry>();
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.ability.components"),
			TEXT("List PGXAbilityComponent instances currently registered with the subsystem."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXAbilitySubsystem::ConsoleCmdComponents));
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.ability.status"),
			TEXT("Print PGXAbilitySubsystem readiness, config source, and aggregate counts."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXAbilitySubsystem::ConsoleCmdStatus));
	}
#endif

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilitySubsystem: Initialized (config: %s)"),
		IsValid(ActiveConfig) ? *ActiveConfig->GetName() : TEXT("<defaults>"));
}

void UPGXAbilitySubsystem::Deinitialize()
{
#if !UE_BUILD_SHIPPING
	ConsoleCommands.Reset();
#endif
	bDeinitialized = true;

	PruneStaleComponents();
	const int32 Leaked = ComponentRegistry.Num();
	if (Leaked > 0)
	{
		UE_LOG(LogPGXAbility, Warning,
			TEXT("UPGXAbilitySubsystem: Deinitialize with %d component(s) still registered. Owners should unregister during EndPlay."),
			Leaked);
	}
	ComponentRegistry.Reset();
	RecentEffectHistory.Reset();
	ActiveConfig = nullptr;
	OnAbilityActivatedNative.Clear();
	OnComponentRegisteredNative.Clear();

	UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilitySubsystem: Deinitialized"));

	Super::Deinitialize();
}

const UPGXAbilityConfig* UPGXAbilitySubsystem::GetEffectiveConfig() const
{
	return IsValid(ActiveConfig) ? ActiveConfig.Get() : GetDefault<UPGXAbilityConfig>();
}

void UPGXAbilitySubsystem::SetActiveConfig(const UPGXAbilityConfig* NewConfig)
{
	if (bDeinitialized)
	{
		return;
	}

	ActiveConfig = IsValid(NewConfig) ? NewConfig : nullptr;

	const UPGXAbilityConfig* Effective = GetEffectiveConfig();
	const int32 Limit = Effective ? FMath::Clamp(Effective->InspectorEffectHistoryLimit, 1, 1024) : 64;
	if (RecentEffectHistory.Num() > Limit)
	{
		RecentEffectHistory.RemoveAt(0, RecentEffectHistory.Num() - Limit);
	}
}

void UPGXAbilitySubsystem::DiscoverConfig()
{
	const UPGXAbilitySettings* Settings = GetDefault<UPGXAbilitySettings>();
	if (!Settings)
	{
		ActiveConfig = nullptr;
		return;
	}

	if (!Settings->ActiveConfig.IsNull())
	{
		UPGXAbilityConfig* Loaded = Settings->ActiveConfig.LoadSynchronous();
		if (IsValid(Loaded))
		{
			ActiveConfig = Loaded;
			if (Settings->bVerboseConfigResolution)
			{
				UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilitySubsystem: Loaded ActiveConfig '%s'."), *Loaded->GetPathName());
			}
		}
		else
		{
			UE_LOG(LogPGXAbility, Warning,
				TEXT("UPGXAbilitySubsystem: Failed to load ActiveConfig '%s'; falling back to UPGXAbilityConfig defaults."),
				*Settings->ActiveConfig.ToSoftObjectPath().ToString());
			ActiveConfig = nullptr;
		}
	}
	else if (Settings->bVerboseConfigResolution)
	{
		UE_LOG(LogPGXAbility, Log, TEXT("UPGXAbilitySubsystem: Settings ActiveConfig unset; running with UPGXAbilityConfig defaults."));
	}
}

void UPGXAbilitySubsystem::PruneStaleComponents()
{
	ComponentRegistry.RemoveAll([](const TWeakObjectPtr<UPGXAbilityComponent>& Entry)
	{
		return !Entry.IsValid();
	});
}

void UPGXAbilitySubsystem::RegisterComponent(UPGXAbilityComponent* Component)
{
	if (bDeinitialized || !IsValid(Component))
	{
		return;
	}

	PruneStaleComponents();

	for (const TWeakObjectPtr<UPGXAbilityComponent>& Existing : ComponentRegistry)
	{
		if (Existing.Get() == Component)
		{
			return;
		}
	}

	ComponentRegistry.Add(Component);
	OnComponentRegisteredNative.Broadcast(Component, /*bRegistered=*/true);

	UE_LOG(LogPGXAbility, Verbose, TEXT("UPGXAbilitySubsystem::RegisterComponent — %s (owner=%s)"),
		*Component->GetName(), *GetNameSafe(Component->GetOwner()));
}

void UPGXAbilitySubsystem::UnregisterComponent(UPGXAbilityComponent* Component)
{
	if (!Component)
	{
		return;
	}

	// EN: Match GetEvenIfUnreachable() so a component already pending destruction still unregisters cleanly.
	// ES: Usar GetEvenIfUnreachable() para desregistrar limpio incluso si el componente ya esta destruyendose.
	const int32 RemovedCount = ComponentRegistry.RemoveAll([Component](const TWeakObjectPtr<UPGXAbilityComponent>& Entry)
	{
		return !Entry.IsValid() || Entry.GetEvenIfUnreachable() == Component;
	});

	if (!bDeinitialized && RemovedCount > 0)
	{
		OnComponentRegisteredNative.Broadcast(Component, /*bRegistered=*/false);
		UE_LOG(LogPGXAbility, Verbose, TEXT("UPGXAbilitySubsystem::UnregisterComponent — %s"), *Component->GetName());
	}
}

TArray<TWeakObjectPtr<UPGXAbilityComponent>> UPGXAbilitySubsystem::GetComponentRegistry() const
{
	TArray<TWeakObjectPtr<UPGXAbilityComponent>> Snapshot;
	Snapshot.Reserve(ComponentRegistry.Num());
	for (const TWeakObjectPtr<UPGXAbilityComponent>& Entry : ComponentRegistry)
	{
		if (Entry.IsValid())
		{
			Snapshot.Add(Entry);
		}
	}
	return Snapshot;
}

int32 UPGXAbilitySubsystem::GetActiveAbilityCount() const
{
	int32 Total = 0;
	for (const TWeakObjectPtr<UPGXAbilityComponent>& Entry : ComponentRegistry)
	{
		if (const UPGXAbilityComponent* Component = Entry.Get())
		{
			Total += Component->GetActiveAbilityCount();
		}
	}
	return Total;
}

int32 UPGXAbilitySubsystem::GetRegisteredComponentCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<UPGXAbilityComponent>& Entry : ComponentRegistry)
	{
		if (Entry.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

void UPGXAbilitySubsystem::RecordEffectHistory(FGameplayTag EffectTag, const FString& TargetActorName, bool bApplied)
{
	if (bDeinitialized)
	{
		return;
	}

	const UPGXAbilityConfig* Effective = GetEffectiveConfig();
	const int32 HistoryLimit = Effective ? FMath::Clamp(Effective->InspectorEffectHistoryLimit, 1, 1024) : 64;

	FPGXAbilityEffectHistoryEntry Entry;
	Entry.EffectTag = EffectTag;
	Entry.TargetActorName = TargetActorName;
	Entry.bApplied = bApplied;
	Entry.TimestampSeconds = FPlatformTime::Seconds();

	RecentEffectHistory.Add(MoveTemp(Entry));
	if (RecentEffectHistory.Num() > HistoryLimit)
	{
		RecentEffectHistory.RemoveAt(0, RecentEffectHistory.Num() - HistoryLimit);
	}
}

#if !UE_BUILD_SHIPPING
void UPGXAbilitySubsystem::ConsoleCmdComponents()
{
	const TArray<TWeakObjectPtr<UPGXAbilityComponent>> Registry = GetComponentRegistry();
	UE_LOG(LogPGXAbility, Log, TEXT("PGXAbility components (%d):"), Registry.Num());
	for (const TWeakObjectPtr<UPGXAbilityComponent>& Entry : Registry)
	{
		if (const UPGXAbilityComponent* Component = Entry.Get())
		{
			UE_LOG(LogPGXAbility, Log, TEXT("  - %s (owner=%s, active abilities=%d, ASC ready=%d)"),
				*Component->GetName(), *GetNameSafe(Component->GetOwner()),
				Component->GetActiveAbilityCount(), Component->IsAbilitySystemReady() ? 1 : 0);
		}
	}
}

void UPGXAbilitySubsystem::ConsoleCmdStatus()
{
	UE_LOG(LogPGXAbility, Log, TEXT("PGXAbility status — config=%s, components=%d, active abilities=%d, recent effects=%d"),
		IsValid(ActiveConfig) ? *ActiveConfig->GetName() : TEXT("<defaults>"),
		GetRegisteredComponentCount(),
		GetActiveAbilityCount(),
		RecentEffectHistory.Num());
}
#endif


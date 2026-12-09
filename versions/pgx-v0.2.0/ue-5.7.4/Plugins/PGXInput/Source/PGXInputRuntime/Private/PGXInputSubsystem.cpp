// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXInputSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "PGXInputBuffer.h"
#include "PGXInputConfig.h"
#include "PGXInputContext.h"
#include "PGXInputDeviceManager.h"
#include "PGXInputRuntime.h"
#include "PGXInputSettings.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Subsystems/PGXLogSubsystem.h"

bool UPGXInputSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (IsRunningDedicatedServer())
	{
		return false;
	}
	return Super::ShouldCreateSubsystem(Outer);
}

void UPGXInputSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UPGXLogSubsystem>();
	UPGXProfileSubsystem* ProfileSubsystem = Cast<UPGXProfileSubsystem>(
		Collection.InitializeDependency<UPGXProfileSubsystem>());

	bDeinitialized = false;
	ActiveContexts.Reset();
	ContextCache.Reset();
	ConfigPriorityOverrides.Reset();
	AppliedContextsByLocalPlayer.Reset();
	LocalPlayerBuffers.Reset();
	DelegateGuards.Reset();
	InputBuffer = nullptr;
	InputConfig = nullptr;

	const UPGXInputSettings* Settings = GetDefault<UPGXInputSettings>();
	if (Settings && !Settings->ActiveConfig.IsNull())
	{
		InputConfig = Settings->ActiveConfig.LoadSynchronous();
		if (!IsValid(InputConfig))
		{
			UE_LOG(LogPGXInput, Warning,
				TEXT("[PGXInputSubsystem] ActiveConfig '%s' failed to load; falling back to default transient config."),
				*Settings->ActiveConfig.ToSoftObjectPath().ToString());
		}
		else if (Settings->bVerboseConfigResolution)
		{
			UE_LOG(LogPGXInput, Log, TEXT("[PGXInputSubsystem] Loaded ActiveConfig '%s'."), *InputConfig->GetPathName());
		}
	}
	else if (Settings && Settings->bVerboseConfigResolution)
	{
		UE_LOG(LogPGXInput, Log, TEXT("[PGXInputSubsystem] ActiveConfig unset; initializing default transient config."));
	}

	EnsureRuntimeObjects();
	RebuildContextCache();
	ConfigureAllBuffers();
	SyncDeviceManagerConfig();

	if (UGameInstance* GI = GetGameInstance())
	{
		GI->OnLocalPlayerAddedEvent.AddUObject(this, &UPGXInputSubsystem::HandleLocalPlayerAdded);
		GI->OnLocalPlayerRemovedEvent.AddUObject(this, &UPGXInputSubsystem::HandleLocalPlayerRemoved);
		DelegateGuards.Add(MakeUnique<FPGXDelegateGuard>([WeakGI = TWeakObjectPtr<UGameInstance>(GI), this]()
		{
			if (WeakGI.IsValid())
			{
				WeakGI->OnLocalPlayerAddedEvent.RemoveAll(this);
				WeakGI->OnLocalPlayerRemovedEvent.RemoveAll(this);
			}
		}));
	}

	ActivateStartupContexts();

#if !UE_BUILD_SHIPPING
	const bool bAllowConsole = !ProfileSubsystem || ProfileSubsystem->IsCapabilityEnabled(FName(TEXT("ConsoleCommands")));
	if (bAllowConsole)
	{
		ConsoleCommands = MakeUnique<FPGXConsoleCommandRegistry>();
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.input.status"),
			TEXT("Log PGX Input subsystem status."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXInputSubsystem::ConsoleCmdStatus));
		ConsoleCommands->RegisterCommand(
			TEXT("pgx.input.contexts"),
			TEXT("Log active PGX Input contexts."),
			FConsoleCommandDelegate::CreateUObject(this, &UPGXInputSubsystem::ConsoleCmdContexts));
	}
#endif

	UE_LOG(LogPGXInput, Log, TEXT("[PGXInputSubsystem] Initialized (CachedContexts=%d)."), ContextCache.Num());
}

void UPGXInputSubsystem::Deinitialize()
{
#if !UE_BUILD_SHIPPING
	ConsoleCommands.Reset();
#endif
	DelegateGuards.Reset();

	DeactivateAllContexts();
	bDeinitialized = true;

	ContextCache.Reset();
	ConfigPriorityOverrides.Reset();
	LocalPlayerBuffers.Reset();
	if (IsValid(InputBuffer))
	{
		InputBuffer->Clear();
	}
	InputBuffer = nullptr;
	InputConfig = nullptr;

	Super::Deinitialize();
}

FPGXInputContextResult UPGXInputSubsystem::ActivateContext(FGameplayTag ContextTag, int32 PriorityOverride)
{
	if (bDeinitialized)
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("PGXInputSubsystem is deinitialized."));
	}

	EnsureRuntimeObjects();

	if (!ContextTag.IsValid())
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] ActivateContext rejected invalid context tag."));
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::InvalidTag, ContextTag, TEXT("Invalid input context tag."));
	}

	UPGXInputContext* Context = FindContextAsset(ContextTag);

	for (FPGXActiveInputContextEntry& Existing : ActiveContexts)
	{
		if (Existing.ContextTag == ContextTag)
		{
			if (PriorityOverride != INDEX_NONE && Existing.Priority != PriorityOverride)
			{
				if (Existing.ActivationMode == EPGXInputContextActivationMode::Exclusive)
				{
					RemoveAppliedContextsPrunedByExclusive(PriorityOverride, ContextTag);
					ActiveContexts.RemoveAll([PriorityOverride, ContextTag](const FPGXActiveInputContextEntry& Entry)
					{
						return Entry.ContextTag != ContextTag && Entry.Priority <= PriorityOverride;
					});
				}
				for (FPGXActiveInputContextEntry& Updated : ActiveContexts)
				{
					if (Updated.ContextTag == ContextTag)
					{
						Updated.Priority = PriorityOverride;
						break;
					}
				}
				SortActiveContexts();

				PruneStaleLocalPlayers();
				for (const TPair<TObjectKey<ULocalPlayer>, TSet<FGameplayTag>>& Pair : AppliedContextsByLocalPlayer)
				{
					ULocalPlayer* LP = Pair.Key.ResolveObjectPtr();
					if (IsValid(LP) && Pair.Value.Contains(ContextTag))
					{
						if (UInputMappingContext* IMC = ResolveMappingContext(ContextTag, Context, false))
						{
							if (UEnhancedInputLocalPlayerSubsystem* EI = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
							{
								int32 HighestPrio = PriorityOverride;
								IsMappingContextStillUsedOnLocalPlayer(LP, IMC, FGameplayTag::EmptyTag, HighestPrio);
								EI->AddMappingContext(IMC, HighestPrio);
							}
						}
					}
				}
			}

			FPGXInputContextResult Result;
			Result.bSuccess = true;
			Result.Code = EPGXInputContextResultCode::AlreadyActive;
			Result.ContextTag = ContextTag;
			Result.Message = FString::Printf(TEXT("Input context already active: %s"), *ContextTag.ToString());
			return Result;
		}
	}

	if (!IsValid(Context))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Context not found for tag '%s'."), *ContextTag.ToString());
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::ContextNotFound, ContextTag, TEXT("Input context not found."));
	}

	const int32 ResolvedPriority = ResolvePriority(ContextTag, Context, PriorityOverride);
	if (Context->ActivationMode == EPGXInputContextActivationMode::Exclusive)
	{
		RemoveAppliedContextsPrunedByExclusive(ResolvedPriority, ContextTag);
		ActiveContexts.RemoveAll([ResolvedPriority, ContextTag](const FPGXActiveInputContextEntry& Entry)
		{
			return Entry.ContextTag != ContextTag && Entry.Priority <= ResolvedPriority;
		});
	}

	FPGXActiveInputContextEntry ActiveEntry;
	ActiveEntry.ContextTag = ContextTag;
	ActiveEntry.Priority = ResolvedPriority;
	ActiveEntry.ActivationMode = Context->ActivationMode;
	ActiveEntry.Context = Context;
	ActiveEntry.CachedMappingContext = Context->MappingContext.Get();
	ActiveContexts.Add(ActiveEntry);
	SortActiveContexts();

	return FPGXInputContextResult::Success(ContextTag, TEXT("Input context activated in PGX stack."));
}

FPGXInputContextResult UPGXInputSubsystem::ActivateContextForLocalPlayer(FGameplayTag ContextTag, ULocalPlayer* LocalPlayer, int32 PriorityOverride)
{
	if (bDeinitialized)
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("PGXInputSubsystem is deinitialized."));
	}

	EnsureRuntimeObjects();
	PruneStaleLocalPlayers();

	UPGXInputContext* Context = nullptr;
	UInputMappingContext* MappingContext = nullptr;
	UEnhancedInputLocalPlayerSubsystem* EnhancedInputSubsystem = nullptr;
	const FPGXInputContextResult ResolveResult = ResolveEnhancedInputApplyTargets(
		ContextTag, LocalPlayer, Context, MappingContext, EnhancedInputSubsystem);
	if (!ResolveResult.bSuccess)
	{
		return ResolveResult;
	}

	const FPGXInputContextResult StackResult = ActivateContext(ContextTag, PriorityOverride);
	if (!StackResult.bSuccess)
	{
		return StackResult;
	}

	for (FPGXActiveInputContextEntry& ActiveEntry : ActiveContexts)
	{
		if (ActiveEntry.ContextTag == ContextTag)
		{
			ActiveEntry.CachedMappingContext = MappingContext;
			break;
		}
	}

	TSet<FGameplayTag>& AppliedContexts = AppliedContextsByLocalPlayer.FindOrAdd(TObjectKey<ULocalPlayer>(LocalPlayer));
	const bool bAlreadyAppliedToLocalPlayer = AppliedContexts.Contains(ContextTag);
	AppliedContexts.Add(ContextTag);

	int32 TargetPriority = ResolvePriority(ContextTag, Context, PriorityOverride);
	IsMappingContextStillUsedOnLocalPlayer(LocalPlayer, MappingContext, FGameplayTag::EmptyTag, TargetPriority);

	int32 FoundPriority = 0;
	const bool bAlreadyHasIMC = EnhancedInputSubsystem->HasMappingContext(MappingContext, FoundPriority);
	if (!bAlreadyHasIMC || FoundPriority != TargetPriority)
	{
		EnhancedInputSubsystem->AddMappingContext(MappingContext, TargetPriority);
	}

	if (StackResult.Code == EPGXInputContextResultCode::AlreadyActive)
	{
		FPGXInputContextResult Result = StackResult;
		Result.Message = FString::Printf(
			TEXT("Input context already active in PGX stack; %s Enhanced Input mapping for LocalPlayer: %s"),
			bAlreadyAppliedToLocalPlayer ? TEXT("kept existing") : TEXT("applied"),
			*ContextTag.ToString());
		return Result;
	}

	return FPGXInputContextResult::Success(ContextTag, TEXT("Input context activated in PGX stack and applied to LocalPlayer Enhanced Input."));
}

FPGXInputContextResult UPGXInputSubsystem::DeactivateContext(FGameplayTag ContextTag)
{
	if (!ContextTag.IsValid())
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::InvalidTag, ContextTag, TEXT("Invalid input context tag."));
	}

	PruneStaleLocalPlayers();

	TArray<ULocalPlayer*> LocalPlayersToRemove;
	for (const TPair<TObjectKey<ULocalPlayer>, TSet<FGameplayTag>>& Pair : AppliedContextsByLocalPlayer)
	{
		if (Pair.Value.Contains(ContextTag))
		{
			if (ULocalPlayer* LocalPlayer = Pair.Key.ResolveObjectPtr())
			{
				if (IsValid(LocalPlayer))
				{
					LocalPlayersToRemove.Add(LocalPlayer);
				}
			}
		}
	}
	for (ULocalPlayer* LocalPlayer : LocalPlayersToRemove)
	{
		RemoveAppliedContextFromLocalPlayer(LocalPlayer, ContextTag);
	}

	const int32 RemovedCount = ActiveContexts.RemoveAll([ContextTag](const FPGXActiveInputContextEntry& Entry)
	{
		return Entry.ContextTag == ContextTag;
	});

	if (RemovedCount <= 0)
	{
		FPGXInputContextResult Result;
		Result.bSuccess = true;
		Result.Code = EPGXInputContextResultCode::AlreadyInactive;
		Result.ContextTag = ContextTag;
		Result.Message = FString::Printf(TEXT("Input context already inactive: %s"), *ContextTag.ToString());
		return Result;
	}

	return FPGXInputContextResult::Success(ContextTag, TEXT("Input context deactivated from PGX stack."));
}

FPGXInputContextResult UPGXInputSubsystem::DeactivateContextForLocalPlayer(FGameplayTag ContextTag, ULocalPlayer* LocalPlayer)
{
	if (bDeinitialized)
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("PGXInputSubsystem is deinitialized."));
	}

	if (!ContextTag.IsValid())
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::InvalidTag, ContextTag, TEXT("Invalid input context tag."));
	}

	if (!IsValid(LocalPlayer))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] DeactivateContextForLocalPlayer rejected missing/invalid LocalPlayer for '%s'."), *ContextTag.ToString());
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("LocalPlayer is required for Enhanced Input removal."));
	}

	PruneStaleLocalPlayers();

	UPGXInputContext* Context = FindContextAsset(ContextTag);
	UInputMappingContext* MappingContext = ResolveMappingContext(ContextTag, Context, false);
	if (!Context && !MappingContext)
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::ContextNotFound, ContextTag, TEXT("Input context not found."));
	}
	if (!MappingContext)
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::MappingContextMissing, ContextTag, TEXT("Enhanced Input mapping context is missing."));
	}

	UEnhancedInputLocalPlayerSubsystem* EnhancedInputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (!EnhancedInputSubsystem)
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Enhanced Input LocalPlayer subsystem unavailable while removing '%s'."), *ContextTag.ToString());
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("Enhanced Input LocalPlayer subsystem is unavailable."));
	}

	RemoveAppliedContextFromLocalPlayer(LocalPlayer, ContextTag);

	bool bStillAppliedToAnotherLocalPlayer = false;
	for (const TPair<TObjectKey<ULocalPlayer>, TSet<FGameplayTag>>& Pair : AppliedContextsByLocalPlayer)
	{
		if (ULocalPlayer* OtherLP = Pair.Key.ResolveObjectPtr())
		{
			if (IsValid(OtherLP) && Pair.Value.Contains(ContextTag))
			{
				bStillAppliedToAnotherLocalPlayer = true;
				break;
			}
		}
	}
	if (bStillAppliedToAnotherLocalPlayer)
	{
		return FPGXInputContextResult::Success(ContextTag, TEXT("Input context removed from LocalPlayer Enhanced Input; PGX stack kept for another LocalPlayer."));
	}

	return DeactivateContext(ContextTag);
}

void UPGXInputSubsystem::DeactivateAllContexts()
{
	if (bDeinitialized)
	{
		return;
	}

	PruneStaleLocalPlayers();

	TArray<TPair<ULocalPlayer*, FGameplayTag>> RemovalPairs;
	for (const TPair<TObjectKey<ULocalPlayer>, TSet<FGameplayTag>>& Pair : AppliedContextsByLocalPlayer)
	{
		ULocalPlayer* LocalPlayer = Pair.Key.ResolveObjectPtr();
		if (!IsValid(LocalPlayer))
		{
			continue;
		}
		for (const FGameplayTag& AppliedTag : Pair.Value)
		{
			RemovalPairs.Emplace(LocalPlayer, AppliedTag);
		}
	}

	for (const TPair<ULocalPlayer*, FGameplayTag>& RemovalPair : RemovalPairs)
	{
		RemoveAppliedContextFromLocalPlayer(RemovalPair.Key, RemovalPair.Value);
	}

	AppliedContextsByLocalPlayer.Reset();
	ActiveContexts.Reset();
}

void UPGXInputSubsystem::DeactivateAllContextsForLocalPlayer(ULocalPlayer* LocalPlayer)
{
	if (bDeinitialized)
	{
		return;
	}

	PruneStaleLocalPlayers();

	if (!IsValid(LocalPlayer))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] DeactivateAllContextsForLocalPlayer rejected missing/invalid LocalPlayer."));
		return;
	}

	TArray<FGameplayTag> RemovedTags;
	if (TSet<FGameplayTag>* AppliedContexts = AppliedContextsByLocalPlayer.Find(TObjectKey<ULocalPlayer>(LocalPlayer)))
	{
		RemovedTags = AppliedContexts->Array();
		for (const FGameplayTag& ContextTag : RemovedTags)
		{
			RemoveAppliedContextFromLocalPlayer(LocalPlayer, ContextTag);
		}
		AppliedContextsByLocalPlayer.Remove(TObjectKey<ULocalPlayer>(LocalPlayer));
	}

	LocalPlayerBuffers.RemoveAll([LocalPlayer](const FPGXLocalPlayerInputBufferEntry& Entry)
	{
		ULocalPlayer* ExistingLP = Entry.LocalPlayer.Get();
		return !IsValid(ExistingLP) || ExistingLP == LocalPlayer;
	});

	for (const FGameplayTag& ContextTag : RemovedTags)
	{
		bool bStillAppliedToAnotherLocalPlayer = false;
		for (const TPair<TObjectKey<ULocalPlayer>, TSet<FGameplayTag>>& Pair : AppliedContextsByLocalPlayer)
		{
			ULocalPlayer* OtherLP = Pair.Key.ResolveObjectPtr();
			if (IsValid(OtherLP) && Pair.Value.Contains(ContextTag))
			{
				bStillAppliedToAnotherLocalPlayer = true;
				break;
			}
		}
		if (!bStillAppliedToAnotherLocalPlayer)
		{
			ActiveContexts.RemoveAll([ContextTag](const FPGXActiveInputContextEntry& Entry)
			{
				return Entry.ContextTag == ContextTag;
			});
		}
	}
}

void UPGXInputSubsystem::SetInputConfig(UPGXInputConfig* NewConfig)
{
	if (bDeinitialized)
	{
		return;
	}

	if (IsValid(NewConfig))
	{
		InputConfig = NewConfig;
	}
	else
	{
		InputConfig = NewObject<UPGXInputConfig>(this, UPGXInputConfig::StaticClass(), NAME_None, RF_Transient);
	}

	EnsureRuntimeObjects();
	RebuildContextCache();
	ConfigureAllBuffers();
	SyncDeviceManagerConfig();
}

bool UPGXInputSubsystem::IsContextActive(FGameplayTag ContextTag) const
{
	return ActiveContexts.ContainsByPredicate([ContextTag](const FPGXActiveInputContextEntry& Entry)
	{
		return Entry.ContextTag == ContextTag;
	});
}

TArray<FPGXActiveInputContextEntry> UPGXInputSubsystem::GetActiveContexts() const
{
	return ActiveContexts;
}

int32 UPGXInputSubsystem::GetActiveContextCount() const
{
	return ActiveContexts.Num();
}

UPGXInputContext* UPGXInputSubsystem::FindContextAsset(FGameplayTag ContextTag) const
{
	if (!ContextTag.IsValid())
	{
		return nullptr;
	}

	if (const TObjectPtr<UPGXInputContext>* CachedContext = ContextCache.Find(ContextTag))
	{
		if (IsValid(CachedContext->Get()))
		{
			return CachedContext->Get();
		}
	}

	if (!IsValid(InputConfig))
	{
		return nullptr;
	}

	for (const FPGXInputContextEntry& Entry : InputConfig->DefaultContexts)
	{
		UPGXInputContext* Context = Entry.Context.Get();
		if (!IsValid(Context))
		{
			continue;
		}
		const FGameplayTag ResolvedTag = Entry.ContextTag.IsValid() ? Entry.ContextTag : Context->ContextTag;
		if (ResolvedTag == ContextTag)
		{
			return Context;
		}
	}

	return nullptr;
}

UPGXInputConfig* UPGXInputSubsystem::GetActiveInputConfig() const
{
	return InputConfig;
}

UPGXInputBuffer* UPGXInputSubsystem::GetInputBuffer() const
{
	return InputBuffer;
}

UPGXInputBuffer* UPGXInputSubsystem::GetInputBufferForLocalPlayer(ULocalPlayer* LocalPlayer)
{
	if (bDeinitialized || !IsValid(LocalPlayer))
	{
		if (!bDeinitialized)
		{
			UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] GetInputBufferForLocalPlayer rejected invalid LocalPlayer."));
		}
		return nullptr;
	}

	EnsureRuntimeObjects();

	LocalPlayerBuffers.RemoveAll([](const FPGXLocalPlayerInputBufferEntry& Entry)
	{
		return !Entry.LocalPlayer.IsValid() || !IsValid(Entry.Buffer);
	});

	for (const FPGXLocalPlayerInputBufferEntry& Entry : LocalPlayerBuffers)
	{
		if (Entry.LocalPlayer.Get() == LocalPlayer)
		{
			return Entry.Buffer;
		}
	}

	UPGXInputBuffer* NewBuffer = NewObject<UPGXInputBuffer>(this, UPGXInputBuffer::StaticClass(), NAME_None, RF_Transient);
	if (IsValid(NewBuffer) && IsValid(InputConfig))
	{
		NewBuffer->Configure(InputConfig->InputBufferCapacity, InputConfig->InputBufferWindowSeconds);
	}

	FPGXLocalPlayerInputBufferEntry NewEntry;
	NewEntry.LocalPlayer = LocalPlayer;
	NewEntry.Buffer = NewBuffer;
	LocalPlayerBuffers.Add(NewEntry);
	return NewBuffer;
}

bool UPGXInputSubsystem::HasEntryByTag(FGameplayTag Tag) const
{
	return FindContextAsset(Tag) != nullptr;
}

int32 UPGXInputSubsystem::GetCount() const
{
	return ContextCache.Num();
}

void UPGXInputSubsystem::GetSnapshot(TArray<FGameplayTag>& OutTags) const
{
	ContextCache.GetKeys(OutTags);
}

#if WITH_DEV_AUTOMATION_TESTS
void UPGXInputSubsystem::InjectTestInputConfig(UPGXInputConfig* InConfig)
{
	SetInputConfig(InConfig);
}

void UPGXInputSubsystem::InjectTestContext(UPGXInputContext* InContext)
{
	if (!IsValid(InContext) || !InContext->ContextTag.IsValid())
	{
		return;
	}
	ContextCache.Add(InContext->ContextTag, InContext);
}

void UPGXInputSubsystem::ClearTestContexts()
{
	DeactivateAllContexts();
	ContextCache.Reset();
	ConfigPriorityOverrides.Reset();
	RebuildContextCache();
}

void UPGXInputSubsystem::ClearTestInputConfig()
{
	DeactivateAllContexts();
	SetInputConfig(nullptr);
}
#endif

void UPGXInputSubsystem::EnsureRuntimeObjects()
{
	if (!IsValid(InputConfig))
	{
		InputConfig = NewObject<UPGXInputConfig>(this, UPGXInputConfig::StaticClass(), NAME_None, RF_Transient);
	}

	if (!IsValid(InputBuffer))
	{
		InputBuffer = NewObject<UPGXInputBuffer>(this, UPGXInputBuffer::StaticClass(), NAME_None, RF_Transient);
		if (IsValid(InputBuffer) && IsValid(InputConfig))
		{
			InputBuffer->Configure(InputConfig->InputBufferCapacity, InputConfig->InputBufferWindowSeconds);
		}
	}
}

void UPGXInputSubsystem::RebuildContextCache()
{
	ContextCache.Reset();
	ConfigPriorityOverrides.Reset();

	if (!IsValid(InputConfig))
	{
		return;
	}

	for (const FPGXInputContextEntry& Entry : InputConfig->DefaultContexts)
	{
		UPGXInputContext* Context = Entry.Context.Get();
		if (!IsValid(Context) && !Entry.Context.IsNull())
		{
			Context = Entry.Context.LoadSynchronous();
		}
		if (!IsValid(Context))
		{
			UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Skipping invalid/unloadable context entry '%s' in InputConfig."),
				*Entry.ContextTag.ToString());
			continue;
		}

		const FGameplayTag ResolvedTag = Entry.ContextTag.IsValid() ? Entry.ContextTag : Context->ContextTag;
		if (!ResolvedTag.IsValid())
		{
			UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Skipping context asset '%s' with invalid ContextTag."),
				*Context->GetName());
			continue;
		}

		if (ContextCache.Contains(ResolvedTag))
		{
			UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Duplicate context tag '%s' in DefaultContexts; keeping first registration."),
				*ResolvedTag.ToString());
			continue;
		}

		ContextCache.Add(ResolvedTag, Context);
		if (Entry.PriorityOverride != INDEX_NONE)
		{
			ConfigPriorityOverrides.Add(ResolvedTag, Entry.PriorityOverride);
		}
	}
}

void UPGXInputSubsystem::ActivateStartupContexts()
{
	if (bDeinitialized || !IsValid(InputConfig))
	{
		return;
	}

	TArray<ULocalPlayer*> ReadyPlayers;
	if (const UGameInstance* GI = GetGameInstance())
	{
		for (ULocalPlayer* LP : GI->GetLocalPlayers())
		{
			if (IsValid(LP) && LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() != nullptr)
			{
				ReadyPlayers.Add(LP);
			}
		}
	}

	for (const FPGXInputContextEntry& Entry : InputConfig->DefaultContexts)
	{
		const FGameplayTag TagToUse = Entry.ContextTag.IsValid()
			? Entry.ContextTag
			: (IsValid(Entry.Context.Get()) ? Entry.Context.Get()->ContextTag : FGameplayTag());
		if (!TagToUse.IsValid())
		{
			continue;
		}

		UPGXInputContext* Context = FindContextAsset(TagToUse);
		if (!IsValid(Context) || !Context->bActivateOnStart)
		{
			continue;
		}

		ActivateContext(TagToUse, Entry.PriorityOverride);

		if (ReadyPlayers.Num() > 0 && !Context->MappingContext.IsNull())
		{
			for (ULocalPlayer* LP : ReadyPlayers)
			{
				ActivateContextForLocalPlayer(TagToUse, LP, Entry.PriorityOverride);
			}
		}
	}
}

void UPGXInputSubsystem::SyncDeviceManagerConfig()
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (UPGXInputDeviceManager* DeviceManager = GI->GetSubsystem<UPGXInputDeviceManager>())
		{
			DeviceManager->ApplyConfigSettings(InputConfig);
		}
	}
}

void UPGXInputSubsystem::ConfigureAllBuffers()
{
	if (!IsValid(InputConfig))
	{
		return;
	}

	if (IsValid(InputBuffer))
	{
		InputBuffer->Configure(InputConfig->InputBufferCapacity, InputConfig->InputBufferWindowSeconds);
	}

	for (const FPGXLocalPlayerInputBufferEntry& Entry : LocalPlayerBuffers)
	{
		if (Entry.LocalPlayer.IsValid() && IsValid(Entry.Buffer))
		{
			Entry.Buffer->Configure(InputConfig->InputBufferCapacity, InputConfig->InputBufferWindowSeconds);
		}
	}
}

void UPGXInputSubsystem::SortActiveContexts()
{
	ActiveContexts.Sort([](const FPGXActiveInputContextEntry& Left, const FPGXActiveInputContextEntry& Right)
	{
		if (Left.Priority != Right.Priority)
		{
			return Left.Priority > Right.Priority;
		}
		return Left.ContextTag.ToString() < Right.ContextTag.ToString();
	});
}

void UPGXInputSubsystem::PruneStaleLocalPlayers()
{
	for (auto It = AppliedContextsByLocalPlayer.CreateIterator(); It; ++It)
	{
		ULocalPlayer* LP = It.Key().ResolveObjectPtr();
		if (!IsValid(LP))
		{
			It.RemoveCurrent();
		}
	}

	LocalPlayerBuffers.RemoveAll([](const FPGXLocalPlayerInputBufferEntry& Entry)
	{
		return !Entry.LocalPlayer.IsValid() || !IsValid(Entry.Buffer);
	});
}

void UPGXInputSubsystem::HandleLocalPlayerAdded(ULocalPlayer* NewLocalPlayer)
{
	if (bDeinitialized || !IsValid(NewLocalPlayer))
	{
		return;
	}

	if (!NewLocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		return;
	}

	TArray<FPGXActiveInputContextEntry> Snapshot = ActiveContexts;
	for (int32 Index = Snapshot.Num() - 1; Index >= 0; --Index)
	{
		const FPGXActiveInputContextEntry& Entry = Snapshot[Index];
		UPGXInputContext* Ctx = Entry.Context.Get();
		if (!IsValid(Ctx))
		{
			Ctx = FindContextAsset(Entry.ContextTag);
		}
		if (IsValid(Ctx) && !Ctx->MappingContext.IsNull())
		{
			ActivateContextForLocalPlayer(Entry.ContextTag, NewLocalPlayer, Entry.Priority);
		}
	}
}

void UPGXInputSubsystem::HandleLocalPlayerRemoved(ULocalPlayer* RemovedLocalPlayer)
{
	if (bDeinitialized || !RemovedLocalPlayer)
	{
		return;
	}

	DeactivateAllContextsForLocalPlayer(RemovedLocalPlayer);
}

int32 UPGXInputSubsystem::ResolvePriority(FGameplayTag ContextTag, const UPGXInputContext* Context, int32 PriorityOverride) const
{
	if (PriorityOverride != INDEX_NONE)
	{
		return PriorityOverride;
	}
	if (const int32* ConfigPriority = ConfigPriorityOverrides.Find(ContextTag))
	{
		return *ConfigPriority;
	}
	return IsValid(Context) ? Context->Priority : 0;
}

UInputMappingContext* UPGXInputSubsystem::ResolveMappingContext(FGameplayTag ContextTag, const UPGXInputContext* Context, bool bAllowSyncLoad) const
{
	for (const FPGXActiveInputContextEntry& ActiveEntry : ActiveContexts)
	{
		if (ActiveEntry.ContextTag == ContextTag && ActiveEntry.CachedMappingContext.IsValid())
		{
			return ActiveEntry.CachedMappingContext.Get();
		}
	}

	if (!IsValid(Context))
	{
		Context = FindContextAsset(ContextTag);
	}
	if (!IsValid(Context))
	{
		return nullptr;
	}

	UInputMappingContext* MappingContext = Context->MappingContext.Get();
	if (!IsValid(MappingContext) && bAllowSyncLoad && !Context->MappingContext.IsNull())
	{
		MappingContext = Context->MappingContext.LoadSynchronous();
	}
	return IsValid(MappingContext) ? MappingContext : nullptr;
}

bool UPGXInputSubsystem::IsMappingContextStillUsedOnLocalPlayer(
	ULocalPlayer* LocalPlayer,
	const UInputMappingContext* MappingContext,
	FGameplayTag ExcludedContextTag,
	int32& OutHighestRemainingPriority) const
{
	OutHighestRemainingPriority = TNumericLimits<int32>::Lowest();
	if (!IsValid(LocalPlayer) || !IsValid(MappingContext))
	{
		return false;
	}

	const TSet<FGameplayTag>* AppliedTags = AppliedContextsByLocalPlayer.Find(TObjectKey<ULocalPlayer>(LocalPlayer));
	if (!AppliedTags)
	{
		return false;
	}

	bool bUsed = false;
	for (const FGameplayTag& Tag : *AppliedTags)
	{
		if (ExcludedContextTag.IsValid() && Tag == ExcludedContextTag)
		{
			continue;
		}
		UInputMappingContext* TagIMC = ResolveMappingContext(Tag, nullptr, false);
		if (TagIMC == MappingContext)
		{
			bUsed = true;
			for (const FPGXActiveInputContextEntry& Entry : ActiveContexts)
			{
				if (Entry.ContextTag == Tag)
				{
					OutHighestRemainingPriority = FMath::Max(OutHighestRemainingPriority, Entry.Priority);
					break;
				}
			}
		}
	}
	if (!bUsed)
	{
		OutHighestRemainingPriority = 0;
	}
	return bUsed;
}

FPGXInputContextResult UPGXInputSubsystem::ResolveEnhancedInputApplyTargets(
	FGameplayTag ContextTag,
	ULocalPlayer* LocalPlayer,
	UPGXInputContext*& OutContext,
	UInputMappingContext*& OutMappingContext,
	UEnhancedInputLocalPlayerSubsystem*& OutEnhancedInputSubsystem) const
{
	OutContext = nullptr;
	OutMappingContext = nullptr;
	OutEnhancedInputSubsystem = nullptr;

	if (!ContextTag.IsValid())
	{
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::InvalidTag, ContextTag, TEXT("Invalid input context tag."));
	}

	OutContext = FindContextAsset(ContextTag);
	if (!IsValid(OutContext))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Context not found for LocalPlayer apply tag '%s'."), *ContextTag.ToString());
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::ContextNotFound, ContextTag, TEXT("Input context not found."));
	}

	OutMappingContext = ResolveMappingContext(ContextTag, OutContext, true);
	if (!IsValid(OutMappingContext))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Context '%s' has no Enhanced Input MappingContext."), *ContextTag.ToString());
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::MappingContextMissing, ContextTag, TEXT("Enhanced Input mapping context is missing."));
	}

	if (!IsValid(LocalPlayer))
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] LocalPlayer missing while applying context '%s'."), *ContextTag.ToString());
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("LocalPlayer is required for Enhanced Input application."));
	}

	OutEnhancedInputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (!OutEnhancedInputSubsystem)
	{
		UE_LOG(LogPGXInput, Warning, TEXT("[PGXInputSubsystem] Enhanced Input LocalPlayer subsystem unavailable while applying '%s'."), *ContextTag.ToString());
		return FPGXInputContextResult::Failure(EPGXInputContextResultCode::LocalPlayerNotReady, ContextTag, TEXT("Enhanced Input LocalPlayer subsystem is unavailable."));
	}

	return FPGXInputContextResult::Success(ContextTag, TEXT("Enhanced Input apply targets resolved."));
}

void UPGXInputSubsystem::RemoveAppliedContextFromLocalPlayer(ULocalPlayer* LocalPlayer, FGameplayTag ContextTag)
{
	if (!ContextTag.IsValid())
	{
		return;
	}

	if (!IsValid(LocalPlayer))
	{
		PruneStaleLocalPlayers();
		return;
	}

	UInputMappingContext* MappingContext = ResolveMappingContext(ContextTag, nullptr, false);

	if (TSet<FGameplayTag>* AppliedContexts = AppliedContextsByLocalPlayer.Find(TObjectKey<ULocalPlayer>(LocalPlayer)))
	{
		AppliedContexts->Remove(ContextTag);
		if (AppliedContexts->Num() == 0)
		{
			AppliedContextsByLocalPlayer.Remove(TObjectKey<ULocalPlayer>(LocalPlayer));
		}
	}

	if (!IsValid(MappingContext))
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* EnhancedInputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		int32 RemainingPriority = 0;
		if (IsMappingContextStillUsedOnLocalPlayer(LocalPlayer, MappingContext, ContextTag, RemainingPriority))
		{
			EnhancedInputSubsystem->AddMappingContext(MappingContext, RemainingPriority);
		}
		else
		{
			EnhancedInputSubsystem->RemoveMappingContext(MappingContext);
		}
	}
}

void UPGXInputSubsystem::RemoveAppliedContextsPrunedByExclusive(int32 ResolvedPriority, FGameplayTag ExcludedContextTag)
{
	PruneStaleLocalPlayers();

	TArray<TPair<ULocalPlayer*, FGameplayTag>> RemovalPairs;
	for (const FPGXActiveInputContextEntry& Entry : ActiveContexts)
	{
		if (ExcludedContextTag.IsValid() && Entry.ContextTag == ExcludedContextTag)
		{
			continue;
		}
		if (Entry.Priority <= ResolvedPriority)
		{
			for (const TPair<TObjectKey<ULocalPlayer>, TSet<FGameplayTag>>& Pair : AppliedContextsByLocalPlayer)
			{
				if (Pair.Value.Contains(Entry.ContextTag))
				{
					if (ULocalPlayer* LocalPlayer = Pair.Key.ResolveObjectPtr())
					{
						if (IsValid(LocalPlayer))
						{
							RemovalPairs.Emplace(LocalPlayer, Entry.ContextTag);
						}
					}
				}
			}
		}
	}

	for (const TPair<ULocalPlayer*, FGameplayTag>& RemovalPair : RemovalPairs)
	{
		RemoveAppliedContextFromLocalPlayer(RemovalPair.Key, RemovalPair.Value);
	}
}

#if !UE_BUILD_SHIPPING
void UPGXInputSubsystem::ConsoleCmdStatus()
{
	const int32 CachedCount = ContextCache.Num();
	const int32 ActiveCount = ActiveContexts.Num();
	const int32 BufferCount = IsValid(InputBuffer) ? InputBuffer->Num() : 0;
	UE_LOG(LogPGXInput, Log,
		TEXT("[PGXInputSubsystem] Status: Config='%s' CachedContexts=%d ActiveContexts=%d GlobalBufferEntries=%d TrackedLocalPlayers=%d"),
		IsValid(InputConfig) ? *InputConfig->GetName() : TEXT("None"),
		CachedCount, ActiveCount, BufferCount, AppliedContextsByLocalPlayer.Num());
}

void UPGXInputSubsystem::ConsoleCmdContexts()
{
	UE_LOG(LogPGXInput, Log, TEXT("[PGXInputSubsystem] Active Contexts (%d):"), ActiveContexts.Num());
	for (const FPGXActiveInputContextEntry& Entry : ActiveContexts)
	{
		UE_LOG(LogPGXInput, Log, TEXT("  - %s (Priority=%d, Mode=%s)"),
			*Entry.ContextTag.ToString(),
			Entry.Priority,
			Entry.ActivationMode == EPGXInputContextActivationMode::Exclusive ? TEXT("Exclusive") : TEXT("Additive"));
	}
}
#endif


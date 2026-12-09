// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXGameFlowSubsystem.h"
#include "PGXGameFlowConfig.h"
#include "PGXFlowRulesConfig.h"
#include "PGXGameFlowSettings.h"
#include "Utils/PGXConfigResolution.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Logging/PGXLogCategories.h"
#include "Logging/PGXLogMacros.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/Tags/PGXBridgeTags.h"
#include "Tags/PGXGameFlowTags.h"
#include "Algo/Sort.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"

// Profile dependency
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXPlatformConfig.h"

// AssetRegistry for auto-discovery
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Trace/PGXTraceHelper.h"
#include "Trace/PGXTraceTags.h"

// EN: GameFlow subsystem — complete implementation (discovery, validation, mutation, delegates, console)
// ES: Subsistema GameFlow — implementacion completa (descubrimiento, validacion, mutacion, delegados, consola)

// ============================================================================
// Static
// ============================================================================

TWeakObjectPtr<UPGXGameFlowSubsystem> UPGXGameFlowSubsystem::CachedInstance = nullptr;

// ============================================================================
// Channel Name Lookup
// ============================================================================

static const TCHAR* GChannelNames[] =
{
	TEXT("Global"),
	TEXT("UI"),
	TEXT("Characters"),
	TEXT("AI"),
	TEXT("Cameras"),
	TEXT("Systems"),
	TEXT("LevelLogic"),
	TEXT("Actors")
};
static_assert(UE_ARRAY_COUNT(GChannelNames) == PGX_FLOW_CHANNEL_COUNT, "GChannelNames must match channel count");

FString UPGXGameFlowSubsystem::GetChannelName(EPGXFlowChannel Channel)
{
	const int32 Index = static_cast<int32>(Channel);
	if (Index >= 0 && Index < PGX_FLOW_CHANNEL_COUNT)
	{
		return GChannelNames[Index];
	}
	return TEXT("INVALID");
}

FGameplayTag UPGXGameFlowSubsystem::GetChannelTag(EPGXFlowChannel Channel)
{
	switch (Channel)
	{
	case EPGXFlowChannel::Global:      return TAG_PGX_GameFlow_Channel_Global.GetTag();
	case EPGXFlowChannel::UI:          return TAG_PGX_GameFlow_Channel_UI.GetTag();
	case EPGXFlowChannel::Characters:  return TAG_PGX_GameFlow_Channel_Characters.GetTag();
	case EPGXFlowChannel::AI:          return TAG_PGX_GameFlow_Channel_AI.GetTag();
	case EPGXFlowChannel::Cameras:     return TAG_PGX_GameFlow_Channel_Cameras.GetTag();
	case EPGXFlowChannel::Systems:     return TAG_PGX_GameFlow_Channel_Systems.GetTag();
	case EPGXFlowChannel::LevelLogic:  return TAG_PGX_GameFlow_Channel_LevelLogic.GetTag();
	case EPGXFlowChannel::Actors:      return TAG_PGX_GameFlow_Channel_Actors.GetTag();
	default:                           return FGameplayTag();
	}
}

bool UPGXGameFlowSubsystem::ResolveChannelFromTag(const FGameplayTag& ChannelTag, EPGXFlowChannel& OutChannel)
{
	if (!ChannelTag.IsValid())
	{
		return false;
	}

	for (int32 Index = 0; Index < PGX_FLOW_CHANNEL_COUNT; ++Index)
	{
		const EPGXFlowChannel Candidate = static_cast<EPGXFlowChannel>(Index);
		if (ChannelTag == GetChannelTag(Candidate))
		{
			OutChannel = Candidate;
			return true;
		}
	}

	return false;
}

#if WITH_DEV_AUTOMATION_TESTS
bool UPGXGameFlowSubsystem::DoesTagMatchBranchForTesting(const FGameplayTag& Destination, const FGameplayTag& Branch)
{
	return IsInBranch(Destination, Branch);
}
#endif

// ============================================================================
// Lifecycle
// ============================================================================

void UPGXGameFlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	// EN: Ensure Profile and Message subsystems initialize before GameFlow
	// ES: Asegurar que Profile y Message se inicialicen antes que GameFlow
	Collection.InitializeDependency<UPGXProfileSubsystem>();
	Collection.InitializeDependency<UPGXMessageSubsystem>();

	Super::Initialize(Collection);

	CachedInstance = this;
	PendingTransitions.Reset();
	bIsDispatching = false;

	DiscoverConfigs();
	BuildRulesCache();
	ResolveRuntimeBudgets();
	ApplyInitialStates();
	RegisterBridgeListeners();

	bIsInitialized = true;

	// EN: Apply project profile constraints via polymorphic GI subsystem lookup
	// ES: Aplicar restricciones del profile via busqueda polimorfica del subsistema
	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (ProfileSS->IsProfileResolved())
		{
			ApplyProfileConstraints(ProfileSS->GetResolvedProfile());
		}
		ProfileSS->OnProfileChangedNative.AddUObject(this, &ThisClass::HandleProfileChanged);
	}

	// EN: Register default trace config for GameFlow system
	// ES: Registrar config de traza por defecto para sistema GameFlow
	FPGXTraceHelper::RegisterSystemTraceConfig(TAG_PGX_System_GameFlow, FPGXTraceConfig());

	PGX_LOG_INFO(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Initialized: %d global configs, %d rules configs"),
		DiscoveredConfigs.Num(),
		DiscoveredRulesConfigs.Num());

	// Log initial channel states
	for (int32 i = 0; i < PGX_FLOW_CHANNEL_COUNT; ++i)
	{
		const FGameplayTag& Tag = ChannelStates[i].CurrentTag;
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("  [%s] = %s"),
			GChannelNames[i],
			Tag.IsValid() ? *Tag.ToString() : TEXT("(none)"));
	}
}

void UPGXGameFlowSubsystem::Deinitialize()
{
	// EN: Cleanup Profile delegate subscription via polymorphic resolver
	// ES: Limpiar suscripcion a delegate de Profile via resolver polimorfico
	if (UPGXProfileSubsystem* Profile = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		Profile->OnProfileChangedNative.RemoveAll(this);
	}

	UnregisterBridgeListeners();
	FPGXTraceHelper::UnregisterSystemTraceConfig(TAG_PGX_System_GameFlow);

	PendingTransitions.Reset();
	bIsDispatching = false;
	bIsInitialized = false;

	if (CachedInstance.Get() == this)
	{
		CachedInstance.Reset();
	}

	// Clear state
	for (int32 i = 0; i < PGX_FLOW_CHANNEL_COUNT; ++i)
	{
		ChannelStates[i].Reset();
	}

	ChannelRulesMap.Empty();
	ActiveConfig = nullptr;
	DiscoveredConfigs.Empty();
	DiscoveredRulesConfigs.Empty();
	DiscoveredRulesEffectiveChannels.Empty();
	bRulesDiscoveredFromDataTable = false;
	ResolvedMaxHistoryDepth = 0;
	ResolvedMaxFlowChannels = PGX_FLOW_CHANNEL_COUNT;

	Super::Deinitialize();
}

// ============================================================================
// Discovery & Cache
// ============================================================================

void UPGXGameFlowSubsystem::DiscoverConfigs()
{
	ActiveConfig = nullptr;
	DiscoveredConfigs.Reset();
	DiscoveredRulesConfigs.Reset();
	DiscoveredRulesEffectiveChannels.Reset();
	bRulesDiscoveredFromDataTable = false;

	const UPGXGameFlowSettings* Settings = GetDefault<UPGXGameFlowSettings>();
	const bool bVerboseResolution = Settings->bVerboseConfigResolution;

	// --- Step 1: GameFlowConfig (single config — Settings first) ---
	ActiveConfig = PGX::ResolveSingleConfig<UPGXGameFlowConfig>(Settings->ActiveConfig, TEXT("GameFlow"));

	if (IsValid(ActiveConfig))
	{
		DiscoveredConfigs.Add(ActiveConfig);
		if (!ActiveConfig->ContextTag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[Discovery] Active config '%s' has an empty ContextTag."),
				*ActiveConfig->GetName());
		}
		if (bVerboseResolution || ActiveConfig->bVerboseDebug)
		{
			PGX_LOG_INFO(LogPGXGameFlow, TEXT("[Discovery] Active config: '%s' (ContextTag: %s, Policy: %d)"),
				*ActiveConfig->GetName(),
				ActiveConfig->ContextTag.IsValid() ? *ActiveConfig->ContextTag.ToString() : TEXT("(none)"),
				static_cast<int32>(ActiveConfig->DuplicateRulesPolicy));
		}
	}
	else if (bVerboseResolution)
	{
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("[Discovery] No UPGXGameFlowConfig resolved; class defaults apply."));
	}

	// --- Phase 2: FlowRulesConfig (multi-config — Settings DataTable or AssetRegistry) ---
	if (!Settings->FlowRulesTable.IsNull())
	{
		bRulesDiscoveredFromDataTable = true;
		UDataTable* Table = Settings->FlowRulesTable.LoadSynchronous();
		if (!IsValid(Table))
		{
			PGX_LOG_ERROR(LogPGXGameFlow, TEXT("[Discovery] Failed to load FlowRulesTable '%s'."),
				*Settings->FlowRulesTable.ToString());
			return;
		}

		if (!Table->GetRowStruct() || !Table->GetRowStruct()->IsChildOf(FPGXFlowRulesRow::StaticStruct()))
		{
			PGX_LOG_ERROR(LogPGXGameFlow,
				TEXT("[Discovery] FlowRulesTable '%s' uses row struct '%s' instead of FPGXFlowRulesRow."),
				*Table->GetName(),
				Table->GetRowStruct() ? *Table->GetRowStruct()->GetName() : TEXT("None"));
			return;
		}

		TArray<FPGXFlowRulesRow*> Rows;
		Table->GetAllRows<FPGXFlowRulesRow>(TEXT("GameFlowDiscovery"), Rows);

		for (int32 RowIdx = 0; RowIdx < Rows.Num(); ++RowIdx)
		{
			const FPGXFlowRulesRow* Row = Rows[RowIdx];
			if (!Row)
			{
				continue;
			}
			if (Row->RulesRef.IsNull())
			{
				PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[Discovery] FlowRulesTable '%s' row %d has null RulesRef — skipped."),
					*Table->GetName(), RowIdx);
				continue;
			}
			if (!IsValidChannel(Row->Channel))
			{
				PGX_LOG_ERROR(LogPGXGameFlow, TEXT("[Discovery] FlowRulesTable '%s' row %d has invalid Channel (%d) — skipped."),
					*Table->GetName(), RowIdx, static_cast<int32>(Row->Channel));
				continue;
			}

			UPGXFlowRulesConfig* RulesConfig = Row->RulesRef.LoadSynchronous();
			if (!IsValid(RulesConfig))
			{
				PGX_LOG_ERROR(LogPGXGameFlow, TEXT("[Discovery] FlowRulesTable '%s' row %d failed to load RulesRef '%s'."),
					*Table->GetName(), RowIdx, *Row->RulesRef.ToString());
				continue;
			}

			if (Row->Channel != RulesConfig->Channel)
			{
				PGX_LOG_ERROR(LogPGXGameFlow,
					TEXT("[Discovery] FlowRulesTable '%s' row %d channel (%s) mismatches asset '%s' channel (%s); applying row channel."),
					*Table->GetName(),
					RowIdx,
					*GetChannelName(Row->Channel),
					*RulesConfig->GetName(),
					*GetChannelName(RulesConfig->Channel));
			}

			DiscoveredRulesConfigs.Add(RulesConfig);
			DiscoveredRulesEffectiveChannels.Add(Row->Channel);

			if (bVerboseResolution || (ActiveConfig && ActiveConfig->bVerboseDebug))
			{
				PGX_LOG_INFO(LogPGXGameFlow, TEXT("[Discovery] Rules config from DataTable: '%s' — effective channel: %s, %d rules"),
					*RulesConfig->GetName(),
					*GetChannelName(Row->Channel),
					RulesConfig->FlowRules.Num());
			}
		}

		PGX_LOG_INFO(LogPGXGameFlow, TEXT("[GameFlow] %d rules configs resolved from DataTable."), DiscoveredRulesConfigs.Num());
	}
	else
	{
		// EN: AssetRegistry fallback (deprecated) — sort deterministically by asset object path before load
		// ES: Fallback AssetRegistry (deprecated) — ordenar deterministicamente por ruta antes de cargar
		const FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		const IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

		FARFilter Filter;
		Filter.ClassPaths.Add(UPGXFlowRulesConfig::StaticClass()->GetClassPathName());
		Filter.bRecursiveClasses = true;

		TArray<FAssetData> AssetDataList;
		AssetRegistry.GetAssets(Filter, AssetDataList);

		Algo::Sort(AssetDataList, [](const FAssetData& A, const FAssetData& B)
		{
			return A.GetObjectPathString() < B.GetObjectPathString();
		});

		for (const FAssetData& AssetData : AssetDataList)
		{
			UPGXFlowRulesConfig* RulesConfig = Cast<UPGXFlowRulesConfig>(AssetData.GetAsset());
			if (!RulesConfig)
			{
				PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[Discovery] Failed to load FlowRulesConfig: %s"), *AssetData.GetObjectPathString());
				continue;
			}

			DiscoveredRulesConfigs.Add(RulesConfig);
			DiscoveredRulesEffectiveChannels.Add(RulesConfig->Channel);

			if (bVerboseResolution)
			{
				PGX_LOG_INFO(LogPGXGameFlow, TEXT("[Discovery] Rules config: '%s' — channel: %s, %d rules"),
					*RulesConfig->GetName(),
					*GetChannelName(RulesConfig->Channel),
					RulesConfig->FlowRules.Num());
			}
		}

		if (DiscoveredRulesConfigs.Num() > 0)
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlow] %d rules configs auto-discovered from AssetRegistry. "
				"Configure a DataTable in Project Settings > PGX > Game Flow to remove this warning."),
				DiscoveredRulesConfigs.Num());
		}
	}
}

void UPGXGameFlowSubsystem::BuildRulesCache()
{
	ChannelRulesMap.Empty();

	const EPGXFlowDuplicateRulesPolicy Policy = ActiveConfig
		? ActiveConfig->DuplicateRulesPolicy
		: GetDefault<UPGXGameFlowConfig>()->DuplicateRulesPolicy;

	struct FRulesEntry
	{
		TObjectPtr<UPGXFlowRulesConfig> Config;
		EPGXFlowChannel Channel = EPGXFlowChannel::Global;
		int32 OriginalIndex = 0;
	};

	TArray<FRulesEntry> Entries;
	Entries.Reserve(DiscoveredRulesConfigs.Num());
	for (int32 i = 0; i < DiscoveredRulesConfigs.Num(); ++i)
	{
		UPGXFlowRulesConfig* RulesConfig = DiscoveredRulesConfigs[i].Get();
		if (!IsValid(RulesConfig))
		{
			continue;
		}
		const EPGXFlowChannel EffectiveCh = DiscoveredRulesEffectiveChannels.IsValidIndex(i)
			? DiscoveredRulesEffectiveChannels[i]
			: RulesConfig->Channel;
		Entries.Add({ RulesConfig, EffectiveCh, i });

		// Validate authored rule tags so configuration errors surface explicitly at init time
		for (const auto& RulePair : RulesConfig->FlowRules)
		{
			if (!RulePair.Key.IsValid())
			{
				PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[BuildCache] Rules config '%s' contains an invalid origin key tag."),
					*RulesConfig->GetName());
			}
			for (const FGameplayTag& AllowedTag : RulePair.Value.AllowedDestinations)
			{
				if (!AllowedTag.IsValid())
				{
					PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[BuildCache] Rules config '%s' rule '%s' has an empty AllowedDestinations entry."),
						*RulesConfig->GetName(), *RulePair.Key.ToString());
				}
			}
			for (const FGameplayTag& DisallowedTag : RulePair.Value.DisallowedTagQueries)
			{
				if (!DisallowedTag.IsValid())
				{
					PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[BuildCache] Rules config '%s' rule '%s' has an empty DisallowedTagQueries entry."),
						*RulesConfig->GetName(), *RulePair.Key.ToString());
				}
			}
		}
	}

	Algo::Sort(Entries, [Policy, bPreserveTableOrder = bRulesDiscoveredFromDataTable](const FRulesEntry& A, const FRulesEntry& B)
	{
		const int32 ChannelA = static_cast<int32>(A.Channel);
		const int32 ChannelB = static_cast<int32>(B.Channel);
		if (ChannelA != ChannelB)
		{
			return ChannelA < ChannelB;
		}

		if (Policy == EPGXFlowDuplicateRulesPolicy::HighestPriorityWins)
		{
			if (A.Config->ConflictPriority != B.Config->ConflictPriority)
			{
				return A.Config->ConflictPriority > B.Config->ConflictPriority;
			}
		}
		else if (bPreserveTableOrder)
		{
			return A.OriginalIndex < B.OriginalIndex;
		}

		return A.Config->GetPathName() < B.Config->GetPathName();
	});

	for (const FRulesEntry& Entry : Entries)
	{
		UPGXFlowRulesConfig* RulesConfig = Entry.Config.Get();
		const EPGXFlowChannel Ch = Entry.Channel;
		if (!IsValidChannel(Ch))
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[BuildCache] Invalid channel in '%s' — skipped"), *RulesConfig->GetName());
			continue;
		}

		if (ChannelRulesMap.Contains(Ch))
		{
			TObjectPtr<UPGXFlowRulesConfig>& Existing = ChannelRulesMap.FindChecked(Ch);
			const FString ExistingName = IsValid(Existing.Get()) ? Existing->GetName() : TEXT("(none)");
			bool bReplaceExisting = false;

			switch (Policy)
			{
			case EPGXFlowDuplicateRulesPolicy::LastWins:
				bReplaceExisting = true;
				break;
			case EPGXFlowDuplicateRulesPolicy::HighestPriorityWins:
				if (!IsValid(Existing.Get())
					|| RulesConfig->ConflictPriority > Existing->ConflictPriority
					|| (RulesConfig->ConflictPriority == Existing->ConflictPriority
						&& RulesConfig->GetPathName() < Existing->GetPathName()))
				{
					bReplaceExisting = true;
				}
				break;
			case EPGXFlowDuplicateRulesPolicy::FirstWins:
			default:
				bReplaceExisting = false;
				break;
			}

			PGX_LOG_WARNING(LogPGXGameFlow,
				TEXT("[BuildCache] Duplicate rules for channel %s — existing='%s' candidate='%s' policy=%d action=%s"),
				*GetChannelName(Ch),
				*ExistingName,
				*RulesConfig->GetName(),
				static_cast<int32>(Policy),
				bReplaceExisting ? TEXT("replace") : TEXT("ignore"));

			if (bReplaceExisting)
			{
				Existing = RulesConfig;
			}
			continue;
		}

		ChannelRulesMap.Add(Ch, RulesConfig);
	}
}

void UPGXGameFlowSubsystem::ApplyInitialStates()
{
	if (!ActiveConfig) return;

	for (const auto& Pair : ActiveConfig->InitialChannelStates)
	{
		const EPGXFlowChannel Ch = Pair.Key;
		const FGameplayTag& InitTag = Pair.Value;

		if (!IsValidChannel(Ch)) continue;
		if (!InitTag.IsValid()) continue;

		const int32 Index = static_cast<int32>(Ch);
		ChannelStates[Index].CurrentTag = InitTag;
		ChannelStates[Index].LastTag = FGameplayTag();
		ChannelStates[Index].RevertStack.Reset();
		ChannelStates[Index].History.Reset();
		ChannelStates[Index].History.Add(FPGXFlowHistoryEntry(InitTag));

		PGX_LOG_INFO(LogPGXGameFlow, TEXT("[Init] Channel %s -> %s"),
			*GetChannelName(Ch), *InitTag.ToString());
	}
}

void UPGXGameFlowSubsystem::ResolveRuntimeBudgets()
{
	const UPGXGameFlowConfig* ConfigSource = ActiveConfig ? ActiveConfig.Get() : GetDefault<UPGXGameFlowConfig>();
	ResolvedMaxHistoryDepth = FMath::Max(1, ConfigSource->MaxHistoryDepth);
	ResolvedMaxFlowChannels = PGX_FLOW_CHANNEL_COUNT;

	if (!ActiveConfig)
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] No active config; using UPGXGameFlowConfig class defaults for runtime budgets."));
	}

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const int32 ProfileMaxHistory = PlatformCfg->GameFlowBudgets.MaxTransitionHistory;
			if (ProfileMaxHistory > 0)
			{
				ResolvedMaxHistoryDepth = FMath::Min(ResolvedMaxHistoryDepth, ProfileMaxHistory);
			}
			const int32 ProfileMaxChannels = PlatformCfg->GameFlowBudgets.MaxFlowChannels;
			if (ProfileMaxChannels > 0)
			{
				ResolvedMaxFlowChannels = FMath::Min(PGX_FLOW_CHANNEL_COUNT, ProfileMaxChannels);
			}
		}
	}

	PGX_LOG_INFO(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Runtime budgets resolved — MaxHistoryDepth=%d, MaxFlowChannels=%d"),
		ResolvedMaxHistoryDepth, ResolvedMaxFlowChannels);
}

// ============================================================================
// Console Commands
// ============================================================================

bool UPGXGameFlowSubsystem::TryParseChannelIndex(const FString& Arg, int32& OutIndex)
{
	const FString Trimmed = Arg.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return false;
	}

	for (const TCHAR Ch : Trimmed)
	{
		if (!FChar::IsDigit(Ch))
		{
			return false;
		}
	}

	const int64 Parsed = FCString::Atoi64(*Trimmed);
	if (Parsed < 0 || Parsed >= PGX_FLOW_CHANNEL_COUNT)
	{
		return false;
	}

	OutIndex = static_cast<int32>(Parsed);
	return true;
}

void UPGXGameFlowSubsystem::ExecuteConsoleCommand(const FString& CommandName, const TArray<FString>& Args, UWorld* World)
{
	if (!bIsInitialized)
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Console command '%s' ignored: subsystem not initialized."), *CommandName);
		return;
	}

	if (CommandName == TEXT("pgx.gameflow.canchange"))
	{
		if (Args.Num() < 2)
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Usage: pgx.gameflow.canchange <ChannelIndex 0-7> <GameplayTag>"));
			return;
		}
		int32 ChIdx = INDEX_NONE;
		if (!TryParseChannelIndex(Args[0], ChIdx))
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Invalid channel index '%s' (must be integer 0-%d)"), *Args[0], PGX_FLOW_CHANNEL_COUNT - 1);
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[1]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Invalid tag: %s"), *Args[1]);
			return;
		}
		const FPGXFlowResult Result = CanChangeByTag(static_cast<EPGXFlowChannel>(ChIdx), Tag);
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("CanChange [%s] -> %s: %s (%s)"),
			GChannelNames[ChIdx], *Tag.ToString(),
			Result.bSuccess ? TEXT("ALLOWED") : TEXT("DENIED"),
			*Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.gameflow.history"))
	{
		if (Args.Num() < 1)
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Usage: pgx.gameflow.history <ChannelIndex 0-7>"));
			return;
		}
		int32 ChIdx = INDEX_NONE;
		if (!TryParseChannelIndex(Args[0], ChIdx))
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Invalid channel index '%s' (must be integer 0-%d)"), *Args[0], PGX_FLOW_CHANNEL_COUNT - 1);
			return;
		}
		const FPGXFlowChannelState& State = ChannelStates[ChIdx];
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("=== History [%s] (%d entries) ==="), GChannelNames[ChIdx], State.History.Num());
		for (int32 j = 0; j < State.History.Num(); ++j)
		{
			const FPGXFlowHistoryEntry& Entry = State.History[j];
			PGX_LOG_INFO(LogPGXGameFlow, TEXT("  [%d] %s @ %s"),
				j, *Entry.FlowTag.ToString(), *Entry.Timestamp.ToString());
		}
		return;
	}
	if (CommandName == TEXT("pgx.gameflow.revert"))
	{
		if (!IsConsoleMutationAllowed())
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("pgx.gameflow.revert blocked: console mutation disabled by GameFlow config or Shipping build."));
			return;
		}
		if (Args.Num() < 1)
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Usage: pgx.gameflow.revert <ChannelIndex 0-7>"));
			return;
		}
		int32 ChIdx = INDEX_NONE;
		if (!TryParseChannelIndex(Args[0], ChIdx))
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Invalid channel index '%s' (must be integer 0-%d)"), *Args[0], PGX_FLOW_CHANNEL_COUNT - 1);
			return;
		}
		const FPGXFlowResult Result = RevertToPreviousFlowInternal(
			static_cast<EPGXFlowChannel>(ChIdx),
			nullptr,
			TAG_PGX_GameFlow_TransitionSource_Console.GetTag(),
			FGuid());
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("Revert [%s]: %s (%s)"),
			GChannelNames[ChIdx],
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAILED"),
			*Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.gameflow.rules"))
	{
		if (Args.Num() < 1)
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Usage: pgx.gameflow.rules <ChannelIndex 0-7>"));
			return;
		}
		int32 ChIdx = INDEX_NONE;
		if (!TryParseChannelIndex(Args[0], ChIdx))
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Invalid channel index '%s' (must be integer 0-%d)"), *Args[0], PGX_FLOW_CHANNEL_COUNT - 1);
			return;
		}
		const EPGXFlowChannel Ch = static_cast<EPGXFlowChannel>(ChIdx);
		const TObjectPtr<UPGXFlowRulesConfig>* FoundRules = ChannelRulesMap.Find(Ch);
		if (!FoundRules || !(*FoundRules))
		{
			PGX_LOG_INFO(LogPGXGameFlow, TEXT("[%s] No rules config loaded (permissive)"), GChannelNames[ChIdx]);
			return;
		}
		const UPGXFlowRulesConfig* RC = *FoundRules;
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("=== Rules [%s] (%d rules) ==="), GChannelNames[ChIdx], RC->FlowRules.Num());
		for (const auto& Pair : RC->FlowRules)
		{
			const FPGXFlowRule& Rule = Pair.Value;
			PGX_LOG_INFO(LogPGXGameFlow, TEXT("  Origin: %s | Allowed: %d | Disallowed: %d | Revert: %s"),
				*Pair.Key.ToString(),
				Rule.AllowedDestinations.Num(),
				Rule.DisallowedTagQueries.Num(),
				Rule.bAllowRevert ? TEXT("YES") : TEXT("NO"));
		}
		return;
	}
	if (CommandName == TEXT("pgx.gameflow.set"))
	{
		if (!IsConsoleMutationAllowed())
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("pgx.gameflow.set blocked: console mutation disabled by GameFlow config or Shipping build."));
			return;
		}
		if (Args.Num() < 2)
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Usage: pgx.gameflow.set <ChannelIndex 0-7> <GameplayTag>"));
			return;
		}
		int32 ChIdx = INDEX_NONE;
		if (!TryParseChannelIndex(Args[0], ChIdx))
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Invalid channel index '%s' (must be integer 0-%d)"), *Args[0], PGX_FLOW_CHANNEL_COUNT - 1);
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[1]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXGameFlow, TEXT("Invalid tag: %s"), *Args[1]);
			return;
		}
		const FPGXFlowResult Result = RequestTransition(
			static_cast<EPGXFlowChannel>(ChIdx),
			Tag,
			nullptr,
			TAG_PGX_GameFlow_TransitionSource_Console.GetTag(),
			FGuid());
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("SetState [%s] -> %s: %s (%s)"),
			GChannelNames[ChIdx], *Tag.ToString(),
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAILED"),
			*Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.gameflow.status"))
	{
		PGX_LOG_INFO(LogPGXGameFlow, TEXT("=== GameFlow Status ==="));
		for (int32 i = 0; i < PGX_FLOW_CHANNEL_COUNT; ++i)
		{
			const FGameplayTag& Tag = ChannelStates[i].CurrentTag;
			const FGameplayTag& Last = ChannelStates[i].LastTag;
			PGX_LOG_INFO(LogPGXGameFlow, TEXT("  [%s] Current: %s | Last: %s | History: %d | RevertDepth: %d"),
				GChannelNames[i],
				Tag.IsValid() ? *Tag.ToString() : TEXT("(none)"),
				Last.IsValid() ? *Last.ToString() : TEXT("(none)"),
				ChannelStates[i].History.Num(),
				ChannelStates[i].RevertStack.Num());
		}
		return;
	}
}

bool UPGXGameFlowSubsystem::ShouldLogTransitions() const
{
	const UPGXGameFlowConfig* ConfigSource = ActiveConfig ? ActiveConfig.Get() : GetDefault<UPGXGameFlowConfig>();
	return ConfigSource->bLogTransitions;
}

bool UPGXGameFlowSubsystem::ShouldVerboseDebug() const
{
	return ActiveConfig && ActiveConfig->bVerboseDebug;
}


int32 UPGXGameFlowSubsystem::GetResolvedMaxHistoryDepth() const
{
	if (ResolvedMaxHistoryDepth > 0)
	{
		return ResolvedMaxHistoryDepth;
	}

	const UPGXGameFlowConfig* ConfigSource = ActiveConfig ? ActiveConfig.Get() : GetDefault<UPGXGameFlowConfig>();
	return FMath::Max(1, ConfigSource->MaxHistoryDepth);
}

bool UPGXGameFlowSubsystem::IsConsoleMutationAllowed() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UPGXGameFlowConfig* ConfigSource = ActiveConfig ? ActiveConfig.Get() : GetDefault<UPGXGameFlowConfig>();
	return ConfigSource->bAllowConsoleMutations;
#endif
}

// ============================================================================
// Validation Engine
// ============================================================================

bool UPGXGameFlowSubsystem::IsInBranch(const FGameplayTag& Destination, const FGameplayTag& Rule)
{
	if (!Destination.IsValid() || !Rule.IsValid())
	{
		return false;
	}

	// EN: String-based branch check — works for ALL tags regardless of registration.
	//     Exact match OR destination is a descendant (starts with rule + ".").
	// ES: Verificacion de rama basada en strings — funciona para TODOS los tags sin importar registro.
	//     Match exacto O el destino es descendiente (empieza con rule + ".").
	const FString DestStr = Destination.ToString();
	const FString RuleStr = Rule.ToString();
	return (DestStr == RuleStr) || DestStr.StartsWith(RuleStr + TEXT("."));
}

const FPGXFlowRule* UPGXGameFlowSubsystem::FindRuleForCurrentState(EPGXFlowChannel Channel) const
{
	if (!IsValidChannel(Channel)) return nullptr;

	const int32 Index = static_cast<int32>(Channel);
	return FindRuleForTag(Channel, ChannelStates[Index].CurrentTag);
}

const FPGXFlowRule* UPGXGameFlowSubsystem::FindRuleForTag(EPGXFlowChannel Channel, const FGameplayTag& Tag) const
{
	if (!Tag.IsValid()) return nullptr;

	const TObjectPtr<UPGXFlowRulesConfig>* FoundRules = ChannelRulesMap.Find(Channel);
	if (!FoundRules || !(*FoundRules))
	{
		if (ShouldVerboseDebug())
		{
			PGX_LOG_VERBOSE(LogPGXGameFlow, TEXT("[Validation] Channel %s has no rules config; rule lookup for %s is permissive."),
				*GetChannelName(Channel), *Tag.ToString());
		}
		return nullptr;
	}

	// EN: Exact match lookup on current state tag (no parent fallback — matches BP behavior)
	// ES: Busqueda de match exacto en tag de estado actual (sin fallback a padres — coincide con comportamiento BP)
	const FPGXFlowRule* Found = (*FoundRules)->FlowRules.Find(Tag);
	if (ShouldVerboseDebug())
	{
		PGX_LOG_VERBOSE(LogPGXGameFlow, TEXT("[Validation] Rule lookup [%s] origin=%s -> %s"),
			*GetChannelName(Channel), *Tag.ToString(), Found ? TEXT("FOUND") : TEXT("PERMISSIVE"));
	}
	return Found;
}

bool UPGXGameFlowSubsystem::RunAllowedCheck(const FGameplayTag& Destination, const TArray<FGameplayTag>& AllowedDestinations)
{
	if (!Destination.IsValid())
	{
		return false;
	}

	// EN: Any IsInBranch match → PASS (destination is in an allowed branch)
	// ES: Cualquier match IsInBranch → PASA (destino esta en una rama permitida)
	for (const FGameplayTag& AllowedTag : AllowedDestinations)
	{
		if (AllowedTag.IsValid() && IsInBranch(Destination, AllowedTag))
		{
			return true;
		}
	}
	return false;
}

bool UPGXGameFlowSubsystem::RunDisallowedCheck(const FGameplayTag& Destination, const TArray<FGameplayTag>& DisallowedTagQueries)
{
	if (!Destination.IsValid())
	{
		return false;
	}

	// EN: Returns true if destination is NOT blocked (passes veto check)
	//     Returns false if destination IS blocked (veto applied)
	// ES: Retorna true si el destino NO esta bloqueado (pasa check de veto)
	//     Retorna false si el destino SI esta bloqueado (veto aplicado)
	for (const FGameplayTag& BlockedTag : DisallowedTagQueries)
	{
		if (BlockedTag.IsValid() && IsInBranch(Destination, BlockedTag))
		{
			return false; // Blocked
		}
	}
	return true; // Not blocked
}

FPGXFlowResult UPGXGameFlowSubsystem::ValidateTransitionFromState(EPGXFlowChannel Channel, const FGameplayTag& CurrentState, const FGameplayTag& Destination) const
{
	// EN: Full two-layer validation orchestrator (whitelist + blacklist veto)
	// ES: Orquestador de validacion en dos capas (lista blanca + veto lista negra)

	const FPGXFlowRule* Rule = FindRuleForTag(Channel, CurrentState);
	if (!Rule)
	{
		return FPGXFlowResult::MakeSuccess(TEXT("No rules for current state — open"));
	}

	const bool bAllowedEmpty = Rule->AllowedDestinations.IsEmpty();
	const bool bDisallowedEmpty = Rule->DisallowedTagQueries.IsEmpty();

	if (bAllowedEmpty && bDisallowedEmpty)
	{
		return FPGXFlowResult::MakeSuccess(TEXT("Rule has no restrictions — open"));
	}

	const bool bAllowedPass = bAllowedEmpty || RunAllowedCheck(Destination, Rule->AllowedDestinations);
	if (!bAllowedPass)
	{
		if (ShouldVerboseDebug())
		{
			PGX_LOG_VERBOSE(LogPGXGameFlow, TEXT("[Validation] Denied [%s] %s -> %s (whitelist rejected, ErrorCode=%d)"),
				*GetChannelName(Channel),
				CurrentState.IsValid() ? *CurrentState.ToString() : TEXT("(none)"),
				*Destination.ToString(),
				Rule->ErrorCode);
		}
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::ValidationError,
			FString::Printf(TEXT("Destination '%s' not in allowed branches from '%s'"),
				*Destination.ToString(),
				CurrentState.IsValid() ? *CurrentState.ToString() : TEXT("(none)")),
			Rule->ErrorCode);
	}

	if (!bDisallowedEmpty)
	{
		const bool bPassesVeto = RunDisallowedCheck(Destination, Rule->DisallowedTagQueries);
		if (!bPassesVeto)
		{
			if (ShouldVerboseDebug())
			{
				PGX_LOG_VERBOSE(LogPGXGameFlow, TEXT("[Validation] Denied [%s] %s -> %s (blacklist veto, ErrorCode=%d)"),
					*GetChannelName(Channel),
					CurrentState.IsValid() ? *CurrentState.ToString() : TEXT("(none)"),
					*Destination.ToString(),
					Rule->ErrorCode);
			}
			return FPGXFlowResult::MakeFail(
				EPGXFlowResultCode::ValidationError,
				FString::Printf(TEXT("Destination '%s' blocked by disallowed rule"),
					*Destination.ToString()),
				Rule->ErrorCode);
		}
	}

	return FPGXFlowResult::MakeSuccess(TEXT("Transition validated"));
}

FPGXFlowResult UPGXGameFlowSubsystem::ValidateRevertFromState(EPGXFlowChannel Channel, const FGameplayTag& CurrentState, const FGameplayTag& RevertTarget) const
{
	if (!RevertTarget.IsValid())
	{
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::InvalidContext,
			FString::Printf(TEXT("Channel %s has no previous state to revert to"), *GetChannelName(Channel)));
	}

	if (CurrentState == RevertTarget)
	{
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::RedundantState,
			FString::Printf(TEXT("Channel %s is already at target revert state %s"), *GetChannelName(Channel), *RevertTarget.ToString()));
	}

	const FPGXFlowRule* Rule = FindRuleForTag(Channel, CurrentState);
	if (Rule)
	{
		if (!Rule->bAllowRevert)
		{
			return FPGXFlowResult::MakeFail(
				EPGXFlowResultCode::ValidationError,
				FString::Printf(TEXT("Revert not allowed from state %s (bAllowRevert=false)"), *CurrentState.ToString()),
				Rule->ErrorCode);
		}

		if (!Rule->DisallowedTagQueries.IsEmpty() && !RunDisallowedCheck(RevertTarget, Rule->DisallowedTagQueries))
		{
			return FPGXFlowResult::MakeFail(
				EPGXFlowResultCode::ValidationError,
				FString::Printf(TEXT("Revert target '%s' blocked by disallowed rule from '%s'"),
					*RevertTarget.ToString(),
					CurrentState.IsValid() ? *CurrentState.ToString() : TEXT("(none)")),
				Rule->ErrorCode);
		}
	}

	return FPGXFlowResult::MakeSuccess(TEXT("Revert validated"));
}

FPGXFlowResult UPGXGameFlowSubsystem::ValidateTransition(EPGXFlowChannel Channel, const FGameplayTag& Destination) const
{
	const int32 Index = static_cast<int32>(Channel);
	return ValidateTransitionFromState(Channel, ChannelStates[Index].CurrentTag, Destination);
}

// ============================================================================
// State Mutation & FIFO Dispatch Queue
// ============================================================================

void UPGXGameFlowSubsystem::BuildSimulatedChannelState(
	EPGXFlowChannel Channel,
	FGameplayTag& OutCurrent,
	FGameplayTag& OutLast,
	TArray<FGameplayTag>& OutRevertStack) const
{
	const FPGXFlowChannelState& LiveState = ChannelStates[static_cast<int32>(Channel)];
	OutCurrent = LiveState.CurrentTag;
	OutLast = LiveState.LastTag;
	OutRevertStack = LiveState.RevertStack;

	const int32 MaxDepth = GetResolvedMaxHistoryDepth();
	for (const FPGXPendingTransition& Queued : PendingTransitions)
	{
		if (Queued.Channel != Channel)
		{
			continue;
		}

		if (Queued.bIsRevert)
		{
			if (!OutRevertStack.IsEmpty())
			{
				const FGameplayTag Target = OutRevertStack.Last();
				OutRevertStack.Pop();
				OutCurrent = Target;
				OutLast = OutRevertStack.IsEmpty() ? FGameplayTag() : OutRevertStack.Last();
			}
		}
		else
		{
			if (OutCurrent.IsValid())
			{
				OutRevertStack.Add(OutCurrent);
				while (OutRevertStack.Num() > MaxDepth)
				{
					OutRevertStack.RemoveAt(0);
				}
			}
			OutLast = OutCurrent;
			OutCurrent = Queued.TargetTag;
		}
	}
}

void UPGXGameFlowSubsystem::ApplyTransition(EPGXFlowChannel Channel, const FGameplayTag& NewTag, bool bFromRevert)
{
	const int32 Index = static_cast<int32>(Channel);
	FPGXFlowChannelState& State = ChannelStates[Index];
	const int32 MaxDepth = GetResolvedMaxHistoryDepth();

	if (bFromRevert)
	{
		if (!State.RevertStack.IsEmpty())
		{
			State.RevertStack.Pop();
		}
		State.CurrentTag = NewTag;
		State.LastTag = State.RevertStack.IsEmpty() ? FGameplayTag() : State.RevertStack.Last();
	}
	else
	{
		const FGameplayTag OldTag = State.CurrentTag;
		if (OldTag.IsValid())
		{
			State.RevertStack.Add(OldTag);
			while (State.RevertStack.Num() > MaxDepth)
			{
				State.RevertStack.RemoveAt(0);
			}
		}
		State.LastTag = OldTag;
		State.CurrentTag = NewTag;
	}

	State.History.Add(FPGXFlowHistoryEntry(NewTag));
	while (State.History.Num() > MaxDepth)
	{
		State.History.RemoveAt(0);
	}
}

void UPGXGameFlowSubsystem::BroadcastDelegates(
	EPGXFlowChannel Channel,
	const FGameplayTag& OldTag,
	const FGameplayTag& FlowTag,
	UObject* Source,
	const FGameplayTag& TransitionSourceTag,
	const FGuid& RequestId)
{
	switch (Channel)
	{
	case EPGXFlowChannel::Global:      OnFlowGlobalChanged.Broadcast(FlowTag, Source);     break;
	case EPGXFlowChannel::UI:          OnFlowUIChanged.Broadcast(FlowTag, Source);         break;
	case EPGXFlowChannel::Characters:  OnFlowCharactersChanged.Broadcast(FlowTag, Source); break;
	case EPGXFlowChannel::AI:          OnFlowAIChanged.Broadcast(FlowTag, Source);         break;
	case EPGXFlowChannel::Cameras:     OnFlowCamerasChanged.Broadcast(FlowTag, Source);    break;
	case EPGXFlowChannel::Systems:     OnFlowSystemsChanged.Broadcast(FlowTag, Source);    break;
	case EPGXFlowChannel::LevelLogic:  OnFlowLevelLogicChanged.Broadcast(FlowTag, Source); break;
	case EPGXFlowChannel::Actors:      OnFlowActorsChanged.Broadcast(FlowTag, Source);     break;
	default: break;
	}

	if (!bIsInitialized)
	{
		return;
	}

	OnFlowStateChangedNative.Broadcast(Channel, FlowTag, Source);

	if (!bIsInitialized)
	{
		return;
	}

	PublishBridgeMessage(Channel, OldTag, FlowTag, Source, TransitionSourceTag, RequestId);
}

void UPGXGameFlowSubsystem::PublishBridgeMessage(
	EPGXFlowChannel Channel,
	const FGameplayTag& OldTag,
	const FGameplayTag& NewTag,
	UObject* Source,
	const FGameplayTag& TransitionSourceTag,
	const FGuid& RequestId)
{
	UGameInstance* GI = GetGameInstance();
	if (!IsValid(GI))
	{
		return;
	}

	UPGXMessageSubsystem* MessageSubsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(GI);
	if (!IsValid(MessageSubsystem))
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Bridge message skipped: PGXMessageSubsystem unavailable."));
		return;
	}

	FPGXBridgeGameFlowChanged Message;
	Message.OldState = OldTag;
	Message.NewState = NewTag;
	Message.Timestamp = FPlatformTime::Seconds();
	Message.Channel = GetChannelTag(Channel);
	Message.TransitionSourceTag = TransitionSourceTag.IsValid()
		? TransitionSourceTag
		: TAG_PGX_GameFlow_TransitionSource_System.GetTag();
	Message.RequestId = RequestId.IsValid() ? RequestId : FGuid::NewGuid();

	MessageSubsystem->BroadcastMessage<FPGXBridgeGameFlowChanged>(TAG_PGX_Bridge_GameFlow_StateChanged, Message);

	if (ShouldVerboseDebug())
	{
		PGX_LOG_VERBOSE(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Bridge published channel=%s old=%s new=%s source=%s provenance=%s req=%s"),
			*GetChannelName(Channel),
			OldTag.IsValid() ? *OldTag.ToString() : TEXT("(none)"),
			NewTag.IsValid() ? *NewTag.ToString() : TEXT("(none)"),
			IsValid(Source) ? *Source->GetName() : TEXT("(none)"),
			*Message.TransitionSourceTag.ToString(),
			*Message.RequestId.ToString());
	}
}

void UPGXGameFlowSubsystem::RegisterBridgeListeners()
{
	UGameInstance* GI = GetGameInstance();
	if (!IsValid(GI))
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Bridge listener registration skipped: GameInstance unavailable."));
		return;
	}

	UPGXMessageSubsystem* MessageSubsystem = FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(GI);
	if (!IsValid(MessageSubsystem))
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Bridge listener registration skipped: PGXMessageSubsystem unavailable."));
		return;
	}

	LoadingSetStateListenerHandle = MessageSubsystem->RegisterListener<FPGXMessage>(
		TAG_PGX_Loading_GameFlow_SetState,
		this,
		&UPGXGameFlowSubsystem::HandleLoadingSetStateMessage);

	LoadingRevertListenerHandle = MessageSubsystem->RegisterListener<FPGXMessage>(
		TAG_PGX_Loading_GameFlow_Revert,
		this,
		&UPGXGameFlowSubsystem::HandleLoadingRevertMessage);

	BridgeRequestTransitionListenerHandle = MessageSubsystem->RegisterListener<FPGXBridgeGameFlowTransitionRequest>(
		TAG_PGX_Bridge_GameFlow_RequestTransition,
		this,
		&UPGXGameFlowSubsystem::HandleBridgeTransitionRequest);
}

void UPGXGameFlowSubsystem::UnregisterBridgeListeners()
{
	if (LoadingSetStateListenerHandle.IsValid())
	{
		LoadingSetStateListenerHandle.Unregister();
	}

	if (LoadingRevertListenerHandle.IsValid())
	{
		LoadingRevertListenerHandle.Unregister();
	}

	if (BridgeRequestTransitionListenerHandle.IsValid())
	{
		BridgeRequestTransitionListenerHandle.Unregister();
	}
}

void UPGXGameFlowSubsystem::HandleLoadingSetStateMessage(FGameplayTag /*Channel*/, const FPGXMessage& Message)
{
	if (!bIsInitialized || !IsInGameThread())
	{
		return;
	}

	if (!Message.MessageTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Loading set-state request ignored: invalid target state tag."));
		return;
	}

	const FPGXFlowResult Result = RequestTransition(
		EPGXFlowChannel::Global,
		Message.MessageTag,
		Message.Owner.Get(),
		TAG_PGX_GameFlow_TransitionSource_System.GetTag(),
		FGuid());
	if (!Result.bSuccess)
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Loading set-state request to '%s' rejected (%d): %s"),
			*Message.MessageTag.ToString(), static_cast<int32>(Result.Code), *Result.Description);
	}
}

void UPGXGameFlowSubsystem::HandleLoadingRevertMessage(FGameplayTag /*Channel*/, const FPGXMessage& Message)
{
	if (!bIsInitialized || !IsInGameThread())
	{
		return;
	}

	const FPGXFlowResult Result = RevertToPreviousFlowInternal(
		EPGXFlowChannel::Global,
		Message.Owner.Get(),
		TAG_PGX_GameFlow_TransitionSource_System.GetTag(),
		FGuid());
	if (!Result.bSuccess)
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Loading revert request rejected (%d): %s"),
			static_cast<int32>(Result.Code), *Result.Description);
	}
}

void UPGXGameFlowSubsystem::HandleBridgeTransitionRequest(FGameplayTag /*Channel*/, const FPGXBridgeGameFlowTransitionRequest& Request)
{
	if (!bIsInitialized || !IsInGameThread())
	{
		return;
	}

	if (!Request.TargetState.IsValid())
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Bridge transition request ignored: invalid TargetState."));
		return;
	}

	EPGXFlowChannel TargetChannel = EPGXFlowChannel::Global;
	if (Request.Channel.IsValid() && !ResolveChannelFromTag(Request.Channel, TargetChannel))
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Bridge transition request ignored: unrecognized channel tag '%s'."),
			*Request.Channel.ToString());
		return;
	}

	const FGameplayTag ProvenanceTag = Request.SourceTag.IsValid()
		? Request.SourceTag
		: TAG_PGX_GameFlow_TransitionSource_System.GetTag();

	const FPGXFlowResult Result = RequestTransition(
		TargetChannel,
		Request.TargetState,
		nullptr,
		ProvenanceTag,
		Request.RequestId);
	if (!Result.bSuccess)
	{
		PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Bridge transition request [%s -> %s] rejected (%d): %s"),
			*GetChannelName(TargetChannel), *Request.TargetState.ToString(),
			static_cast<int32>(Result.Code), *Result.Description);
	}
}

FPGXFlowResult UPGXGameFlowSubsystem::DrainPendingTransitions(int32 TrackedBatchGroupId)
{
	FPGXFlowResult Outcome = FPGXFlowResult::MakeSuccess(TEXT("State changed"));
	bIsDispatching = true;

	while (bIsInitialized && !PendingTransitions.IsEmpty())
	{
		const FPGXPendingTransition Item = PendingTransitions[0];
		PendingTransitions.RemoveAt(0);

		if (!IsValidChannel(Item.Channel) || !IsChannelAllowedByBudget(Item.Channel))
		{
			const FPGXFlowResult BudgetErr = FPGXFlowResult::MakeFail(
				EPGXFlowResultCode::ValidationError,
				FString::Printf(TEXT("Channel %s blocked by channel budget"), *GetChannelName(Item.Channel)));
			if (TrackedBatchGroupId != 0 && Item.BatchGroupId == TrackedBatchGroupId)
			{
				Outcome = BudgetErr;
				PendingTransitions.RemoveAll([TrackedBatchGroupId](const FPGXPendingTransition& Pending)
				{
					return Pending.BatchGroupId == TrackedBatchGroupId;
				});
			}
			continue;
		}

		const int32 Index = static_cast<int32>(Item.Channel);
		const FGameplayTag LiveCurrent = ChannelStates[Index].CurrentTag;
		FGameplayTag ResolvedTarget = Item.TargetTag;
		FPGXFlowResult StepValidation;

		if (Item.bIsRevert)
		{
			if (ChannelStates[Index].RevertStack.IsEmpty())
			{
				StepValidation = FPGXFlowResult::MakeFail(
					EPGXFlowResultCode::InvalidContext,
					FString::Printf(TEXT("Channel %s has no previous state to revert to"), *GetChannelName(Item.Channel)));
			}
			else
			{
				ResolvedTarget = ChannelStates[Index].RevertStack.Last();
				StepValidation = ValidateRevertFromState(Item.Channel, LiveCurrent, ResolvedTarget);
			}
		}
		else
		{
			if (LiveCurrent == ResolvedTarget)
			{
				StepValidation = FPGXFlowResult::MakeFail(
					EPGXFlowResultCode::RedundantState,
					FString::Printf(TEXT("Channel %s already in state %s"), *GetChannelName(Item.Channel), *ResolvedTarget.ToString()));
			}
			else
			{
				StepValidation = ValidateTransitionFromState(Item.Channel, LiveCurrent, ResolvedTarget);
			}
		}

		if (!StepValidation.bSuccess)
		{
			if (ShouldLogTransitions())
			{
				PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[%s] Transition DENIED -> %s: %s"),
					*GetChannelName(Item.Channel),
					ResolvedTarget.IsValid() ? *ResolvedTarget.ToString() : TEXT("(none)"),
					*StepValidation.Description);
			}

			if (TrackedBatchGroupId != 0 && Item.BatchGroupId == TrackedBatchGroupId)
			{
				Outcome = StepValidation;
				PendingTransitions.RemoveAll([TrackedBatchGroupId](const FPGXPendingTransition& Pending)
				{
					return Pending.BatchGroupId == TrackedBatchGroupId;
				});
			}
			else if (TrackedBatchGroupId == 0)
			{
				Outcome = StepValidation;
			}
			continue;
		}

		UObject* ResolvedSource = (Item.bHadValidSource && !Item.WeakSource.IsValid())
			? nullptr
			: Item.WeakSource.Get();

		ApplyTransition(Item.Channel, ResolvedTarget, Item.bIsRevert);

		if (ShouldLogTransitions())
		{
			PGX_LOG_INFO(LogPGXGameFlow, TEXT("[%s] %s%s -> %s"),
				*GetChannelName(Item.Channel),
				Item.bIsRevert ? TEXT("(Revert) ") : (Item.BatchGroupId != 0 ? TEXT("(Batch) ") : TEXT("")),
				LiveCurrent.IsValid() ? *LiveCurrent.ToString() : TEXT("(none)"),
				*ResolvedTarget.ToString());
		}

		BroadcastDelegates(
			Item.Channel,
			LiveCurrent,
			ResolvedTarget,
			ResolvedSource,
			Item.TransitionSourceTag,
			Item.RequestId);

		if (!bIsInitialized)
		{
			PendingTransitions.Reset();
			bIsDispatching = false;
			return FPGXFlowResult::MakeFail(
				EPGXFlowResultCode::NotInitialized,
				TEXT("GameFlow subsystem deinitialized during transition dispatch"));
		}
	}

	bIsDispatching = false;
	return Outcome;
}

FPGXFlowResult UPGXGameFlowSubsystem::ExecuteOrEnqueueTransition(const FPGXPendingTransition& Item)
{
	if (!IsInGameThread())
	{
		PGX_LOG_ERROR(LogPGXGameFlow, TEXT("[GameFlowSubsystem] State transition attempted off GameThread."));
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InternalFailure, TEXT("State mutation requires GameThread"));
	}

	if (!bIsInitialized)
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::NotInitialized, TEXT("GameFlow subsystem is not initialized"));
	}

	if (!IsValidChannel(Item.Channel))
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Invalid channel"));
	}

	if (!IsChannelAllowedByBudget(Item.Channel))
	{
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::ValidationError,
			FString::Printf(TEXT("Channel %s exceeds resolved MaxFlowChannels budget (%d)"),
				*GetChannelName(Item.Channel), ResolvedMaxFlowChannels));
	}

	if (!Item.bIsRevert && !Item.TargetTag.IsValid())
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Invalid flow tag"));
	}

	FGameplayTag SimCurrent;
	FGameplayTag SimLast;
	TArray<FGameplayTag> SimRevertStack;
	BuildSimulatedChannelState(Item.Channel, SimCurrent, SimLast, SimRevertStack);

	if (Item.bIsRevert)
	{
		const FGameplayTag SimTarget = SimRevertStack.IsEmpty() ? FGameplayTag() : SimRevertStack.Last();
		const FPGXFlowResult RevertValidation = ValidateRevertFromState(Item.Channel, SimCurrent, SimTarget);
		if (!RevertValidation.bSuccess)
		{
			if (ShouldLogTransitions())
			{
				PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[%s] Revert DENIED: %s"),
					*GetChannelName(Item.Channel), *RevertValidation.Description);
			}
			return RevertValidation;
		}
	}
	else
	{
		if (SimCurrent == Item.TargetTag)
		{
			return FPGXFlowResult::MakeFail(
				EPGXFlowResultCode::RedundantState,
				FString::Printf(TEXT("Channel %s already in state %s"), *GetChannelName(Item.Channel), *Item.TargetTag.ToString()));
		}

		const FPGXFlowResult ValidationResult = ValidateTransitionFromState(Item.Channel, SimCurrent, Item.TargetTag);
		if (!ValidationResult.bSuccess)
		{
			if (ShouldLogTransitions())
			{
				PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[%s] Transition DENIED -> %s: %s"),
					*GetChannelName(Item.Channel), *Item.TargetTag.ToString(), *ValidationResult.Description);
			}
			return ValidationResult;
		}
	}

	if (PendingTransitions.Num() >= MaxPendingTransitions)
	{
		PGX_LOG_ERROR(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Pending transition queue depth (%d) exceeded — potential re-entrancy loop."),
			MaxPendingTransitions);
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::ValidationError,
			TEXT("Transition queue depth limit exceeded"));
	}

	PendingTransitions.Add(Item);

	if (bIsDispatching)
	{
		return FPGXFlowResult::MakeSuccess(TEXT("Transition queued during active dispatch"));
	}

	return DrainPendingTransitions(0);
}

// ============================================================================
// Public API — Set
// ============================================================================

FPGXFlowResult UPGXGameFlowSubsystem::SetStateByTag(EPGXFlowChannel Channel, FGameplayTag FlowTag, UObject* Source)
{
	return RequestTransition(
		Channel,
		FlowTag,
		Source,
		TAG_PGX_GameFlow_TransitionSource_System.GetTag(),
		FGuid());
}

FPGXFlowResult UPGXGameFlowSubsystem::RequestTransition(
	EPGXFlowChannel Channel,
	FGameplayTag FlowTag,
	UObject* Source,
	FGameplayTag TransitionSourceTag,
	FGuid RequestId)
{
	FPGXPendingTransition Item;
	Item.bIsRevert = false;
	Item.Channel = Channel;
	Item.TargetTag = FlowTag;
	Item.WeakSource = Source;
	Item.bHadValidSource = IsValid(Source);
	Item.TransitionSourceTag = TransitionSourceTag.IsValid()
		? TransitionSourceTag
		: TAG_PGX_GameFlow_TransitionSource_System.GetTag();
	Item.RequestId = RequestId;
	Item.BatchGroupId = 0;

	return ExecuteOrEnqueueTransition(Item);
}

FPGXFlowResult UPGXGameFlowSubsystem::SetBatchSequentialStateByTag(EPGXFlowChannel Channel, const TArray<FGameplayTag>& FlowTags, UObject* Source)
{
	if (!IsInGameThread())
	{
		PGX_LOG_ERROR(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Batch state transition attempted off GameThread."));
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InternalFailure, TEXT("State mutation requires GameThread"));
	}

	if (!bIsInitialized)
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::NotInitialized, TEXT("GameFlow subsystem is not initialized"));
	}

	if (!IsValidChannel(Channel))
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Invalid channel"));
	}

	if (!IsChannelAllowedByBudget(Channel))
	{
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::ValidationError,
			FString::Printf(TEXT("Channel %s exceeds resolved MaxFlowChannels budget (%d)"),
				*GetChannelName(Channel), ResolvedMaxFlowChannels));
	}

	if (FlowTags.IsEmpty())
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Empty tag array"));
	}

	FGameplayTag SimCurrent;
	FGameplayTag SimLast;
	TArray<FGameplayTag> SimRevertStack;
	BuildSimulatedChannelState(Channel, SimCurrent, SimLast, SimRevertStack);

	for (int32 i = 0; i < FlowTags.Num(); ++i)
	{
		const FGameplayTag& Tag = FlowTags[i];
		if (!Tag.IsValid())
		{
			return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext,
				FString::Printf(TEXT("Invalid tag at index %d"), i));
		}

		if (SimCurrent == Tag)
		{
			return FPGXFlowResult::MakeFail(EPGXFlowResultCode::RedundantState,
				FString::Printf(TEXT("Redundant state at index %d: %s"), i, *Tag.ToString()));
		}

		const FPGXFlowResult StepValidation = ValidateTransitionFromState(Channel, SimCurrent, Tag);
		if (!StepValidation.bSuccess)
		{
			if (ShouldLogTransitions())
			{
				PGX_LOG_WARNING(LogPGXGameFlow, TEXT("[%s] Batch transition DENIED at index %d (%s): %s"),
					*GetChannelName(Channel), i, *Tag.ToString(), *StepValidation.Description);
			}
			return FPGXFlowResult::MakeFail(
				StepValidation.Code,
				FString::Printf(TEXT("Batch index %d: %s"), i, *StepValidation.Description),
				StepValidation.ErrorCode);
		}

		SimCurrent = Tag;
	}

	if (PendingTransitions.Num() + FlowTags.Num() > MaxPendingTransitions)
	{
		PGX_LOG_ERROR(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Pending transition queue depth (%d) exceeded by batch."),
			MaxPendingTransitions);
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::ValidationError, TEXT("Transition queue depth limit exceeded"));
	}

	const int32 BatchId = NextBatchGroupId++;
	const bool bHadSource = IsValid(Source);
	for (const FGameplayTag& Tag : FlowTags)
	{
		FPGXPendingTransition Item;
		Item.bIsRevert = false;
		Item.Channel = Channel;
		Item.TargetTag = Tag;
		Item.WeakSource = Source;
		Item.bHadValidSource = bHadSource;
		Item.TransitionSourceTag = TAG_PGX_GameFlow_TransitionSource_System.GetTag();
		Item.BatchGroupId = BatchId;
		PendingTransitions.Add(Item);
	}

	if (bIsDispatching)
	{
		return FPGXFlowResult::MakeSuccess(TEXT("Batch queued during active dispatch"));
	}

	const FPGXFlowResult DrainResult = DrainPendingTransitions(BatchId);
	return DrainResult.bSuccess
		? FPGXFlowResult::MakeSuccess(TEXT("Batch sequential applied"))
		: DrainResult;
}

FPGXFlowResult UPGXGameFlowSubsystem::SetBatchStateByTag(EPGXFlowChannel Channel, const FGameplayTagContainer& FlowTags, UObject* Source)
{
	// EN: Extract tags and sort deterministically by canonical tag string before sequential dispatch
	// ES: Extraer tags y ordenar deterministicamente por string canonico antes de ejecucion secuencial
	TArray<FGameplayTag> TagArray;
	FlowTags.GetGameplayTagArray(TagArray);
	TagArray.Sort([](const FGameplayTag& A, const FGameplayTag& B)
	{
		return A.ToString() < B.ToString();
	});

	return SetBatchSequentialStateByTag(Channel, TagArray, Source);
}

FPGXFlowResult UPGXGameFlowSubsystem::RevertToPreviousFlow(EPGXFlowChannel Channel, UObject* Source)
{
	return RevertToPreviousFlowInternal(
		Channel,
		Source,
		TAG_PGX_GameFlow_TransitionSource_System.GetTag(),
		FGuid());
}

FPGXFlowResult UPGXGameFlowSubsystem::RevertToPreviousFlowInternal(
	EPGXFlowChannel Channel,
	UObject* Source,
	const FGameplayTag& TransitionSourceTag,
	const FGuid& RequestId)
{
	FPGXPendingTransition Item;
	Item.bIsRevert = true;
	Item.Channel = Channel;
	Item.WeakSource = Source;
	Item.bHadValidSource = IsValid(Source);
	Item.TransitionSourceTag = TransitionSourceTag.IsValid()
		? TransitionSourceTag
		: TAG_PGX_GameFlow_TransitionSource_System.GetTag();
	Item.RequestId = RequestId;
	Item.BatchGroupId = 0;

	return ExecuteOrEnqueueTransition(Item);
}

// ============================================================================
// Public API — Validation
// ============================================================================

FPGXFlowResult UPGXGameFlowSubsystem::CanChangeByTag(EPGXFlowChannel Channel, FGameplayTag FlowTag) const
{
	if (!bIsInitialized)
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::NotInitialized, TEXT("GameFlow subsystem is not initialized"));
	}
	if (!IsValidChannel(Channel))
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Invalid channel"));
	}
	if (!IsChannelAllowedByBudget(Channel))
	{
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::ValidationError,
			FString::Printf(TEXT("Channel %s exceeds resolved MaxFlowChannels budget (%d)"),
				*GetChannelName(Channel), ResolvedMaxFlowChannels));
	}
	if (!FlowTag.IsValid())
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Invalid flow tag"));
	}

	const int32 Index = static_cast<int32>(Channel);
	if (ChannelStates[Index].CurrentTag == FlowTag)
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::RedundantState,
			FString::Printf(TEXT("Already in state %s"), *FlowTag.ToString()));
	}

	return ValidateTransition(Channel, FlowTag);
}

FPGXFlowResult UPGXGameFlowSubsystem::CanBatchChangeByTag(EPGXFlowChannel Channel, const TArray<FGameplayTag>& FlowTags) const
{
	if (!bIsInitialized)
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::NotInitialized, TEXT("GameFlow subsystem is not initialized"));
	}
	if (!IsValidChannel(Channel))
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Invalid channel"));
	}
	if (!IsChannelAllowedByBudget(Channel))
	{
		return FPGXFlowResult::MakeFail(
			EPGXFlowResultCode::ValidationError,
			FString::Printf(TEXT("Channel %s exceeds resolved MaxFlowChannels budget (%d)"),
				*GetChannelName(Channel), ResolvedMaxFlowChannels));
	}

	if (FlowTags.IsEmpty())
	{
		return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext, TEXT("Empty tag array"));
	}

	FGameplayTag SimulatedCurrent = ChannelStates[static_cast<int32>(Channel)].CurrentTag;

	for (int32 i = 0; i < FlowTags.Num(); ++i)
	{
		const FGameplayTag& Tag = FlowTags[i];

		if (!Tag.IsValid())
		{
			return FPGXFlowResult::MakeFail(EPGXFlowResultCode::InvalidContext,
				FString::Printf(TEXT("Invalid tag at index %d"), i));
		}

		if (SimulatedCurrent == Tag)
		{
			return FPGXFlowResult::MakeFail(EPGXFlowResultCode::RedundantState,
				FString::Printf(TEXT("Redundant state at index %d: %s"), i, *Tag.ToString()));
		}

		const FPGXFlowResult StepValidation = ValidateTransitionFromState(Channel, SimulatedCurrent, Tag);
		if (!StepValidation.bSuccess)
		{
			return FPGXFlowResult::MakeFail(StepValidation.Code,
				FString::Printf(TEXT("Batch index %d: %s"), i, *StepValidation.Description),
				StepValidation.ErrorCode);
		}

		SimulatedCurrent = Tag;
	}

	return FPGXFlowResult::MakeSuccess(TEXT("Batch validation passed"));
}

bool UPGXGameFlowSubsystem::IsCurrentFlowTag(EPGXFlowChannel Channel, FGameplayTag FlowTag) const
{
	if (!bIsInitialized || !IsValidChannel(Channel)) return false;
	return ChannelStates[static_cast<int32>(Channel)].CurrentTag == FlowTag;
}

bool UPGXGameFlowSubsystem::CheckCanRevert(EPGXFlowChannel Channel) const
{
	if (!bIsInitialized || !IsValidChannel(Channel) || !IsChannelAllowedByBudget(Channel))
	{
		return false;
	}

	const int32 Index = static_cast<int32>(Channel);
	if (ChannelStates[Index].RevertStack.IsEmpty())
	{
		return false;
	}

	const FGameplayTag RevertTarget = ChannelStates[Index].RevertStack.Last();
	return ValidateRevertFromState(Channel, ChannelStates[Index].CurrentTag, RevertTarget).bSuccess;
}

// ============================================================================
// Public API — Query
// ============================================================================

FGameplayTag UPGXGameFlowSubsystem::GetCurrentFlowTag(EPGXFlowChannel Channel) const
{
	if (!bIsInitialized || !IsValidChannel(Channel)) return FGameplayTag();
	return ChannelStates[static_cast<int32>(Channel)].CurrentTag;
}

FGameplayTag UPGXGameFlowSubsystem::GetLastFlowTag(EPGXFlowChannel Channel) const
{
	if (!bIsInitialized || !IsValidChannel(Channel)) return FGameplayTag();
	return ChannelStates[static_cast<int32>(Channel)].LastTag;
}

TArray<FPGXFlowHistoryEntry> UPGXGameFlowSubsystem::GetChannelHistory(EPGXFlowChannel Channel) const
{
	if (!bIsInitialized || !IsValidChannel(Channel)) return {};
	return ChannelStates[static_cast<int32>(Channel)].History;
}

bool UPGXGameFlowSubsystem::GetAllowedTransitionByTag(EPGXFlowChannel Channel, FGameplayTag FlowTag, FPGXFlowRule& OutRule) const
{
	if (!bIsInitialized || !IsValidChannel(Channel)) return false;
	const FPGXFlowRule* Rule = FindRuleForTag(Channel, FlowTag);
	if (Rule)
	{
		OutRule = *Rule;
		return true;
	}
	return false;
}

bool UPGXGameFlowSubsystem::GetAllowedTransitionByCurrentFlowTag(EPGXFlowChannel Channel, FPGXFlowRule& OutRule) const
{
	if (!bIsInitialized || !IsValidChannel(Channel)) return false;
	const FPGXFlowRule* Rule = FindRuleForCurrentState(Channel);
	if (Rule)
	{
		OutRule = *Rule;
		return true;
	}
	return false;
}

// ============================================================================
// Profile Integration
// ============================================================================

void UPGXGameFlowSubsystem::ApplyProfileConstraints(const FPGXResolvedProfile& Profile)
{
	int32 EnforcedMaxChannels = PGX_FLOW_CHANNEL_COUNT;
	int32 EnforcedMaxHistory = 0;

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const auto& B = PlatformCfg->GameFlowBudgets;
			EnforcedMaxChannels = B.MaxFlowChannels;
			EnforcedMaxHistory = B.MaxTransitionHistory;
		}
	}

	ResolveRuntimeBudgets();
	const int32 MaxDepth = GetResolvedMaxHistoryDepth();
	for (int32 i = 0; i < PGX_FLOW_CHANNEL_COUNT; ++i)
	{
		FPGXFlowChannelState& State = ChannelStates[i];
		while (State.History.Num() > MaxDepth)
		{
			State.History.RemoveAt(0);
		}
		while (State.RevertStack.Num() > MaxDepth)
		{
			State.RevertStack.RemoveAt(0);
		}
	}

	PGX_LOG_INFO(LogPGXGameFlow, TEXT("[GameFlowSubsystem] Profile constraints enforced — MaxChannels=%d (Active=%d), MaxHistory=%d, Mode=%d, HotReload=%d"),
		EnforcedMaxChannels, ResolvedMaxFlowChannels, EnforcedMaxHistory,
		static_cast<int32>(Profile.Identity.ProjectMode),
		Profile.Capabilities.bAllowHotReload);
}

void UPGXGameFlowSubsystem::HandleProfileChanged(const FPGXResolvedProfile& /*OldProfile*/, const FPGXResolvedProfile& NewProfile)
{
	ApplyProfileConstraints(NewProfile);
}

#if WITH_DEV_AUTOMATION_TESTS
void UPGXGameFlowSubsystem::InjectTestConfig(UPGXGameFlowConfig* TestConfig)
{
	ActiveConfig = TestConfig;
	DiscoveredConfigs.Reset();
	if (IsValid(TestConfig))
	{
		DiscoveredConfigs.Add(TestConfig);
	}
	BuildRulesCache();
	ResolveRuntimeBudgets();
}

void UPGXGameFlowSubsystem::InjectTestRulesConfigs(const TArray<UPGXFlowRulesConfig*>& TestRulesConfigs)
{
	DiscoveredRulesConfigs.Reset();
	DiscoveredRulesEffectiveChannels.Reset();
	bRulesDiscoveredFromDataTable = false;

	for (UPGXFlowRulesConfig* RulesConfig : TestRulesConfigs)
	{
		if (IsValid(RulesConfig))
		{
			DiscoveredRulesConfigs.Add(RulesConfig);
			DiscoveredRulesEffectiveChannels.Add(RulesConfig->Channel);
		}
	}
	BuildRulesCache();
}

void UPGXGameFlowSubsystem::ClearTestConfigs()
{
	PendingTransitions.Reset();
	bIsDispatching = false;
	DiscoverConfigs();
	BuildRulesCache();
	ResolveRuntimeBudgets();
	ResetChannelStatesForTesting();
	ApplyInitialStates();
}

void UPGXGameFlowSubsystem::RebuildRulesCacheForTesting()
{
	BuildRulesCache();
}

void UPGXGameFlowSubsystem::ResetChannelStatesForTesting()
{
	PendingTransitions.Reset();
	for (int32 i = 0; i < PGX_FLOW_CHANNEL_COUNT; ++i)
	{
		ChannelStates[i].Reset();
	}
}

const UPGXFlowRulesConfig* UPGXGameFlowSubsystem::GetRulesConfigForTesting(EPGXFlowChannel Channel) const
{
	const TObjectPtr<UPGXFlowRulesConfig>* FoundRules = ChannelRulesMap.Find(Channel);
	return FoundRules ? FoundRules->Get() : nullptr;
}

int32 UPGXGameFlowSubsystem::GetResolvedMaxHistoryDepthForTesting() const
{
	return GetResolvedMaxHistoryDepth();
}

bool UPGXGameFlowSubsystem::IsConsoleMutationAllowedForTesting() const
{
	return IsConsoleMutationAllowed();
}

void UPGXGameFlowSubsystem::OverrideResolvedMaxHistoryDepthForTesting(int32 MaxHistoryDepth)
{
	ResolvedMaxHistoryDepth = FMath::Max(1, MaxHistoryDepth);
	const int32 MaxDepth = GetResolvedMaxHistoryDepth();
	for (int32 i = 0; i < PGX_FLOW_CHANNEL_COUNT; ++i)
	{
		FPGXFlowChannelState& State = ChannelStates[i];
		while (State.History.Num() > MaxDepth)
		{
			State.History.RemoveAt(0);
		}
		while (State.RevertStack.Num() > MaxDepth)
		{
			State.RevertStack.RemoveAt(0);
		}
	}
}
#endif

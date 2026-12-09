// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLevelFlowSubsystem.h"
#include "Misc/Char.h"

namespace
{
	bool NormalizeOpenLevelOptions(const FString& RawOptions, FString& OutOptions)
	{
		OutOptions = RawOptions;
		OutOptions.TrimStartAndEndInline();
		while (OutOptions.StartsWith(TEXT("?")))
		{
			OutOptions.RightChopInline(1, EAllowShrinking::No);
		}
		for (const TCHAR Character : OutOptions)
		{
			if (FChar::IsControl(Character) || Character == TEXT('#') || Character == TEXT('|'))
			{
				OutOptions.Reset();
				return false;
			}
		}
		return true;
	}
}
#include "Logging/PGXLogMacros.h"
#include "PGXLevelFlowConfig.h"
#include "PGXLevelProfile.h"
#include "PGXLevelFlowSettings.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Utils/PGXConfigResolution.h"
#include "PGXLoadingRuntime.h"
#include "Tags/PGXLevelFlowTags.h"

// Core traceability
#include "Trace/PGXTraceHelper.h"
#include "Trace/PGXTraceTags.h"

// AssetRegistry for auto-discovery
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"

// Level loading & IWYU
#include "Engine/AssetManager.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "ShaderPipelineCache.h"

// LevelFlow actor
#include "PGXLevelFlowActor.h"

// Profile integration
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXPlatformConfig.h"

// Message bridge integration
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessage.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/Tags/PGXBridgeTags.h"

// EN: LevelFlow subsystem — complete implementation
//     (discovery, state machine, transition pipeline, timing, GameFlow, console)
// ES: Subsistema LevelFlow — implementacion completa
//     (descubrimiento, maquina de estados, pipeline de transicion, timing, GameFlow, consola)

// ============================================================================
// Static
// ============================================================================

TWeakObjectPtr<UPGXLevelFlowSubsystem> UPGXLevelFlowSubsystem::CachedInstance = nullptr;

// ============================================================================
// Lifecycle
// ============================================================================

void UPGXLevelFlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UPGXMessageSubsystem>();
	Collection.InitializeDependency<UPGXProfileSubsystem>();

	Super::Initialize(Collection);

	CachedInstance = this;

	DiscoverConfigs();
	MergeLevelCatalogs();

	PostLoadMapDelegateHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(
		this, &UPGXLevelFlowSubsystem::OnPostLoadMap);
	BindFailureDelegates();

	bIsInitialized = true;

	// EN: Register LevelFlow trace config only on dedicated tag if present (never clobber PGX.System.Loading)
	// ES: Registrar traza solo en tag dedicado si existe (nunca pisar PGX.System.Loading)
	const FGameplayTag LevelFlowSysTag = FGameplayTag::RequestGameplayTag(FName("PGX.System.LevelFlow"), false);
	if (LevelFlowSysTag.IsValid())
	{
		FPGXTraceConfig TraceConfig;
		if (ActiveConfig)
		{
			TraceConfig = ActiveConfig->TraceConfig;
		}
		FPGXTraceHelper::RegisterSystemTraceConfig(LevelFlowSysTag, TraceConfig);
		bRegisteredLevelFlowTraceConfig = true;
	}

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (ProfileSS->IsProfileResolved())
		{
			ApplyProfileConstraints(ProfileSS->GetResolvedProfile());
		}
		ProfileSS->OnProfileChangedNative.AddUObject(this, &ThisClass::HandleProfileChanged);
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlowSubsystem] Initialized: %d profiles, %d levels registered"),
		DiscoveredProfiles.Num(),
		MergedLevelCatalog.Num());
}

void UPGXLevelFlowSubsystem::Deinitialize()
{
	if (UPGXProfileSubsystem* Profile = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		Profile->OnProfileChangedNative.RemoveAll(this);
	}

	// EN: Restore original r.Streaming.PoolSize CVar modified by ApplyProfileConstraints
	// ES: Restaurar CVar original r.Streaming.PoolSize modificado por ApplyProfileConstraints
	if (bHasSavedOriginalPoolCVar)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize")))
		{
			CVar->Set(OriginalStreamingPool_MB, ECVF_SetByGameSetting);
		}
		bHasSavedOriginalPoolCVar = false;
	}

	ActiveTransitionGeneration++;
	if (ActiveStreamableHandle.IsValid())
	{
		ActiveStreamableHandle->CancelHandle();
		ActiveStreamableHandle.Reset();
	}
	if (TimingTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TimingTickerHandle);
		TimingTickerHandle.Reset();
	}
	CurrentState = EPGXLevelFlowState::Idle;
	bGameFlowLoadingStateApplied = false;

	if (PostLoadMapDelegateHandle.IsValid())
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapDelegateHandle);
		PostLoadMapDelegateHandle.Reset();
	}
	UnbindFailureDelegates();

	if (bRegisteredLevelFlowTraceConfig)
	{
		const FGameplayTag LevelFlowSysTag = FGameplayTag::RequestGameplayTag(FName("PGX.System.LevelFlow"), false);
		if (LevelFlowSysTag.IsValid())
		{
			FPGXTraceHelper::UnregisterSystemTraceConfig(LevelFlowSysTag);
		}
		bRegisteredLevelFlowTraceConfig = false;
	}

	if (CachedInstance.Get() == this)
	{
		CachedInstance.Reset();
	}
	bIsInitialized = false;

	MergedLevelCatalog.Empty();
	DiscoveredProfiles.Empty();
	ActiveConfig = nullptr;
	TransitionHistory.Empty();
	LoadedSubLevels.Empty();
	CurrentLevelFlowActorRef = nullptr;

	Super::Deinitialize();
}

void UPGXLevelFlowSubsystem::BindFailureDelegates()
{
	if (!GEngine) return;

	if (!NetworkFailureDelegateHandle.IsValid())
	{
		NetworkFailureDelegateHandle = GEngine->OnNetworkFailure().AddUObject(
			this, &ThisClass::OnNetworkFailure);
	}
	if (!TravelFailureDelegateHandle.IsValid())
	{
		TravelFailureDelegateHandle = GEngine->OnTravelFailure().AddUObject(
			this, &ThisClass::OnTravelFailure);
	}
}

void UPGXLevelFlowSubsystem::UnbindFailureDelegates()
{
	if (!GEngine) return;

	if (NetworkFailureDelegateHandle.IsValid())
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureDelegateHandle);
		NetworkFailureDelegateHandle.Reset();
	}
	if (TravelFailureDelegateHandle.IsValid())
	{
		GEngine->OnTravelFailure().Remove(TravelFailureDelegateHandle);
		TravelFailureDelegateHandle.Reset();
	}
}

void UPGXLevelFlowSubsystem::OnNetworkFailure(UWorld* World, UNetDriver* /*NetDriver*/, ENetworkFailure::Type /*FailureType*/, const FString& ErrorString)
{
	if (CurrentState == EPGXLevelFlowState::Idle) return;
	UGameInstance* LocalGI = GetGameInstance();
	if (World && LocalGI && World->GetGameInstance() != LocalGI) return;

	FailTransition(EPGXLevelFlowResultCode::LoadFailed,
		FString::Printf(TEXT("Network failure during transition: %s"), *ErrorString));
}

void UPGXLevelFlowSubsystem::OnTravelFailure(UWorld* World, ETravelFailure::Type /*FailureType*/, const FString& ErrorString)
{
	if (CurrentState == EPGXLevelFlowState::Idle) return;
	UGameInstance* LocalGI = GetGameInstance();
	if (World && LocalGI && World->GetGameInstance() != LocalGI) return;

	FailTransition(EPGXLevelFlowResultCode::LoadFailed,
		FString::Printf(TEXT("Travel failure during transition: %s"), *ErrorString));
}

// ============================================================================
// Discovery & Catalog
// ============================================================================

void UPGXLevelFlowSubsystem::DiscoverConfigs()
{
	const UPGXLevelFlowSettings* Settings = GetDefault<UPGXLevelFlowSettings>();

	if (Settings)
	{
		ActiveConfig = PGX::ResolveSingleConfig<UPGXLevelFlowConfig>(Settings->ActiveConfig, TEXT("LevelFlow"));
	}
	else
	{
		ActiveConfig = PGX::ResolveSingleConfig<UPGXLevelFlowConfig>(TSoftObjectPtr<UPGXLevelFlowConfig>(), TEXT("LevelFlow"));
	}

	bool bResolvedFromTable = false;
	if (Settings && !Settings->LevelCatalogTable.IsNull())
	{
		UDataTable* Table = Settings->LevelCatalogTable.LoadSynchronous();
		if (IsValid(Table))
		{
			const UScriptStruct* RowStruct = Table->GetRowStruct();
			if (!RowStruct || !RowStruct->IsChildOf(FPGXLevelCatalogRow::StaticStruct()))
			{
				PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] LevelCatalogTable '%s' has incompatible RowStruct — falling back to AssetRegistry."),
					*Table->GetName());
			}
			else
			{
				TArray<FName> RowNames = Table->GetRowNames();
				RowNames.Sort(FNameLexicalLess());
				for (const FName RowName : RowNames)
				{
					const FPGXLevelCatalogRow* Row = Table->FindRow<FPGXLevelCatalogRow>(RowName, TEXT("LevelFlowDiscovery"), false);
					if (!Row || Row->ProfileRef.IsNull()) { continue; }
					UPGXLevelProfile* Profile = Row->ProfileRef.LoadSynchronous();
					if (IsValid(Profile))
					{
						DiscoveredProfiles.AddUnique(Profile);
						PGX_LOG_INFO(LogPGXLoading, TEXT("[Discovery] Profile from DataTable (tag=%s): '%s' — %d levels"),
							*Row->CatalogTag.ToString(), *Profile->GetName(), Profile->LevelCatalog.Num());
					}
				}
				bResolvedFromTable = !DiscoveredProfiles.IsEmpty();
				if (bResolvedFromTable)
				{
					PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] %d profiles resolved from DataTable."), DiscoveredProfiles.Num());
				}
				else
				{
					PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] LevelCatalogTable yielded 0 valid profiles — falling back to AssetRegistry."));
				}
			}
		}
		else
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] LevelCatalogTable failed to load — falling back to AssetRegistry."));
		}
	}

	if (!bResolvedFromTable)
	{
		const FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		const IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

		FARFilter Filter;
		Filter.ClassPaths.Add(UPGXLevelProfile::StaticClass()->GetClassPathName());
		Filter.bRecursiveClasses = true;

		TArray<FAssetData> AssetDataList;
		AssetRegistry.GetAssets(Filter, AssetDataList);

		for (const FAssetData& AssetData : AssetDataList)
		{
			UPGXLevelProfile* Profile = Cast<UPGXLevelProfile>(AssetData.GetAsset());
			if (!Profile)
			{
				PGX_LOG_WARNING(LogPGXLoading, TEXT("[Discovery] Failed to load LevelProfile: %s"), *AssetData.GetObjectPathString());
				continue;
			}

			DiscoveredProfiles.AddUnique(Profile);
			PGX_LOG_INFO(LogPGXLoading, TEXT("[Discovery] Profile: '%s' — %d levels"),
				*Profile->GetName(), Profile->LevelCatalog.Num());
		}

		if (DiscoveredProfiles.Num() > 0)
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] %d profiles auto-discovered from AssetRegistry. "
				"Configure a DataTable in Project Settings > PGX > Level Flow to remove this warning."),
				DiscoveredProfiles.Num());
		}
	}
}

void UPGXLevelFlowSubsystem::MergeLevelCatalogs()
{
	MergedLevelCatalog.Empty();

	for (const UPGXLevelProfile* Profile : DiscoveredProfiles)
	{
		if (!Profile) continue;

		for (const auto& Pair : Profile->LevelCatalog)
		{
			const FGameplayTag& LevelTag = Pair.Key;
			const FPGXLevelEntry& Entry = Pair.Value;

			if (!LevelTag.IsValid())
			{
				PGX_LOG_WARNING(LogPGXLoading, TEXT("[MergeCatalogs] Invalid tag in profile '%s' — skipped"),
					*Profile->GetName());
				continue;
			}

			if (MergedLevelCatalog.Contains(LevelTag))
			{
				PGX_LOG_WARNING(LogPGXLoading, TEXT("[MergeCatalogs] Duplicate tag '%s' in profile '%s' — skipped (already registered)"),
					*LevelTag.ToString(), *Profile->GetName());
				continue;
			}

			MergedLevelCatalog.Add(LevelTag, Entry);
		}
	}
}

// ============================================================================
// State Machine
// ============================================================================

void UPGXLevelFlowSubsystem::SetTransitionState(EPGXLevelFlowState NewState)
{
	if (CurrentState == NewState) return;

	const EPGXLevelFlowState OldState = CurrentState;
	CurrentState = NewState;

	const FGameplayTag& RelevantTag = ActiveTransitionTargetTag.IsValid()
		? ActiveTransitionTargetTag
		: CurrentLevelTag;

	OnLevelFlowStateChangedNative.Broadcast(NewState, RelevantTag);

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] State: %d → %d (Level: %s)"),
		static_cast<int32>(OldState),
		static_cast<int32>(NewState),
		RelevantTag.IsValid() ? *RelevantTag.ToString() : TEXT("(none)"));
}

// ============================================================================
// Transition Pipeline — Request
// ============================================================================

FPGXLevelFlowResult UPGXLevelFlowSubsystem::RequestLevelTransition(FGameplayTag LevelTag, UObject* /*Source*/)
{
	// Guard: initialized
	if (!bIsInitialized)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("LevelFlow subsystem not initialized"));
	}

	// Guard: not already transitioning
	if (CurrentState != EPGXLevelFlowState::Idle)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TransitionInProgress,
			FString::Printf(TEXT("Transition already in progress (state: %d)"), static_cast<int32>(CurrentState)));
	}

	// Guard: valid tag
	if (!LevelTag.IsValid())
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TagNotFound, TEXT("Invalid level tag"));
	}

	// Resolve tag
	const FPGXLevelEntry* FoundEntry = MergedLevelCatalog.Find(LevelTag);
	if (!FoundEntry)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TagNotFound,
			FString::Printf(TEXT("Level tag '%s' not found in catalog"), *LevelTag.ToString()));
	}

	// Guard: not same level
	if (CurrentLevelTag == LevelTag)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::AlreadyInLevel,
			FString::Printf(TEXT("Already in level '%s'"), *LevelTag.ToString()));
	}

	ActiveTransitionGeneration++;
	const uint64 TransitionGen = ActiveTransitionGeneration;
	ActiveTransitionEntry = *FoundEntry;
	ActiveTransitionTargetTag = LevelTag;
	ActiveTransitionFromTag = CurrentLevelTag;
	TransitionStartTime = FPlatformTime::Seconds();
	TransitionProgressValue = 0.0f;
	PostLoadElapsed = 0.0f;
	ShadersOnEntry = 0;
	bGameFlowLoadingStateApplied = false;

	SetTransitionState(EPGXLevelFlowState::Preparing);

	if (APGXLevelFlowActor* Actor = CurrentLevelFlowActorRef.Get())
	{
		Actor->OnLevelExiting();
	}

	OnTransitionStarted.Broadcast(LevelTag);
	OnTransitionStartedNative.Broadcast(LevelTag);
	PublishLevelFlowBridgeTransition(TAG_PGX_Bridge_LevelFlow_TransitionStarted.GetTag(), LevelTag, ActiveTransitionEntry.LevelPath, true);

	// EN: Guard against reentrant cancel/failure inside OnTransitionStarted listeners
	// ES: Proteger contra cancelacion/fallo reentrante en listeners de OnTransitionStarted
	if (ActiveTransitionGeneration != TransitionGen || CurrentState != EPGXLevelFlowState::Preparing)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::Cancelled,
			TEXT("Transition aborted during start notification"));
	}

	SetGameFlowLoading();

	switch (ActiveTransitionEntry.LoadStrategy)
	{
	case EPGXLoadStrategy::AsyncLoad:
		SetTransitionState(EPGXLevelFlowState::Loading);
		StartAsyncLoad();
		break;

	case EPGXLoadStrategy::SyncLoad:
		SetTransitionState(EPGXLevelFlowState::Loading);
		SetTransitionState(EPGXLevelFlowState::Transitioning);
		ExecuteOpenLevel();
		break;

	case EPGXLoadStrategy::StreamSubLevel:
		PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] StreamSubLevel strategy used via RequestLevelTransition — use RequestSubLevelLoad instead"));
		FailTransition(EPGXLevelFlowResultCode::LoadFailed, TEXT("StreamSubLevel should use RequestSubLevelLoad"));
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("Use RequestSubLevelLoad for sub-level streaming"));
	}

	if (ActiveTransitionGeneration != TransitionGen || CurrentState == EPGXLevelFlowState::Idle)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			FString::Printf(TEXT("Transition to '%s' failed synchronously"), *LevelTag.ToString()));
	}

	return FPGXLevelFlowResult::MakeSuccess(
		FString::Printf(TEXT("Transition to '%s' started"), *LevelTag.ToString()));
}

// ============================================================================
// Transition Pipeline — Async Load
// ============================================================================

void UPGXLevelFlowSubsystem::StartAsyncLoad()
{
	const FSoftObjectPath AssetPath = ActiveTransitionEntry.LevelReference.ToSoftObjectPath();

	if (!AssetPath.IsValid())
	{
		const FString ExplicitPath = ResolveLevelPath(ActiveTransitionEntry);
		if (!ExplicitPath.IsEmpty())
		{
			TransitionProgressValue = 0.5f;
			BroadcastProgressUpdate();
			SetTransitionState(EPGXLevelFlowState::Transitioning);
			ExecuteOpenLevel();
			return;
		}

		FailTransition(EPGXLevelFlowResultCode::LoadFailed,
			FString::Printf(TEXT("Invalid LevelReference and empty LevelPath for '%s'"), *ActiveTransitionTargetTag.ToString()));
		return;
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Starting async load: %s"), *AssetPath.ToString());

	FStreamableManager& Manager = UAssetManager::GetStreamableManager();
	ActiveStreamableHandle = Manager.RequestAsyncLoad(
		AssetPath,
		FStreamableDelegate::CreateUObject(this, &UPGXLevelFlowSubsystem::OnAsyncLoadComplete)
	);

	if (!ActiveStreamableHandle.IsValid())
	{
		FailTransition(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("Failed to create async load handle"));
	}
}

void UPGXLevelFlowSubsystem::OnAsyncLoadComplete()
{
	if (CurrentState != EPGXLevelFlowState::Loading)
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] Async load completed but state is %d (expected Loading) — ignoring"),
			static_cast<int32>(CurrentState));
		return;
	}

	if (!ActiveStreamableHandle.IsValid() || !ActiveStreamableHandle->HasLoadCompleted())
	{
		FailTransition(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("Async load failed or was cancelled"));
		return;
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Async load complete for '%s'"),
		*ActiveTransitionTargetTag.ToString());

	TransitionProgressValue = 0.5f;
	BroadcastProgressUpdate();

	SetTransitionState(EPGXLevelFlowState::Transitioning);
	ExecuteOpenLevel();
}

// ============================================================================
// Transition Pipeline — OpenLevel
// ============================================================================

void UPGXLevelFlowSubsystem::ExecuteOpenLevel()
{
	const FString MapPath = ResolveLevelPath(ActiveTransitionEntry);

	if (MapPath.IsEmpty())
	{
		FailTransition(EPGXLevelFlowResultCode::LoadFailed,
			FString::Printf(TEXT("Cannot resolve level path for '%s'"), *ActiveTransitionTargetTag.ToString()));
		return;
	}

	FString OpenLevelOptions;
	if (const FString* RawOptions = ActiveTransitionEntry.CustomParams.Find(FName(TEXT("OpenLevelOptions"))))
	{
		if (!NormalizeOpenLevelOptions(*RawOptions, OpenLevelOptions))
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] OpenLevelOptions contains an unsafe separator or control character — transition rejected"));
			FailTransition(EPGXLevelFlowResultCode::LoadFailed, TEXT("Invalid OpenLevelOptions"));
			return;
		}
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] OpenLevel: %s (options=%s)"), *MapPath, *OpenLevelOptions);

	LoadedSubLevels.Empty();
	ActiveStreamableHandle.Reset();

	UGameplayStatics::OpenLevel(this, FName(*MapPath), true, OpenLevelOptions);
}

#if WITH_DEV_AUTOMATION_TESTS
bool UPGXLevelFlowSubsystem::NormalizeOpenLevelOptionsForTesting(const FString& RawOptions, FString& OutOptions)
{
	return NormalizeOpenLevelOptions(RawOptions, OutOptions);
}
#endif

// ============================================================================
// Transition Pipeline — Post-Load Map Detection
// ============================================================================

void UPGXLevelFlowSubsystem::OnPostLoadMap(UWorld* NewWorld)
{
	if (CurrentState != EPGXLevelFlowState::Transitioning)
	{
		return;
	}

	UGameInstance* LocalGI = GetGameInstance();
	if (!NewWorld || !IsValid(LocalGI) || NewWorld->GetGameInstance() != LocalGI)
	{
		return;
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] New world loaded — entering PostLoad"));

	SetTransitionState(EPGXLevelFlowState::PostLoad);
	StartPostLoadTiming();
}

// ============================================================================
// Transition Pipeline — PostLoad Timing Algorithm
// ============================================================================

void UPGXLevelFlowSubsystem::StartPostLoadTiming()
{
	PostLoadElapsed = 0.0f;
	ShadersOnEntry = static_cast<int32>(FShaderPipelineCache::NumPrecompilesRemaining());
	TransitionProgressValue = 0.6f;

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] PostLoad timing started — Shaders pending: %d, MinTime: %.2f, MaxTime: %.2f"),
		ShadersOnEntry,
		GetActiveTiming().MinTime,
		GetActiveTiming().MaxTime);

	TimingTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UPGXLevelFlowSubsystem::OnTimingTick),
		0.0f
	);
}

bool UPGXLevelFlowSubsystem::OnTimingTick(float DeltaTime)
{
	if (CurrentState != EPGXLevelFlowState::PostLoad)
	{
		return false;
	}

	PostLoadElapsed += DeltaTime;
	const FPGXTransitionTiming& Timing = GetActiveTiming();

	if (PostLoadElapsed < Timing.MinTime)
	{
		const float SafeMinTime = FMath::Max(KINDA_SMALL_NUMBER, Timing.MinTime);
		TransitionProgressValue = 0.6f + (PostLoadElapsed / SafeMinTime) * 0.2f;
		BroadcastProgressUpdate();
		return true;
	}

	bool bAllConditionsMet = true;

	if (Timing.bWaitForShaderCompilation)
	{
		const int32 Remaining = static_cast<int32>(FShaderPipelineCache::NumPrecompilesRemaining());
		if (Remaining > 0)
		{
			bAllConditionsMet = false;
		}
	}

	if (bAllConditionsMet || PostLoadElapsed >= Timing.MaxTime)
	{
		const bool bTimedOut = !bAllConditionsMet && (PostLoadElapsed >= Timing.MaxTime);
		CompleteTransition(bTimedOut);
		return false;
	}

	const float Denom = FMath::Max(KINDA_SMALL_NUMBER, Timing.MaxTime - Timing.MinTime);
	const float ConditionProgress = FMath::Clamp(
		(PostLoadElapsed - Timing.MinTime) / Denom,
		0.0f, 1.0f);
	TransitionProgressValue = 0.8f + ConditionProgress * 0.15f;
	BroadcastProgressUpdate();

	return true;
}

// ============================================================================
// Transition Pipeline — Complete
// ============================================================================

void UPGXLevelFlowSubsystem::CompleteTransition(bool bTimedOut)
{
	if (TimingTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TimingTickerHandle);
		TimingTickerHandle.Reset();
	}

	ActiveTransitionGeneration++;
	TransitionProgressValue = 1.0f;

	PreviousLevelTag = ActiveTransitionFromTag;
	CurrentLevelTag = ActiveTransitionTargetTag;
	const FGameplayTag CompletedTargetTag = CurrentLevelTag;

	RecordTransition(bTimedOut, EPGXLevelFlowResultCode::Success);

	if (ActiveTransitionEntry.GameFlowTagOnEnter.IsValid())
	{
		SetGameFlowOnEnter();
		bGameFlowLoadingStateApplied = false;
	}
	else if (bGameFlowLoadingStateApplied)
	{
		RevertGameFlow();
	}

	ActiveTransitionTargetTag = FGameplayTag();
	ActiveTransitionFromTag = FGameplayTag();

	SetTransitionState(EPGXLevelFlowState::Complete);
	SetTransitionState(EPGXLevelFlowState::Idle);

	if (APGXLevelFlowActor* Actor = CurrentLevelFlowActorRef.Get())
	{
		Actor->OnLevelReady();
	}

	OnTransitionCompleted.Broadcast(CompletedTargetTag);
	OnTransitionCompletedNative.Broadcast(CompletedTargetTag);
	BroadcastProgressUpdate();
	PublishLevelFlowBridgeTransition(TAG_PGX_Bridge_LevelFlow_TransitionCompleted.GetTag(), CompletedTargetTag, ActiveTransitionEntry.LevelPath, false);
}

// ============================================================================
// Transition Pipeline — Failure
// ============================================================================

void UPGXLevelFlowSubsystem::FailTransition(EPGXLevelFlowResultCode Code, const FString& Reason)
{
	PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] Transition FAILED: %s (code: %d)"),
		*Reason, static_cast<int32>(Code));

	ActiveTransitionGeneration++;

	if (ActiveStreamableHandle.IsValid())
	{
		ActiveStreamableHandle->CancelHandle();
		ActiveStreamableHandle.Reset();
	}
	if (TimingTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TimingTickerHandle);
		TimingTickerHandle.Reset();
	}

	const FGameplayTag FailedTargetTag = ActiveTransitionTargetTag;

	RecordTransition(false, Code);
	RevertGameFlow();

	ActiveTransitionTargetTag = FGameplayTag();
	ActiveTransitionFromTag = FGameplayTag();
	TransitionProgressValue = 0.0f;
	PostLoadElapsed = 0.0f;
	ShadersOnEntry = 0;

	SetTransitionState(EPGXLevelFlowState::Failed);
	SetTransitionState(EPGXLevelFlowState::Idle);

	OnTransitionFailed.Broadcast(Reason, FailedTargetTag);
	OnTransitionFailedNative.Broadcast(FailedTargetTag, Reason);
}

// ============================================================================
// Cancel Transition
// ============================================================================

FPGXLevelFlowResult UPGXLevelFlowSubsystem::CancelTransition()
{
	if (CurrentState == EPGXLevelFlowState::Idle)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::Cancelled,
			TEXT("No active transition to cancel"));
	}

	// EN: Cannot cancel during Transitioning — OpenLevel already called, world is changing
	// ES: No se puede cancelar durante Transitioning — OpenLevel ya llamado, mundo esta cambiando
	if (CurrentState == EPGXLevelFlowState::Transitioning)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TransitionInProgress,
			TEXT("Cannot cancel: OpenLevel already called"));
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Transition cancelled (was in state %d)"),
		static_cast<int32>(CurrentState));

	FailTransition(EPGXLevelFlowResultCode::Cancelled, TEXT("Transition cancelled by user"));

	return FPGXLevelFlowResult::MakeSuccess(TEXT("Transition cancelled"));
}

// ============================================================================
// Actor Registration
// ============================================================================

void UPGXLevelFlowSubsystem::RegisterLevelFlowActor(APGXLevelFlowActor* Actor)
{
	if (!IsValid(Actor))
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlow] Attempted to register null actor"));
		return;
	}

	// EN: Ignore actors inside streamed sub-levels so they do not overwrite the persistent level's actor
	// ES: Ignorar actores en sub-niveles cargados para no sobrescribir el actor del nivel persistente
	if (ULevel* ActorLevel = Actor->GetLevel())
	{
		if (!ActorLevel->IsPersistentLevel())
		{
			return;
		}
	}

	CurrentLevelFlowActorRef = Actor;

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Actor registered: %s (LevelTag: %s)"),
		*Actor->GetName(),
		*Actor->LevelTag.ToString());

	if (CurrentState == EPGXLevelFlowState::Idle && !CurrentLevelTag.IsValid())
	{
		CurrentLevelTag = Actor->LevelTag;
		PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Adopted current level from actor: %s"),
			*CurrentLevelTag.ToString());
	}
}

void UPGXLevelFlowSubsystem::UnregisterLevelFlowActor(APGXLevelFlowActor* Actor)
{
	if (!Actor) return;

	if (CurrentLevelFlowActorRef.Get() == Actor)
	{
		CurrentLevelFlowActorRef = nullptr;
		PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Actor unregistered: %s"), *Actor->GetName());
	}
}

APGXLevelFlowActor* UPGXLevelFlowSubsystem::GetCurrentLevelFlowActor() const
{
	return CurrentLevelFlowActorRef.Get();
}

// ============================================================================
// Query API
// ============================================================================

bool UPGXLevelFlowSubsystem::ResolveLevelByTag(FGameplayTag LevelTag, FPGXLevelEntry& OutEntry) const
{
	const FPGXLevelEntry* Found = MergedLevelCatalog.Find(LevelTag);
	if (Found)
	{
		OutEntry = *Found;
		return true;
	}
	return false;
}

TArray<FGameplayTag> UPGXLevelFlowSubsystem::GetRegisteredLevelTags() const
{
	TArray<FGameplayTag> Tags;
	MergedLevelCatalog.GetKeys(Tags);
	return Tags;
}

// EN: IPGXTaggedRegistry facade — exposes MergedLevelCatalog via the canonical
//     tag-keyed read contract. Behavior-preserving: same data, unified interface
//     so cross-plugin consumers can treat LevelFlow like any tagged registry.
// ES: Fachada IPGXTaggedRegistry — expone MergedLevelCatalog via el contrato
//     canonico de lectura keyed-por-tag. Behavior-preserving: mismos datos,
//     interfaz unificada para que consumers cross-plugin traten LevelFlow
//     como cualquier registry tagged.
// Keep validation output aligned with the shared PGX result contract.
bool UPGXLevelFlowSubsystem::HasEntryByTag(FGameplayTag Tag) const
{
	return MergedLevelCatalog.Contains(Tag);
}

int32 UPGXLevelFlowSubsystem::GetCount() const
{
	return MergedLevelCatalog.Num();
}

void UPGXLevelFlowSubsystem::GetSnapshot(TArray<FGameplayTag>& OutTags) const
{
	MergedLevelCatalog.GetKeys(OutTags);
}

// ============================================================================
// Sub-Level API (Basic Implementation)
// ============================================================================

void UPGXLevelFlowSubsystem::PruneStaleSubLevels()
{
	TArray<FGameplayTag> StaleKeys;
	for (const auto& Pair : LoadedSubLevels)
	{
		ULevelStreamingDynamic* StreamLevel = Pair.Value.Get();
		if (!IsValid(StreamLevel) || (!StreamLevel->ShouldBeLoaded() && !StreamLevel->IsLevelLoaded()))
		{
			StaleKeys.Add(Pair.Key);
		}
	}
	for (const FGameplayTag& Key : StaleKeys)
	{
		LoadedSubLevels.Remove(Key);
	}
}

FPGXLevelFlowResult UPGXLevelFlowSubsystem::RequestSubLevelLoad(FGameplayTag SubLevelTag)
{
	if (!bIsInitialized)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("LevelFlow subsystem not initialized"));
	}

	if (CurrentState != EPGXLevelFlowState::Idle)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TransitionInProgress,
			TEXT("Cannot load sub-level while persistent level transition is active"));
	}

	if (!SubLevelTag.IsValid())
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TagNotFound,
			TEXT("Invalid sub-level tag"));
	}

	PruneStaleSubLevels();

	if (LoadedSubLevels.Contains(SubLevelTag))
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::AlreadyInLevel,
			FString::Printf(TEXT("Sub-level '%s' already loaded"), *SubLevelTag.ToString()));
	}

	if (EnforcedMaxLoadedSubLevels > 0 && LoadedSubLevels.Num() >= EnforcedMaxLoadedSubLevels)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			FString::Printf(
				TEXT("Sub-level '%s' rejected — platform budget cap reached (%d/%d loaded). "
				     "Increase platform LevelFlowBudgets.MaxLoadedSubLevels or unload before requesting more."),
				*SubLevelTag.ToString(),
				LoadedSubLevels.Num(),
				EnforcedMaxLoadedSubLevels));
	}

	const FPGXLevelEntry* CurrentEntry = MergedLevelCatalog.Find(CurrentLevelTag);
	if (!CurrentEntry)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TagNotFound,
			TEXT("No current level entry — cannot resolve sub-level"));
	}

	const FPGXSubLevelEntry* SubEntry = nullptr;
	for (const FPGXSubLevelEntry& Entry : CurrentEntry->SubLevels)
	{
		if (Entry.SubLevelTag == SubLevelTag)
		{
			SubEntry = &Entry;
			break;
		}
	}

	if (!SubEntry)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TagNotFound,
			FString::Printf(TEXT("Sub-level '%s' not found in current level"), *SubLevelTag.ToString()));
	}

	const FString SubLevelPath = SubEntry->SubLevelReference.ToSoftObjectPath().GetLongPackageName();
	if (SubLevelPath.IsEmpty())
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("Sub-level has empty reference"));
	}

	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("No valid world"));
	}

	bool bSuccess = false;
	ULevelStreamingDynamic* StreamingLevel = ULevelStreamingDynamic::LoadLevelInstance(
		World,
		SubLevelPath,
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		bSuccess
	);

	if (!bSuccess || !IsValid(StreamingLevel))
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			FString::Printf(TEXT("Failed to stream sub-level '%s'"), *SubLevelTag.ToString()));
	}

	LoadedSubLevels.Add(SubLevelTag, StreamingLevel);
	OnSubLevelLoadedDelegate.Broadcast(SubLevelTag);

	if (APGXLevelFlowActor* Actor = CurrentLevelFlowActorRef.Get())
	{
		Actor->OnSubLevelLoaded(SubLevelTag);
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Sub-level load requested: %s"), *SubLevelTag.ToString());

	return FPGXLevelFlowResult::MakeSuccess(
		FString::Printf(TEXT("Sub-level '%s' loaded"), *SubLevelTag.ToString()));
}

FPGXLevelFlowResult UPGXLevelFlowSubsystem::RequestSubLevelUnload(FGameplayTag SubLevelTag)
{
	if (!bIsInitialized)
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::LoadFailed,
			TEXT("LevelFlow subsystem not initialized"));
	}

	if (!SubLevelTag.IsValid())
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TagNotFound,
			TEXT("Invalid sub-level tag"));
	}

	PruneStaleSubLevels();

	if (!LoadedSubLevels.Contains(SubLevelTag))
	{
		return FPGXLevelFlowResult::MakeFail(EPGXLevelFlowResultCode::TagNotFound,
			FString::Printf(TEXT("Sub-level '%s' is not loaded"), *SubLevelTag.ToString()));
	}

	if (TWeakObjectPtr<ULevelStreamingDynamic>* Found = LoadedSubLevels.Find(SubLevelTag))
	{
		if (ULevelStreamingDynamic* StreamingLevel = Found->Get())
		{
			StreamingLevel->SetShouldBeLoaded(false);
			StreamingLevel->SetShouldBeVisible(false);
			StreamingLevel->SetIsRequestingUnloadAndRemoval(true);
		}
	}
	LoadedSubLevels.Remove(SubLevelTag);
	OnSubLevelUnloadedDelegate.Broadcast(SubLevelTag);

	if (APGXLevelFlowActor* Actor = CurrentLevelFlowActorRef.Get())
	{
		Actor->OnSubLevelUnloaded(SubLevelTag);
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlow] Sub-level unloaded: %s"), *SubLevelTag.ToString());

	return FPGXLevelFlowResult::MakeSuccess(
		FString::Printf(TEXT("Sub-level '%s' unloaded"), *SubLevelTag.ToString()));
}

bool UPGXLevelFlowSubsystem::IsSubLevelLoaded(FGameplayTag SubLevelTag) const
{
	if (const TWeakObjectPtr<ULevelStreamingDynamic>* Found = LoadedSubLevels.Find(SubLevelTag))
	{
		const ULevelStreamingDynamic* StreamingLevel = Found->Get();
		return IsValid(StreamingLevel) && StreamingLevel->IsLevelLoaded();
	}
	return false;
}

TArray<FGameplayTag> UPGXLevelFlowSubsystem::GetLoadedSubLevels() const
{
	TArray<FGameplayTag> Tags;
	for (const auto& Pair : LoadedSubLevels)
	{
		const ULevelStreamingDynamic* StreamingLevel = Pair.Value.Get();
		if (IsValid(StreamingLevel) && (StreamingLevel->ShouldBeLoaded() || StreamingLevel->IsLevelLoaded()))
		{
			Tags.Add(Pair.Key);
		}
	}
	return Tags;
}

// ============================================================================
// GameFlow Integration
// ============================================================================

namespace
{
	constexpr const TCHAR* PGXLoadingGameFlowSetStateChannelName = TEXT("PGX.Loading.GameFlow.SetState");
	constexpr const TCHAR* PGXLoadingGameFlowRevertChannelName = TEXT("PGX.Loading.GameFlow.Revert");

	FGameplayTag ResolveLoadingGameFlowChannel(const TCHAR* ChannelName)
	{
		return FGameplayTag::RequestGameplayTag(FName(ChannelName), false);
	}
}

void UPGXLevelFlowSubsystem::SetGameFlowLoading()
{
	if (!ActiveConfig || !ActiveConfig->bAutoIntegrateGameFlow) return;
	if (!ActiveConfig->GameFlowLoadingTag.IsValid()) return;

	PublishGameFlowSetState(ActiveConfig->GameFlowLoadingTag);
	bGameFlowLoadingStateApplied = true;
}

void UPGXLevelFlowSubsystem::SetGameFlowOnEnter()
{
	if (!ActiveConfig || !ActiveConfig->bAutoIntegrateGameFlow) return;
	if (!ActiveTransitionEntry.GameFlowTagOnEnter.IsValid()) return;

	PublishGameFlowSetState(ActiveTransitionEntry.GameFlowTagOnEnter);
}

void UPGXLevelFlowSubsystem::RevertGameFlow()
{
	if (!bGameFlowLoadingStateApplied)
	{
		return;
	}
	bGameFlowLoadingStateApplied = false;

	if (!ActiveConfig || !ActiveConfig->bAutoIntegrateGameFlow) return;

	const FGameplayTag RevertChannel = ResolveLoadingGameFlowChannel(PGXLoadingGameFlowRevertChannelName);
	if (!RevertChannel.IsValid())
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("LevelFlow GameFlow revert skipped: channel tag '%s' is unavailable."), PGXLoadingGameFlowRevertChannelName);
		return;
	}

	UPGXMessageSubsystem* MessageSubsystem = UPGXMessageSubsystem::Get(this);
	if (!MessageSubsystem)
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("LevelFlow GameFlow revert skipped: PGXMessageSubsystem unavailable."));
		return;
	}

	FPGXMessage Message;
	Message.MessageTag = RevertChannel;
	Message.Owner = this;
	Message.Timestamp = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	MessageSubsystem->BroadcastMessage<FPGXMessage>(RevertChannel, Message);
}

void UPGXLevelFlowSubsystem::PublishLevelFlowBridgeTransition(FGameplayTag ChannelTag, FGameplayTag TransitionTag, const FString& TargetLevelName, bool bIsStart)
{
	if (!ChannelTag.IsValid())
	{
		return;
	}

	UPGXMessageSubsystem* MessageSubsystem = UPGXMessageSubsystem::Get(this);
	if (!MessageSubsystem)
	{
		return;
	}

	FPGXBridgeLevelTransition Payload;
	Payload.TransitionTag = TransitionTag;
	Payload.TargetLevelName = TargetLevelName;
	Payload.bIsStart = bIsStart;
	Payload.Timestamp = FPlatformTime::Seconds();
	MessageSubsystem->BroadcastMessage<FPGXBridgeLevelTransition>(ChannelTag, Payload);
}

void UPGXLevelFlowSubsystem::PublishGameFlowSetState(FGameplayTag TargetStateTag)
{
	const FGameplayTag SetStateChannel = ResolveLoadingGameFlowChannel(PGXLoadingGameFlowSetStateChannelName);
	if (!SetStateChannel.IsValid())
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("LevelFlow GameFlow set-state skipped: channel tag '%s' is unavailable."), PGXLoadingGameFlowSetStateChannelName);
		return;
	}

	UPGXMessageSubsystem* MessageSubsystem = UPGXMessageSubsystem::Get(this);
	if (!MessageSubsystem)
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("LevelFlow GameFlow set-state skipped: PGXMessageSubsystem unavailable."));
		return;
	}

	FPGXMessage Message;
	Message.MessageTag = TargetStateTag;
	Message.Owner = this;
	Message.Timestamp = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	MessageSubsystem->BroadcastMessage<FPGXMessage>(SetStateChannel, Message);
}

// ============================================================================
// Helpers
// ============================================================================

FString UPGXLevelFlowSubsystem::ResolveLevelPath(const FPGXLevelEntry& Entry) const
{
	// EN: Use explicit LevelPath if set, otherwise derive from LevelReference
	// ES: Usar LevelPath explicito si esta seteado, sino derivar de LevelReference
	if (!Entry.LevelPath.IsEmpty())
	{
		return Entry.LevelPath;
	}

	const FSoftObjectPath AssetPath = Entry.LevelReference.ToSoftObjectPath();
	if (AssetPath.IsValid())
	{
		return AssetPath.GetLongPackageName();
	}

	return FString();
}

const FPGXTransitionTiming& UPGXLevelFlowSubsystem::GetActiveTiming() const
{
	return ActiveTransitionEntry.Timing;
}

void UPGXLevelFlowSubsystem::BroadcastProgressUpdate()
{
	const FGameplayTag& RelevantTag = ActiveTransitionTargetTag.IsValid()
		? ActiveTransitionTargetTag
		: CurrentLevelTag;

	OnTransitionProgress.Broadcast(TransitionProgressValue, RelevantTag);
}

void UPGXLevelFlowSubsystem::RecordTransition(bool bTimedOut, EPGXLevelFlowResultCode Code)
{
	FPGXLevelTransitionRecord Record;
	Record.FromLevelTag = ActiveTransitionFromTag;
	Record.ToLevelTag = ActiveTransitionTargetTag;
	Record.Timestamp = FDateTime::Now();
	Record.LoadDurationSeconds = static_cast<float>(FPlatformTime::Seconds() - TransitionStartTime) - PostLoadElapsed;
	Record.WaitDurationSeconds = PostLoadElapsed;
	Record.ShaderCompilationsOnEntry = ShadersOnEntry;
	Record.bTimedOut = bTimedOut;
	Record.ResultCode = Code;

	TransitionHistory.Add(Record);

	// EN: Trim history to limit
	// ES: Recortar historial al limite
	const int32 MaxDepth = ActiveConfig ? ActiveConfig->MaxHistoryDepth : 50;
	while (TransitionHistory.Num() > MaxDepth)
	{
		TransitionHistory.RemoveAt(0);
	}
}

// ============================================================================
// Console Commands
// ============================================================================

void UPGXLevelFlowSubsystem::ExecuteConsoleCommand(const FString& CommandName, const TArray<FString>& Args, UWorld* World)
{
	if (CommandName == TEXT("pgx.level.cancel"))
	{
		const FPGXLevelFlowResult Result = CancelTransition();
		PGX_LOG_INFO(LogPGXLoading, TEXT("CancelTransition: %s (%s)"),
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAILED"),
			*Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.level.entrypoints"))
	{
		APGXLevelFlowActor* Actor = CurrentLevelFlowActorRef.Get();
		if (!Actor)
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("No LevelFlowActor in current level"));
			return;
		}
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== Entry Points (%s) ==="), *Actor->LevelTag.ToString());
		for (const auto& Pair : Actor->EntryPoints)
		{
			const FVector Loc = Pair.Value.GetLocation();
			PGX_LOG_INFO(LogPGXLoading, TEXT("  '%s' → (%.1f, %.1f, %.1f)"),
				*Pair.Key.ToString(), Loc.X, Loc.Y, Loc.Z);
		}
		return;
	}
	if (CommandName == TEXT("pgx.level.history"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== Transition History (%d entries) ==="), TransitionHistory.Num());
		for (int32 i = 0; i < TransitionHistory.Num(); ++i)
		{
			const FPGXLevelTransitionRecord& R = TransitionHistory[i];
			PGX_LOG_INFO(LogPGXLoading, TEXT("  [%d] %s → %s | Load: %.2fs | Wait: %.2fs | Shaders: %d | Timeout: %s | Result: %d"),
				i,
				R.FromLevelTag.IsValid() ? *R.FromLevelTag.ToString() : TEXT("(none)"),
				R.ToLevelTag.IsValid() ? *R.ToLevelTag.ToString() : TEXT("(none)"),
				R.LoadDurationSeconds,
				R.WaitDurationSeconds,
				R.ShaderCompilationsOnEntry,
				R.bTimedOut ? TEXT("YES") : TEXT("NO"),
				static_cast<int32>(R.ResultCode));
		}
		return;
	}
	if (CommandName == TEXT("pgx.level.load"))
	{
		if (Args.Num() < 1)
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("Usage: pgx.level.load <GameplayTag>"));
			return;
		}
		const FGameplayTag LevelTag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!LevelTag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const FPGXLevelFlowResult Result = RequestLevelTransition(LevelTag, nullptr);
		PGX_LOG_INFO(LogPGXLoading, TEXT("LoadLevel '%s': %s (%s)"),
			*LevelTag.ToString(),
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAILED"),
			*Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.level.profiles"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== Level Profiles (%d) ==="), DiscoveredProfiles.Num());
		for (const UPGXLevelProfile* Profile : DiscoveredProfiles)
		{
			if (!Profile) continue;
			PGX_LOG_INFO(LogPGXLoading, TEXT("  '%s' — %d levels"),
				*Profile->GetName(), Profile->LevelCatalog.Num());
		}
		return;
	}
	if (CommandName == TEXT("pgx.level.resolve"))
	{
		if (Args.Num() < 1)
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("Usage: pgx.level.resolve <GameplayTag>"));
			return;
		}
		const FGameplayTag LevelTag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!LevelTag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		FPGXLevelEntry Entry;
		if (ResolveLevelByTag(LevelTag, Entry))
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("=== Level: %s ==="), *LevelTag.ToString());
			PGX_LOG_INFO(LogPGXLoading, TEXT("  DisplayName: %s"), *Entry.DisplayName.ToString());
			PGX_LOG_INFO(LogPGXLoading, TEXT("  LevelPath: %s"), *ResolveLevelPath(Entry));
			PGX_LOG_INFO(LogPGXLoading, TEXT("  LoadStrategy: %d"), static_cast<int32>(Entry.LoadStrategy));
			PGX_LOG_INFO(LogPGXLoading, TEXT("  TransitionMode: %d"), static_cast<int32>(Entry.TransitionMode));
			PGX_LOG_INFO(LogPGXLoading, TEXT("  Timing: Min=%.2f, Max=%.2f, WaitShader=%s"),
				Entry.Timing.MinTime, Entry.Timing.MaxTime,
				Entry.Timing.bWaitForShaderCompilation ? TEXT("YES") : TEXT("NO"));
			PGX_LOG_INFO(LogPGXLoading, TEXT("  SubLevels: %d"), Entry.SubLevels.Num());
			PGX_LOG_INFO(LogPGXLoading, TEXT("  GameFlowOnEnter: %s"),
				Entry.GameFlowTagOnEnter.IsValid() ? *Entry.GameFlowTagOnEnter.ToString() : TEXT("(none)"));
		}
		else
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("Tag '%s' not found in catalog"), *LevelTag.ToString());
		}
		return;
	}
	if (CommandName == TEXT("pgx.level.status"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== LevelFlow Status ==="));
		PGX_LOG_INFO(LogPGXLoading, TEXT("  State: %d"), static_cast<int32>(CurrentState));
		PGX_LOG_INFO(LogPGXLoading, TEXT("  Current Level: %s"),
			CurrentLevelTag.IsValid() ? *CurrentLevelTag.ToString() : TEXT("(none)"));
		PGX_LOG_INFO(LogPGXLoading, TEXT("  Previous Level: %s"),
			PreviousLevelTag.IsValid() ? *PreviousLevelTag.ToString() : TEXT("(none)"));
		PGX_LOG_INFO(LogPGXLoading, TEXT("  Registered Levels: %d"), MergedLevelCatalog.Num());
		PGX_LOG_INFO(LogPGXLoading, TEXT("  Loaded Sub-Levels: %d"), LoadedSubLevels.Num());
		PGX_LOG_INFO(LogPGXLoading, TEXT("  History Entries: %d"), TransitionHistory.Num());
		PGX_LOG_INFO(LogPGXLoading, TEXT("  Actor: %s"),
			CurrentLevelFlowActorRef.IsValid() ? *CurrentLevelFlowActorRef->GetName() : TEXT("(none)"));
		PGX_LOG_INFO(LogPGXLoading, TEXT("  Shaders Pending: %d"), FShaderPipelineCache::NumPrecompilesRemaining());
		return;
	}
	if (CommandName == TEXT("pgx.level.sublevels"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== Sub-Levels ==="));
		PGX_LOG_INFO(LogPGXLoading, TEXT("  Loaded: %d"), LoadedSubLevels.Num());
		for (const auto& Pair : LoadedSubLevels)
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("    %s [Streaming=%s]"),
				*Pair.Key.ToString(),
				Pair.Value.IsValid() ? TEXT("Valid") : TEXT("Stale"));
		}

		// EN: Show available sub-levels from current level entry
		// ES: Mostrar sub-niveles disponibles de la entrada de nivel actual
		const FPGXLevelEntry* CurrentEntry = MergedLevelCatalog.Find(CurrentLevelTag);
		if (CurrentEntry && CurrentEntry->SubLevels.Num() > 0)
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("  Available in '%s':"),
				CurrentLevelTag.IsValid() ? *CurrentLevelTag.ToString() : TEXT("(none)"));
			for (const FPGXSubLevelEntry& Sub : CurrentEntry->SubLevels)
			{
				const bool bLoaded = LoadedSubLevels.Contains(Sub.SubLevelTag);
				PGX_LOG_INFO(LogPGXLoading, TEXT("    %s [%s] Priority:%d AutoLoad:%s"),
					*Sub.SubLevelTag.ToString(),
					bLoaded ? TEXT("LOADED") : TEXT("UNLOADED"),
					Sub.LoadPriority,
					Sub.bAutoLoadOnEntry ? TEXT("YES") : TEXT("NO"));
			}
		}
		return;
	}
}


// ============================================================================
// Profile Integration
// ============================================================================

void UPGXLevelFlowSubsystem::ApplyProfileConstraints(const FPGXResolvedProfile& Profile)
{
	EnforcedStreamingPool_MB = 0;
	EnforcedMaxLoadedSubLevels = 0;

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const auto& B = PlatformCfg->LevelFlowBudgets;
			EnforcedStreamingPool_MB = FMath::Max(0, B.StreamingPool_MB);
			EnforcedMaxLoadedSubLevels = FMath::Max(0, B.MaxLoadedSubLevels);
		}
	}

	if (EnforcedStreamingPool_MB > 0)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize")))
		{
			if (!bHasSavedOriginalPoolCVar)
			{
				OriginalStreamingPool_MB = CVar->GetInt();
				bHasSavedOriginalPoolCVar = true;
			}
			CVar->Set(EnforcedStreamingPool_MB, ECVF_SetByGameSetting);
			PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlowSubsystem] r.Streaming.PoolSize set to %d MB by platform LevelFlowBudgets"),
				EnforcedStreamingPool_MB);
		}
		else
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("[LevelFlowSubsystem] r.Streaming.PoolSize CVar unavailable — platform budget %d MB not applied"),
				EnforcedStreamingPool_MB);
		}
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlowSubsystem] Profile constraints applied — StreamingPool=%dMB, MaxSubLevels=%d, GlobalStreamPool=%lld, VTex=%d"),
		EnforcedStreamingPool_MB, EnforcedMaxLoadedSubLevels,
		Profile.Budgets.StreamingPool_MB,
		static_cast<int32>(Profile.Features.VirtualTextures.Policy));
}

void UPGXLevelFlowSubsystem::HandleProfileChanged(const FPGXResolvedProfile& /*OldProfile*/, const FPGXResolvedProfile& NewProfile)
{
	ApplyProfileConstraints(NewProfile);
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLoadingSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXLoadingRuntime.h"
#include "PGXLoadingConfig.h"
#include "PGXLoadingSettings.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "Utils/PGXConfigResolution.h"
#include "PGXLoadingProfile.h"
#include "PGXViewportOverlayManager.h"
#include "PGXLoadingWidget.h"
#include "PGXLoadingStrategyBase.h"
#include "PGXLoadingStrategy_Minimal.h"
#include "PGXLoadingStrategy_Image.h"
#include "PGXLoadingStrategy_Slideshow.h"
#include "PGXLoadingStrategy_Material.h"
#include "PGXLoadingStrategy_Video.h"
#include "Base/PGXBaseMessaging.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessage.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Tags/PGXLoadingTags.h"
#include "Trace/PGXTraceHelper.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Curves/CurveFloat.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/DataTable.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXPlatformConfig.h"
#include "PGXLevelFlowSubsystem.h"
#include "PGXLevelFlowTypes.h"

TWeakObjectPtr<UPGXLoadingSubsystem> UPGXLoadingSubsystem::CachedInstance;

// ============================================================================
// Lifecycle
// ============================================================================

bool UPGXLoadingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	if (IsRunningDedicatedServer())
	{
		return false;
	}

	return true;
}

void UPGXLoadingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UPGXMessageSubsystem>();
	Collection.InitializeDependency<UPGXLevelFlowSubsystem>();
	Collection.InitializeDependency<UPGXProfileSubsystem>();

	CachedInstance = this;

	DiscoverConfigs();
	DiscoverProfiles();
	MergeContextMappings();

	OverlayManager = NewObject<UPGXViewportOverlayManager>(this);

	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(
		this, &ThisClass::OnPostLoadMap);

	BindPSOMessageBridge();
	BindLevelFlowSubsystem();
	BindNetworkFailureHandlers();

	if (LoadingConfig)
	{
		const FGameplayTag LoadingSystemTag = FGameplayTag::RequestGameplayTag(FName("PGX.System.Loading"), false);
		if (LoadingSystemTag.IsValid())
		{
			FPGXTraceHelper::RegisterSystemTraceConfig(LoadingSystemTag, LoadingConfig->TraceConfig);
			bRegisteredLoadingTraceConfig = true;
		}
	}

	bInitialized = true;

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (ProfileSS->IsProfileResolved())
		{
			ApplyProfileConstraints(ProfileSS->GetResolvedProfile());
		}
		ProfileSS->OnProfileChangedNative.AddUObject(this, &ThisClass::HandleProfileChanged);
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("PGX Loading Screen initialized: %d profiles, %d contexts, Config=%s"),
		DiscoveredProfiles.Num(), ContextMap.Num(),
		LoadingConfig ? *LoadingConfig->GetName() : TEXT("DEFAULT"));
}

void UPGXLoadingSubsystem::Deinitialize()
{
	if (UPGXProfileSubsystem* Profile = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		Profile->OnProfileChangedNative.RemoveAll(this);
	}

	StopWatchdog();
	StopEvaluationTicker();
	StopFadeAnimation();
	StopPSOTimeout();

	if (InputFlushHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(InputFlushHandle);
		InputFlushHandle.Reset();
	}

	if (IsValid(ActiveStrategy))
	{
		ActiveStrategy->Deactivate();
	}

	RestoreInputState();

	if (IsValid(OverlayManager) && OverlayManager->IsOverlayActive())
	{
		OverlayManager->HideOverlay();
	}

	UnbindPSOMessageBridge();
	UnbindLevelFlowSubsystem();
	UnbindNetworkFailureHandlers();

	if (PostLoadMapHandle.IsValid())
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
		PostLoadMapHandle.Reset();
	}

	if (bRegisteredLoadingTraceConfig)
	{
		const FGameplayTag LoadingSystemTag = FGameplayTag::RequestGameplayTag(FName("PGX.System.Loading"), false);
		if (LoadingSystemTag.IsValid())
		{
			FPGXTraceHelper::UnregisterSystemTraceConfig(LoadingSystemTag);
		}
		bRegisteredLoadingTraceConfig = false;
	}

	if (ActiveLoadHandle.IsValid())
	{
		ActiveLoadHandle->CancelHandle();
		ActiveLoadHandle.Reset();
	}
	if (FadeCurveLoadHandle.IsValid())
	{
		FadeCurveLoadHandle->CancelHandle();
		FadeCurveLoadHandle.Reset();
	}

	CurrentState = EPGXLoadingScreenState::Idle;
	CurrentContextTag = FGameplayTag();
	ActiveStrategy = nullptr;
	ResolvedProfile = nullptr;
	LoadedFadeCurve = nullptr;
	OverlayManager = nullptr;
	LoadingConfig = nullptr;
	DiscoveredProfiles.Empty();
	ContextMap.Empty();
	TableContextMappings.Empty();
	LoadingHistory.Empty();

	if (CachedInstance.Get() == this)
	{
		CachedInstance.Reset();
	}

	bInitialized = false;

	PGX_LOG_INFO(LogPGXLoading, TEXT("PGX Loading Screen deinitialized."));

	Super::Deinitialize();
}

// ============================================================================
// Discovery
// ============================================================================

void UPGXLoadingSubsystem::DiscoverConfigs()
{
	const UPGXLoadingSettings* Settings = GetDefault<UPGXLoadingSettings>();
	if (Settings)
	{
		LoadingConfig = PGX::ResolveSingleConfig<UPGXLoadingConfig>(Settings->ActiveConfig, TEXT("Loading"));
	}
	else
	{
		LoadingConfig = PGX::ResolveSingleConfig<UPGXLoadingConfig>(TSoftObjectPtr<UPGXLoadingConfig>(), TEXT("Loading"));
	}

	if (IsValid(LoadingConfig))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("Discovered LoadingConfig: %s"), *LoadingConfig->GetName());
	}
	else
	{
		PGX_LOG_WARNING(LogPGXLoading, TEXT("No UPGXLoadingConfig found — using defaults."));
	}
}

void UPGXLoadingSubsystem::DiscoverProfiles()
{
	DiscoveredProfiles.Empty();
	TableContextMappings.Empty();

	const UPGXLoadingSettings* Settings = GetDefault<UPGXLoadingSettings>();
	const bool bConfiguredTableAttempted = Settings && !Settings->LoadingProfileTable.IsNull();
#if WITH_DEV_AUTOMATION_TESTS
	bProfileTableFallbackUsedForTesting = false;
#endif
	if (bConfiguredTableAttempted)
	{
		if (UDataTable* Table = Settings->LoadingProfileTable.LoadSynchronous())
		{
			const UScriptStruct* RowStruct = Table->GetRowStruct();
			if (!RowStruct || !RowStruct->IsChildOf(FPGXLoadingProfileRow::StaticStruct()))
			{
				PGX_LOG_WARNING(LogPGXLoading, TEXT("LoadingProfileTable '%s' has incompatible RowStruct — falling back to AssetRegistry."),
					*Table->GetName());
			}
			else
			{
				TArray<FName> RowNames = Table->GetRowNames();
				RowNames.Sort(FNameLexicalLess());
				TSet<UPGXLoadingProfile*> UniqueProfiles;
				for (const FName RowName : RowNames)
				{
					const FPGXLoadingProfileRow* Row = Table->FindRow<FPGXLoadingProfileRow>(RowName, TEXT("LoadingProfileDiscovery"), false);
					UPGXLoadingProfile* Profile = Row && !Row->ProfileRef.IsNull() ? Row->ProfileRef.LoadSynchronous() : nullptr;
					if (!IsValid(Profile))
					{
						PGX_LOG_WARNING(LogPGXLoading, TEXT("LoadingProfileTable row '%s' is null or invalid — skipped."), *RowName.ToString());
						continue;
					}
					if (Row->ContextTag.IsValid())
					{
						TableContextMappings.Add(Row->ContextTag, TSoftObjectPtr<UPGXLoadingProfile>(Profile));
					}
					if (UniqueProfiles.Contains(Profile))
					{
						PGX_LOG_WARNING(LogPGXLoading, TEXT("LoadingProfileTable row '%s' duplicates profile '%s' — skipped."), *RowName.ToString(), *Profile->GetName());
						continue;
					}
					UniqueProfiles.Add(Profile);
					DiscoveredProfiles.Add(Profile);
				}
				if (!DiscoveredProfiles.IsEmpty())
				{
					PGX_LOG_INFO(LogPGXLoading, TEXT("Resolved %d unique loading profiles from LoadingProfileTable."), DiscoveredProfiles.Num());
					return;
				}
				PGX_LOG_WARNING(LogPGXLoading, TEXT("LoadingProfileTable is empty or has no valid rows — falling back to AssetRegistry."));
			}
		}
		else
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("LoadingProfileTable failed to load — falling back to AssetRegistry."));
		}
	}

#if WITH_DEV_AUTOMATION_TESTS
	bProfileTableFallbackUsedForTesting = bConfiguredTableAttempted;
#endif

	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();

	TArray<FAssetData> ProfileAssets;
	Registry.GetAssetsByClass(UPGXLoadingProfile::StaticClass()->GetClassPathName(), ProfileAssets, true);

	for (const FAssetData& AssetData : ProfileAssets)
	{
		if (UPGXLoadingProfile* Profile = Cast<UPGXLoadingProfile>(AssetData.GetAsset()))
		{
			DiscoveredProfiles.Add(Profile);
			PGX_LOG_INFO(LogPGXLoading, TEXT("Discovered LoadingProfile: %s (%d context tags)"),
				*Profile->GetName(), Profile->ContextTags.Num());
		}
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("Profile discovery complete: %d profiles found."), DiscoveredProfiles.Num());
}

void UPGXLoadingSubsystem::MergeContextMappings()
{
	ContextMap.Empty();

	for (UPGXLoadingProfile* Profile : DiscoveredProfiles)
	{
		if (!IsValid(Profile)) continue;

		for (const FGameplayTag& CtxTag : Profile->ContextTags)
		{
			if (!CtxTag.IsValid())
			{
				PGX_LOG_WARNING(LogPGXLoading, TEXT("Profile '%s' has an invalid context tag — skipped."),
					*Profile->GetName());
				continue;
			}

			if (ContextMap.Contains(CtxTag))
			{
				PGX_LOG_WARNING(LogPGXLoading,
					TEXT("Duplicate context tag '%s' — profile '%s' overrides previous mapping."),
					*CtxTag.ToString(), *Profile->GetName());
			}

			ContextMap.Add(CtxTag, TSoftObjectPtr<UPGXLoadingProfile>(Profile));
		}
	}

	// EN: Explicit DataTable ContextTag mappings take deterministic precedence
	// ES: Mapeos explicitos ContextTag de DataTable tienen prioridad deterministica
	for (const auto& Pair : TableContextMappings)
	{
		if (Pair.Key.IsValid() && !Pair.Value.IsNull())
		{
			ContextMap.Add(Pair.Key, Pair.Value);
		}
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("Context map built: %d unique context tags from %d profiles."),
		ContextMap.Num(), DiscoveredProfiles.Num());
}

// ============================================================================
// State Machine
// ============================================================================

bool UPGXLoadingSubsystem::CanTransitionTo(EPGXLoadingScreenState NewState) const
{
	switch (CurrentState)
	{
	case EPGXLoadingScreenState::Idle:
		return NewState == EPGXLoadingScreenState::Preparing;

	case EPGXLoadingScreenState::Preparing:
		return NewState == EPGXLoadingScreenState::FadingIn
			|| NewState == EPGXLoadingScreenState::Idle; // timeout/fail

	case EPGXLoadingScreenState::FadingIn:
		return NewState == EPGXLoadingScreenState::Active
			|| NewState == EPGXLoadingScreenState::FadingOut; // ForceClose

	case EPGXLoadingScreenState::Active:
		return NewState == EPGXLoadingScreenState::WaitingClose
			|| NewState == EPGXLoadingScreenState::FadingOut; // ForceClose

	case EPGXLoadingScreenState::WaitingClose:
		return NewState == EPGXLoadingScreenState::FadingOut;

	case EPGXLoadingScreenState::FadingOut:
		return NewState == EPGXLoadingScreenState::Idle;

	default:
		return false;
	}
}

void UPGXLoadingSubsystem::SetState(EPGXLoadingScreenState NewState)
{
	if (CurrentState == NewState) return;

	if (!CanTransitionTo(NewState))
	{
		PGX_LOG_ERROR(LogPGXLoading, TEXT("Invalid state transition: %s → %s"),
			*GetStateName(CurrentState), *GetStateName(NewState));
		ensureMsgf(false, TEXT("PGXLoading: Invalid state transition %s → %s"),
			*GetStateName(CurrentState), *GetStateName(NewState));
		return;
	}

	EPGXLoadingScreenState OldState = CurrentState;
	CurrentState = NewState;
	StateEntryTime = FPlatformTime::Seconds();

	PGX_LOG_INFO(LogPGXLoading, TEXT("State: %s → %s (context=%s)"),
		*GetStateName(OldState), *GetStateName(NewState),
		*CurrentContextTag.ToString());

	// EN: Fire delegates / ES: Disparar delegados
	OnLoadingStateChanged.Broadcast(NewState, OldState);
	OnLoadingStateChangedNative.Broadcast(NewState, OldState);
}

FString UPGXLoadingSubsystem::GetStateName(EPGXLoadingScreenState State) const
{
	switch (State)
	{
	case EPGXLoadingScreenState::Idle:         return TEXT("Idle");
	case EPGXLoadingScreenState::Preparing:    return TEXT("Preparing");
	case EPGXLoadingScreenState::FadingIn:     return TEXT("FadingIn");
	case EPGXLoadingScreenState::Active:       return TEXT("Active");
	case EPGXLoadingScreenState::WaitingClose: return TEXT("WaitingClose");
	case EPGXLoadingScreenState::FadingOut:    return TEXT("FadingOut");
	default:                                   return TEXT("Unknown");
	}
}

// ============================================================================
// Public API
// ============================================================================

FPGXLoadingResult UPGXLoadingSubsystem::RequestLoading(FGameplayTag ContextTag)
{
	if (!bInitialized)
	{
		return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::AssetLoadFailed,
			TEXT("Subsystem not initialized"));
	}

	// EN: Handle reentry policy / ES: Manejar politica de reentrada
	if (CurrentState != EPGXLoadingScreenState::Idle)
	{
		EPGXLoadingReentryPolicy Policy = LoadingConfig
			? LoadingConfig->ReentryPolicy
			: EPGXLoadingReentryPolicy::Restart;

		switch (Policy)
		{
		case EPGXLoadingReentryPolicy::Ignore:
			return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::AlreadyActive,
				TEXT("Loading screen already active (policy=Ignore)"));

		case EPGXLoadingReentryPolicy::Restart:
			PGX_LOG_INFO(LogPGXLoading, TEXT("Reentry: Cancelling current loading to restart with %s"),
				*ContextTag.ToString());
			StopWatchdog();
			StopEvaluationTicker();
			StopFadeAnimation();
			StopPSOTimeout();
			if (FadeCurveLoadHandle.IsValid())
			{
				FadeCurveLoadHandle->CancelHandle();
				FadeCurveLoadHandle.Reset();
			}
			if (IsValid(ActiveStrategy)) { ActiveStrategy->Deactivate(); }
			if (IsValid(OverlayManager) && OverlayManager->IsOverlayActive())
			{
				OverlayManager->HideOverlay();
			}
			RestoreInputState();
			RecordHistory(EPGXLoadingResultCode::Cancelled);
			ActiveStrategy = nullptr;
			LoadedFadeCurve = nullptr;
			bActivatedByLevelFlow = false;
			bShouldWaitPSOForCurrentLoad = false;
			bPSOWaitedThisLoad = false;
			bUserSkipped = false;
			ActiveStartTime = 0.0;
			WaitingStartTime = 0.0;
			FadeStartTime = 0.0;
			CurrentState = EPGXLoadingScreenState::Idle;
			break;

		case EPGXLoadingReentryPolicy::Queue:
		{
			// EN: Queue reentry is not implemented. Return a typed Unsupported result so
			//     callers can distinguish this capability from an AlreadyActive conflict.
			// ES: La reentrada Queue no esta implementada. Retornar Unsupported permite
			//     distinguir esta capacidad de un conflicto AlreadyActive.
			const FString QueueUnsupportedReason = TEXT(
				"Reentry policy 'Queue' is not yet implemented. "
				"Use Ignore or Restart for now.");
			PGX_LOG_WARNING(LogPGXLoading, TEXT("[LoadingSubsystem] %s"),
				*QueueUnsupportedReason);
			return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::Unsupported,
				QueueUnsupportedReason);
		}
		}
	}

	// EN: Validate context tag / ES: Validar tag de contexto
	if (!ContextTag.IsValid())
	{
		ContextTag = TAG_PGX_Loading_Context_Default;
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("RequestLoading: %s"), *ContextTag.ToString());

	// EN: Begin pipeline / ES: Iniciar pipeline
	BeginPreparing(ContextTag);

	return FPGXLoadingResult::MakeSuccess(
		FString::Printf(TEXT("Loading requested: %s"), *ContextTag.ToString()));
}

FPGXLoadingResult UPGXLoadingSubsystem::ForceClose()
{
	if (CurrentState == EPGXLoadingScreenState::Idle)
	{
		return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::ForceClosed,
			TEXT("No loading screen active"));
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("ForceClose from state: %s"), *GetStateName(CurrentState));

	// EN: Check FadingOut BEFORE stopping tickers so an active fade-out is never stranded
	// ES: Verificar FadingOut ANTES de detener tickers para no dejar fade-out atascado
	if (CurrentState == EPGXLoadingScreenState::FadingOut)
	{
		return FPGXLoadingResult::MakeSuccess(TEXT("Already fading out"));
	}

	StopWatchdog();
	StopEvaluationTicker();
	StopFadeAnimation();
	StopPSOTimeout();

	if (CanTransitionTo(EPGXLoadingScreenState::FadingOut))
	{
		BeginFadeOut();
	}
	else
	{
		FailLoading(EPGXLoadingResultCode::ForceClosed, TEXT("ForceClose from ") + GetStateName(CurrentState));
	}

	return FPGXLoadingResult::MakeSuccess(TEXT("Force close initiated"));
}

FPGXLoadingResult UPGXLoadingSubsystem::RequestSkip()
{
	if (CurrentState != EPGXLoadingScreenState::Active &&
		CurrentState != EPGXLoadingScreenState::WaitingClose)
	{
		return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::ForceClosed,
			TEXT("Skip only available in Active/WaitingClose states"));
	}

	if (ResolvedProfile && !ResolvedProfile->bAllowSkip)
	{
		return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::AlreadyActive,
			TEXT("Skip not allowed by active profile"));
	}

	if (!bMinTimeElapsed || !bPSOReady)
	{
		PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Skip conditions not met: MinTime=%d, PSO=%d"),
			bMinTimeElapsed, bPSOReady);
		return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::AlreadyActive,
			TEXT("Skip conditions not met (MinTime or PSO pending)"));
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("Skip accepted — beginning fade out."));
	bUserSkipped = true;
	BeginFadeOut();

	return FPGXLoadingResult::MakeSuccess(TEXT("Skip accepted"));
}

FPGXLoadingResult UPGXLoadingSubsystem::NotifyLoadingComplete()
{
	if (CurrentState == EPGXLoadingScreenState::Idle)
	{
		return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::AssetLoadFailed,
			TEXT("No loading screen active"));
	}

	if (AcceptCompletionSignal())
	{
		return FPGXLoadingResult::MakeSuccess(TEXT("Loading completion accepted"));
	}

	return FPGXLoadingResult::MakeFail(EPGXLoadingResultCode::AlreadyActive,
		TEXT("Completion already signaled or state not accepting completion"));
}

float UPGXLoadingSubsystem::GetElapsedTime() const
{
	if (CurrentState == EPGXLoadingScreenState::Idle)
	{
		return 0.0f;
	}
	return static_cast<float>(FPlatformTime::Seconds() - LoadingStartTime);
}

bool UPGXLoadingSubsystem::IsProfileValid(FGameplayTag ContextTag) const
{
	if (const TSoftObjectPtr<UPGXLoadingProfile>* Found = ContextMap.Find(ContextTag))
	{
		return !Found->IsNull();
	}
	return false;
}

TArray<FGameplayTag> UPGXLoadingSubsystem::GetRegisteredContextTags() const
{
	TArray<FGameplayTag> Tags;
	ContextMap.GetKeys(Tags);
	return Tags;
}

// ============================================================================
// Strategy
// ============================================================================

UPGXLoadingStrategyBase* UPGXLoadingSubsystem::CreateStrategyForType(EPGXLoadingVisualType VisualType)
{
	UClass* StrategyClass = nullptr;

	switch (VisualType)
	{
	case EPGXLoadingVisualType::Minimal:
		StrategyClass = UPGXLoadingStrategy_Minimal::StaticClass();
		break;
	case EPGXLoadingVisualType::StaticImage:
		StrategyClass = UPGXLoadingStrategy_Image::StaticClass();
		break;
	case EPGXLoadingVisualType::Slideshow:
		StrategyClass = UPGXLoadingStrategy_Slideshow::StaticClass();
		break;
	case EPGXLoadingVisualType::MaterialAnimated:
		StrategyClass = UPGXLoadingStrategy_Material::StaticClass();
		break;
	case EPGXLoadingVisualType::Video:
		StrategyClass = UPGXLoadingStrategy_Video::StaticClass();
		break;
	case EPGXLoadingVisualType::Custom:
		if (ResolvedProfile && ResolvedProfile->CustomStrategyClass)
		{
			StrategyClass = ResolvedProfile->CustomStrategyClass;
		}
		else
		{
			PGX_LOG_WARNING(LogPGXLoading, TEXT("Custom VisualType but no CustomStrategyClass — falling back to Minimal."));
			StrategyClass = UPGXLoadingStrategy_Minimal::StaticClass();
		}
		break;
	default:
		StrategyClass = UPGXLoadingStrategy_Minimal::StaticClass();
		break;
	}

	if (StrategyClass)
	{
		UPGXLoadingStrategyBase* Strategy = NewObject<UPGXLoadingStrategyBase>(this, StrategyClass);
		PGX_LOG_INFO(LogPGXLoading, TEXT("Strategy created: %s"), *StrategyClass->GetName());
		return Strategy;
	}

	return nullptr;
}

void UPGXLoadingSubsystem::CheckStrategyReady()
{
	// EN: Called from evaluation ticker while in Preparing state
	//     If strategy becomes ready, proceed to FadeIn
	// ES: Llamado desde ticker de evaluacion mientras esta en Preparing
	//     Si la estrategia esta lista, proceder a FadeIn
	if (CurrentState != EPGXLoadingScreenState::Preparing) return;

	if (ActiveStrategy && ActiveStrategy->IsReady())
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("Strategy ready — proceeding to FadeIn."));
		BeginFadeIn();
	}
}

// ============================================================================
// Pipeline
// ============================================================================

void UPGXLoadingSubsystem::BeginPreparing(FGameplayTag ContextTag)
{
	if (InputFlushHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(InputFlushHandle);
		InputFlushHandle.Reset();
	}
	if (FadeCurveLoadHandle.IsValid())
	{
		FadeCurveLoadHandle->CancelHandle();
		FadeCurveLoadHandle.Reset();
	}

	CurrentContextTag = ContextTag;
	LoadingStartTime = FPlatformTime::Seconds();
	PreparingStartTime = LoadingStartTime;
	ActiveStartTime = 0.0;
	WaitingStartTime = 0.0;
	FadeStartTime = 0.0;
	bUserSkipped = false;
	bPSOWaitedThisLoad = false;
	ActiveVisualType = EPGXLoadingVisualType::Minimal;

	ResolvedProfile = nullptr;
	if (const TSoftObjectPtr<UPGXLoadingProfile>* Found = ContextMap.Find(ContextTag))
	{
		ResolvedProfile = Found->Get();
	}

	if (ResolvedProfile)
	{
		ActiveVisualType = ResolvedProfile->DefaultVisualType;
		PGX_LOG_INFO(LogPGXLoading, TEXT("Profile resolved: '%s' (VisualType=%d, MinTime=%.1fs, AllowSkip=%d)"),
			*ResolvedProfile->GetName(),
			static_cast<int32>(ResolvedProfile->DefaultVisualType),
			ResolvedProfile->MinDisplayTime,
			ResolvedProfile->bAllowSkip);
	}
	else
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("No profile for context '%s' — using Minimal fallback."),
			*ContextTag.ToString());
	}

	bMinTimeElapsed = false;
	bPostLoadFramesElapsed = false;
	bPostLoadMapReceived = false;
	PostLoadFrameCount = 0;
	PSOProgressValue = 0.0f;
	bPSOBound = false;
	bPSOBridgeWarmUpActive = false;

	bShouldWaitPSOForCurrentLoad = ResolvedProfile
		? ResolvedProfile->bWaitForPSO
		: (LoadingConfig ? LoadingConfig->bWaitForPSOByDefault : true);

	bPSOReady = true;
	PSOProgressValue = 1.0f;

	CurrentProgress = FPGXLoadingProgress();
	CurrentProgress.StatusMessage = FText::FromString(TEXT("Loading..."));

	SetState(EPGXLoadingScreenState::Preparing);

	// EN: Query PSO state AFTER entering Preparing so queued message-bus responses can re-arm bPSOReady=false
	// ES: Consultar estado PSO DESPUES de entrar a Preparing para re-armar bPSOReady=false ante respuestas diferidas
	RequestPSOBridgeState();

	if (bShouldWaitPSOForCurrentLoad && bPSOBound && bPSOBridgeWarmUpActive)
	{
		bPSOReady = false;
		bPSOWaitedThisLoad = true;
		PSOProgressValue = 0.0f;
		StartPSOTimeout();
		PGX_LOG_INFO(LogPGXLoading, TEXT("PSO message bridge wait enabled — loading will wait for warm-up completion."));
	}

	CaptureInputState();
	BlockInput();

	float Timeout = LoadingConfig ? LoadingConfig->PreparingTimeout : 5.0f;
	StartWatchdog(Timeout);

	OnLoadingStarted.Broadcast(ContextTag);
	OnLoadingStartedNative.Broadcast(ContextTag);

	if (CurrentState != EPGXLoadingScreenState::Preparing)
	{
		return;
	}

	ActiveStrategy = CreateStrategyForType(ActiveVisualType);
	if (ActiveStrategy)
	{
		ActiveStrategy->InitializeStrategy(ResolvedProfile);

		if (ActiveStrategy->IsReady())
		{
			BeginFadeIn();
		}
		else
		{
			StartEvaluationTicker();
		}
	}
	else
	{
		BeginFadeIn();
	}
}

void UPGXLoadingSubsystem::BeginFadeIn()
{
	StopWatchdog();

	SetState(EPGXLoadingScreenState::FadingIn);
	FadeStartTime = FPlatformTime::Seconds();

	// EN: Determine widget class from profile (if any) / ES: Determinar clase de widget del perfil
	TSubclassOf<UUserWidget> WidgetClass = nullptr;
	if (ResolvedProfile && ResolvedProfile->WidgetClassOverride)
	{
		WidgetClass = ResolvedProfile->WidgetClassOverride;
	}

	// EN: Show overlay starting at opacity 0 / ES: Mostrar overlay comenzando en opacidad 0
	int32 ZOrder = LoadingConfig ? LoadingConfig->OverlayZOrder : 1000;
	if (OverlayManager && !OverlayManager->IsOverlayActive())
	{
		OverlayManager->ShowOverlay(ZOrder, WidgetClass);
		OverlayManager->SetOverlayOpacity(0.0f);
	}

	// EN: Notify widget that fade in is starting / ES: Notificar al widget que inicia fade in
	if (OverlayManager)
	{
		UPGXLoadingWidget* LoadingWidget = Cast<UPGXLoadingWidget>(OverlayManager->GetActiveWidget());
		if (LoadingWidget)
		{
			FPGXFadeConfig FadeConf = ResolveFadeConfig();
			LoadingWidget->OnFadeInStarted(FadeConf.FadeInDuration);
		}
	}

	// EN: Start animated fade (0 → 1) / ES: Iniciar fade animado (0 → 1)
	StartFadeAnimation(/*bFadeIn=*/ true);
}

void UPGXLoadingSubsystem::ActivateOverlay()
{
	SetState(EPGXLoadingScreenState::Active);
	ActiveStartTime = FPlatformTime::Seconds();

	// EN: Ensure full opacity during Active / ES: Asegurar opacidad total en Active
	if (OverlayManager)
	{
		OverlayManager->SetOverlayOpacity(1.0f);
	}

	// EN: Activate strategy on the overlay widget / ES: Activar estrategia en el widget del overlay
	if (ActiveStrategy && OverlayManager)
	{
		UPGXLoadingWidget* LoadingWidget = Cast<UPGXLoadingWidget>(OverlayManager->GetActiveWidget());
		if (LoadingWidget)
		{
			ActiveStrategy->Activate(LoadingWidget);

			// EN: Notify widget of activation / ES: Notificar widget de activacion
			LoadingWidget->OnLoadingActivated(CurrentContextTag, ActiveVisualType);

			TWeakObjectPtr<ThisClass> WeakThis(this);
			LoadingWidget->BindSkipButton(FSimpleDelegate::CreateLambda([WeakThis]()
			{
				if (ThisClass* StrongThis = WeakThis.Get())
				{
					StrongThis->RequestSkip();
				}
			}));

			EPGXLoadingClosePolicy Policy = ResolvedProfile
				? ResolvedProfile->ClosePolicyOverride
				: (LoadingConfig ? LoadingConfig->DefaultClosePolicy : EPGXLoadingClosePolicy::Automatic);

			bool bShowContinue = (Policy == EPGXLoadingClosePolicy::ManualOnly);
			LoadingWidget->SetContinueButtonVisible(bShowContinue);
			if (bShowContinue)
			{
				LoadingWidget->BindContinueButton(FSimpleDelegate::CreateLambda([WeakThis]()
				{
					if (ThisClass* StrongThis = WeakThis.Get())
					{
						StrongThis->ForceClose();
					}
				}));
			}
		}
		else
		{
			// EN: Widget is not UPGXLoadingWidget — strategy still activates with nullptr
			// ES: Widget no es UPGXLoadingWidget — estrategia se activa con nullptr
			ActiveStrategy->Activate(nullptr);
		}
	}

	// EN: Start evaluation ticker to check close conditions
	// ES: Iniciar ticker de evaluacion para verificar condiciones de cierre
	StartEvaluationTicker();
}

void UPGXLoadingSubsystem::BeginWaitingClose()
{
	SetState(EPGXLoadingScreenState::WaitingClose);
	WaitingStartTime = FPlatformTime::Seconds();

	if (OverlayManager)
	{
		OverlayManager->SetOverlayOpacity(1.0f);
	}

	const EPGXLoadingClosePolicy Policy = ResolvedProfile
		? ResolvedProfile->ClosePolicyOverride
		: (LoadingConfig ? LoadingConfig->DefaultClosePolicy : EPGXLoadingClosePolicy::Automatic);

	if (Policy != EPGXLoadingClosePolicy::ManualOnly)
	{
		const float Timeout = LoadingConfig ? LoadingConfig->WaitingCloseTimeout : 20.0f;
		StartWatchdog(Timeout);
	}
}

void UPGXLoadingSubsystem::EvaluateCloseConditions()
{
	if (CurrentState != EPGXLoadingScreenState::Active &&
		CurrentState != EPGXLoadingScreenState::WaitingClose)
	{
		return;
	}

	// EN: Check MinDisplayTime — profile override takes priority over config default,
	//     and the platform-profile EnforcedMinLoadingScreenDuration acts as a FLOOR
	//     so platforms requiring a longer guaranteed display (consoles, certification
	//     requirements) cannot have their floor undercut by Profile / LoadingConfig
	//     overrides according to the active platform profile.
	// ES: Verificar MinDisplayTime — override del perfil tiene prioridad sobre el
	//     default de config, y el EnforcedMinLoadingScreenDuration platform-profile
	//     actua como FLOOR para que plataformas con display garantizado mas largo
	//     (consolas, certificacion) no vean su floor undercut por overrides de
	//     Profile / LoadingConfig.
	float MinTime = ResolvedProfile
		? ResolvedProfile->MinDisplayTime
		: (LoadingConfig ? LoadingConfig->DefaultMinDisplayTime : 1.0f);
	MinTime = FMath::Max(MinTime, EnforcedMinLoadingScreenDuration);
	double Elapsed = FPlatformTime::Seconds() - LoadingStartTime;
	bMinTimeElapsed = (Elapsed >= MinTime);

	// EN: Check PostLoad frames / ES: Verificar frames PostLoad
	if (bPostLoadMapReceived)
	{
		PostLoadFrameCount++;
		int32 RequiredFrames = LoadingConfig ? LoadingConfig->PostLoadFrameDelay : 2;
		bPostLoadFramesElapsed = (PostLoadFrameCount >= RequiredFrames);
	}

	// EN: Update progress with combined formula / ES: Actualizar progreso con formula combinada
	CurrentProgress.ElapsedTime = static_cast<float>(Elapsed);
	CurrentProgress.AssetProgress = 1.0f; // EN: Strategies report their own asset progress

	// EN: Combined progress: (1 - PSOWeight) * AssetProgress + PSOWeight * PSOProgress
	// ES: Progreso combinado: (1 - PesoPSO) * ProgresoAsset + PesoPSO * ProgresoPSO
	float PSOWeight = (LoadingConfig && !bPSOReady) ? LoadingConfig->PSOProgressWeight : 0.0f;
	CurrentProgress.TotalProgress = (1.0f - PSOWeight) * CurrentProgress.AssetProgress
		+ PSOWeight * PSOProgressValue;

	// EN: Forward progress to strategy / ES: Reenviar progreso a estrategia
	if (ActiveStrategy)
	{
		ActiveStrategy->OnProgressUpdated(CurrentProgress);
	}

	// EN: Broadcast progress delegates / ES: Emitir delegados de progreso
	OnLoadingProgressUpdated.Broadcast(CurrentProgress.TotalProgress, CurrentProgress.StatusMessage);
	OnLoadingProgressNative.Broadcast(CurrentProgress.TotalProgress, CurrentProgress.StatusMessage);

	// EN: Transition to WaitingClose if in Active and PostLoadMap received
	// ES: Transicion a WaitingClose si esta en Active y se recibio PostLoadMap
	if (CurrentState == EPGXLoadingScreenState::Active && bPostLoadMapReceived)
	{
		BeginWaitingClose();
		return;
	}

	// EN: Check all close conditions / ES: Verificar todas las condiciones de cierre
	if (CurrentState == EPGXLoadingScreenState::WaitingClose)
	{
		// EN: Profile override takes priority for close policy / ES: Override del perfil tiene prioridad
		EPGXLoadingClosePolicy Policy = ResolvedProfile
			? ResolvedProfile->ClosePolicyOverride
			: (LoadingConfig ? LoadingConfig->DefaultClosePolicy : EPGXLoadingClosePolicy::Automatic);

		if (Policy == EPGXLoadingClosePolicy::ManualOnly)
		{
			return; // EN: Only ForceClose can close / ES: Solo ForceClose puede cerrar
		}

		if (bMinTimeElapsed && bPSOReady && bPostLoadFramesElapsed)
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("All close conditions met — beginning fade out."));
			BeginFadeOut();
		}
	}
}

void UPGXLoadingSubsystem::BeginFadeOut()
{
	StopWatchdog();
	StopEvaluationTicker();
	StopPSOTimeout();

	SetState(EPGXLoadingScreenState::FadingOut);
	FadeStartTime = FPlatformTime::Seconds();

	// EN: Deactivate strategy before fading out (resources released during fade)
	// ES: Desactivar estrategia antes de fade out (recursos liberados durante fade)
	if (ActiveStrategy)
	{
		ActiveStrategy->Deactivate();
	}

	// EN: Notify widget that fade out is starting / ES: Notificar al widget que inicia fade out
	if (OverlayManager)
	{
		UPGXLoadingWidget* LoadingWidget = Cast<UPGXLoadingWidget>(OverlayManager->GetActiveWidget());
		if (LoadingWidget)
		{
			FPGXFadeConfig FadeConf = ResolveFadeConfig();
			LoadingWidget->OnFadeOutStarted(FadeConf.FadeOutDuration);
		}
	}

	// EN: Start animated fade (1 → 0) / ES: Iniciar fade animado (1 → 0)
	StartFadeAnimation(/*bFadeIn=*/ false);
}

void UPGXLoadingSubsystem::CompleteLoading()
{
	if (IsValid(OverlayManager))
	{
		UPGXLoadingWidget* LoadingWidget = Cast<UPGXLoadingWidget>(OverlayManager->GetActiveWidget());
		if (IsValid(LoadingWidget))
		{
			LoadingWidget->OnLoadingDeactivated();
		}
		if (OverlayManager->IsOverlayActive())
		{
			OverlayManager->HideOverlay();
		}
	}

	if (FadeCurveLoadHandle.IsValid())
	{
		FadeCurveLoadHandle->CancelHandle();
		FadeCurveLoadHandle.Reset();
	}

	RecordHistory(EPGXLoadingResultCode::Success);
	FPGXLoadingRecord CompletedRecord;
	if (!LoadingHistory.IsEmpty())
	{
		CompletedRecord = LoadingHistory.Last();
	}

	// EN: Clean state BEFORE broadcasting completion so reentrant RequestLoading sees Idle
	// ES: Limpiar estado ANTES de emitir completitud para que reentradas encuentren Idle
	CurrentContextTag = FGameplayTag();
	ActiveStrategy = nullptr;
	ResolvedProfile = nullptr;
	ActiveVisualType = EPGXLoadingVisualType::Minimal;
	LoadedFadeCurve = nullptr;
	bActivatedByLevelFlow = false;
	bShouldWaitPSOForCurrentLoad = false;
	bPSOWaitedThisLoad = false;
	bUserSkipped = false;
	ActiveStartTime = 0.0;
	WaitingStartTime = 0.0;
	FadeStartTime = 0.0;

	SetState(EPGXLoadingScreenState::Idle);
	ScheduleDeferredInputRestore();

	if (CompletedRecord.ContextTag.IsValid() || LoadingHistory.Num() > 0)
	{
		OnLoadingCompleted.Broadcast(CompletedRecord);
		OnLoadingCompletedNative.Broadcast(CompletedRecord);
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("Loading completed successfully."));
}

void UPGXLoadingSubsystem::FailLoading(EPGXLoadingResultCode Code, const FString& Reason)
{
	PGX_LOG_WARNING(LogPGXLoading, TEXT("Loading failed: %s (Code=%d)"), *Reason, static_cast<int32>(Code));

	StopWatchdog();
	StopEvaluationTicker();
	StopFadeAnimation();
	StopPSOTimeout();

	if (FadeCurveLoadHandle.IsValid())
	{
		FadeCurveLoadHandle->CancelHandle();
		FadeCurveLoadHandle.Reset();
	}

	if (IsValid(ActiveStrategy))
	{
		ActiveStrategy->Deactivate();
	}

	if (IsValid(OverlayManager) && OverlayManager->IsOverlayActive())
	{
		OverlayManager->HideOverlay();
	}

	RecordHistory(Code);

	const EPGXLoadingScreenState OldState = CurrentState;
	CurrentState = EPGXLoadingScreenState::Idle;
	StateEntryTime = FPlatformTime::Seconds();

	CurrentContextTag = FGameplayTag();
	ActiveStrategy = nullptr;
	ResolvedProfile = nullptr;
	ActiveVisualType = EPGXLoadingVisualType::Minimal;
	LoadedFadeCurve = nullptr;
	bActivatedByLevelFlow = false;
	bShouldWaitPSOForCurrentLoad = false;
	bPSOWaitedThisLoad = false;
	bUserSkipped = false;
	ActiveStartTime = 0.0;
	WaitingStartTime = 0.0;
	FadeStartTime = 0.0;

	ScheduleDeferredInputRestore();

	OnLoadingStateChanged.Broadcast(EPGXLoadingScreenState::Idle, OldState);
	OnLoadingStateChangedNative.Broadcast(EPGXLoadingScreenState::Idle, OldState);
	OnLoadingFailed.Broadcast(Code, Reason);
}

void UPGXLoadingSubsystem::RecordHistory(EPGXLoadingResultCode Code)
{
	double Now = FPlatformTime::Seconds();

	FPGXLoadingRecord Record;
	Record.ContextTag = CurrentContextTag;
	Record.VisualType = ActiveVisualType;
	Record.Timestamp = FDateTime::Now();
	Record.TotalDuration = FMath::Max(0.0f, static_cast<float>(Now - LoadingStartTime));
	Record.PreparingDuration = FMath::Max(0.0f, static_cast<float>(
		(ActiveStartTime > 0.0 ? ActiveStartTime : Now) - PreparingStartTime));
	Record.ActiveDuration = FMath::Max(0.0f, static_cast<float>(
		(WaitingStartTime > 0.0 ? WaitingStartTime : Now) -
		(ActiveStartTime > 0.0 ? ActiveStartTime : Now)));
	Record.WaitingDuration = FMath::Max(0.0f, static_cast<float>(
		(FadeStartTime > 0.0 ? FadeStartTime : Now) -
		(WaitingStartTime > 0.0 ? WaitingStartTime : Now)));
	Record.FadeDuration = FMath::Max(0.0f, static_cast<float>(Now - (FadeStartTime > 0.0 ? FadeStartTime : Now)));
	Record.ResultCode = Code;
	Record.bPSOWaited = bPSOWaitedThisLoad;
	Record.bTimedOut = (Code == EPGXLoadingResultCode::TimedOut);
	Record.bUserSkipped = bUserSkipped;

	LoadingHistory.Add(Record);

	int32 MaxDepth = LoadingConfig ? LoadingConfig->MaxHistoryDepth : 50;
	while (LoadingHistory.Num() > MaxDepth)
	{
		LoadingHistory.RemoveAt(0);
	}
}

// ============================================================================
// Integration Binding
// ============================================================================

void UPGXLoadingSubsystem::BindPSOMessageBridge()
{
	UnbindPSOMessageBridge();

	TWeakObjectPtr<ThisClass> WeakThis(this);
	PSOMessageHandles.Add(PGXBaseMessaging::Listen<FPGXBridgeLoadingState>(
		this,
		TAG_PGX_Loading_PSO_State.GetTag(),
		[WeakThis](FGameplayTag Channel, const FPGXBridgeLoadingState& Payload)
		{
			if (ThisClass* StrongThis = WeakThis.Get())
			{
				StrongThis->OnPSOBridgeState(Channel, Payload);
			}
		}));
	PSOMessageHandles.Add(PGXBaseMessaging::Listen<FPGXBridgeLoadingState>(
		this,
		TAG_PGX_Loading_PSO_Progress.GetTag(),
		[WeakThis](FGameplayTag Channel, const FPGXBridgeLoadingState& Payload)
		{
			if (ThisClass* StrongThis = WeakThis.Get())
			{
				StrongThis->OnPSOBridgeProgress(Channel, Payload);
			}
		}));
	PSOMessageHandles.Add(PGXBaseMessaging::Listen<FPGXBridgeLoadingState>(
		this,
		TAG_PGX_Loading_PSO_Complete.GetTag(),
		[WeakThis](FGameplayTag Channel, const FPGXBridgeLoadingState& Payload)
		{
			if (ThisClass* StrongThis = WeakThis.Get())
			{
				StrongThis->OnPSOBridgeComplete(Channel, Payload);
			}
		}));

	PGX_LOG_INFO(LogPGXLoading, TEXT("PSO message bridge listeners registered for Loading integration."));
	RequestPSOBridgeState();
}

void UPGXLoadingSubsystem::UnbindPSOMessageBridge()
{
	PGXBaseMessaging::UnregisterAll(PSOMessageHandles);
	bPSOBound = false;
	bPSOBridgeWarmUpActive = false;
}

void UPGXLoadingSubsystem::RequestPSOBridgeState()
{
	FGameplayTag QueryTag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.PSO.Loading.QueryState")), false);
	if (!QueryTag.IsValid())
	{
		bPSOBound = false;
		bPSOBridgeWarmUpActive = false;
		return;
	}

	FPGXMessage Query;
	Query.MessageTag = QueryTag;
	Query.Owner = this;
	Query.Timestamp = FPlatformTime::Seconds();
	PGXBaseMessaging::Broadcast<FPGXMessage>(this, QueryTag, Query);
}

void UPGXLoadingSubsystem::BindLevelFlowSubsystem()
{
	bool bAutoActivate = LoadingConfig ? LoadingConfig->bAutoActivateOnLevelFlow : true;
	if (!bAutoActivate) return;

	if (UPGXLevelFlowSubsystem* LevelFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXLevelFlowSubsystem>(GetGameInstance()))
	{
		LevelFlow->OnTransitionStartedNative.AddUObject(this, &ThisClass::OnLevelFlowStarted);
		LevelFlow->OnTransitionCompletedNative.AddUObject(this, &ThisClass::OnLevelFlowCompleted);
		LevelFlow->OnTransitionFailedNative.AddUObject(this, &ThisClass::OnLevelFlowFailed);
		PGX_LOG_INFO(LogPGXLoading, TEXT("LevelFlow subsystem bound for auto-activation."));
	}
	else
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("LevelFlow subsystem not available — auto-activation disabled."));
	}
}

void UPGXLoadingSubsystem::UnbindLevelFlowSubsystem()
{
	if (UPGXLevelFlowSubsystem* LevelFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXLevelFlowSubsystem>(GetGameInstance()))
	{
		LevelFlow->OnTransitionStartedNative.RemoveAll(this);
		LevelFlow->OnTransitionCompletedNative.RemoveAll(this);
		LevelFlow->OnTransitionFailedNative.RemoveAll(this);
	}
}

void UPGXLoadingSubsystem::BindNetworkFailureHandlers()
{
	if (!GEngine) return;

	NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(
		this, &ThisClass::OnNetworkFailure);
	TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(
		this, &ThisClass::OnTravelFailure);

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Network failure handlers bound."));
}

void UPGXLoadingSubsystem::UnbindNetworkFailureHandlers()
{
	if (!GEngine) return;

	if (NetworkFailureHandle.IsValid())
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		NetworkFailureHandle.Reset();
	}
	if (TravelFailureHandle.IsValid())
	{
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
		TravelFailureHandle.Reset();
	}
}

// ============================================================================
// Integration Listeners
// ============================================================================

void UPGXLoadingSubsystem::OnLevelFlowStarted(FGameplayTag LevelTag)
{
	PGX_LOG_INFO(LogPGXLoading, TEXT("OnLevelFlowStarted: %s"), *LevelTag.ToString());

	if (CurrentState != EPGXLoadingScreenState::Idle)
	{
		PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Loading already active — skipping auto-activation."));
		return;
	}

	FGameplayTag ContextTag;
	if (UPGXLevelFlowSubsystem* LevelFlow = FPGXSubsystemResolver::GetGISubsystem<UPGXLevelFlowSubsystem>(GetGameInstance()))
	{
		FPGXLevelEntry Entry;
		if (LevelFlow->ResolveLevelByTag(LevelTag, Entry))
		{
			if (!Entry.bShowLoadingScreen)
			{
				PGX_LOG_INFO(LogPGXLoading, TEXT("LevelFlow entry '%s' sets bShowLoadingScreen=false — skipping loading screen."),
					*LevelTag.ToString());
				return;
			}

			const FString* LoadingContext = Entry.CustomParams.Find(FName("LoadingContext"));
			if (LoadingContext && !LoadingContext->IsEmpty())
			{
				ContextTag = FGameplayTag::RequestGameplayTag(FName(**LoadingContext), false);
			}
		}
	}

	if (!ContextTag.IsValid())
	{
		ContextTag = LoadingConfig ? LoadingConfig->LevelFlowDefaultContext : FGameplayTag();
	}
	if (!ContextTag.IsValid())
	{
		ContextTag = TAG_PGX_Loading_Context_Default;
	}

	const FPGXLoadingResult Res = RequestLoading(ContextTag);
	if (Res.bSuccess)
	{
		bActivatedByLevelFlow = true;
	}
}

void UPGXLoadingSubsystem::OnLevelFlowCompleted(FGameplayTag LevelTag)
{
	PGX_LOG_INFO(LogPGXLoading, TEXT("OnLevelFlowCompleted: %s (state=%s)"),
		*LevelTag.ToString(), *GetStateName(CurrentState));

	if (AcceptCompletionSignal())
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("LevelFlow completed — marking PostLoadMap as received."));
	}
}

void UPGXLoadingSubsystem::OnLevelFlowFailed(FGameplayTag LevelTag, const FString& Reason)
{
	PGX_LOG_WARNING(LogPGXLoading, TEXT("OnLevelFlowFailed: %s — %s (bActivatedByLevelFlow=%d)"),
		*LevelTag.ToString(), *Reason, bActivatedByLevelFlow);

	if (bActivatedByLevelFlow && CurrentState != EPGXLoadingScreenState::Idle)
	{
		FailLoading(EPGXLoadingResultCode::ForceClosed,
			FString::Printf(TEXT("Level transition failed: %s"), *Reason));
	}
}

void UPGXLoadingSubsystem::OnPSOBridgeState(FGameplayTag /*Channel*/, const FPGXBridgeLoadingState& Payload)
{
	bPSOBound = true;
	PSOProgressValue = FMath::Clamp(Payload.Progress, 0.0f, 1.0f);
	bPSOBridgeWarmUpActive = Payload.bIsLoading;

	if (!bPSOBridgeWarmUpActive)
	{
		bPSOReady = true;
		StopPSOTimeout();
	}
	else if (CurrentState != EPGXLoadingScreenState::Idle && bShouldWaitPSOForCurrentLoad)
	{
		// EN: Re-arm PSO gate when delayed QueryState response arrives while bus was dispatching
		// ES: Re-armar gate PSO cuando llega respuesta diferida de QueryState durante despacho
		bPSOReady = false;
		bPSOWaitedThisLoad = true;
		if (!PSOTimeoutHandle.IsValid())
		{
			StartPSOTimeout();
		}
	}
}

void UPGXLoadingSubsystem::OnPSOBridgeProgress(FGameplayTag /*Channel*/, const FPGXBridgeLoadingState& Payload)
{
	bPSOBound = true;

	const float ClampedProgress = FMath::Clamp(Payload.Progress, 0.0f, 1.0f);
	PSOProgressValue = ClampedProgress;
	bPSOBridgeWarmUpActive = Payload.bIsLoading;

	if (!bPSOBridgeWarmUpActive)
	{
		bPSOReady = true;
	}
	else if (CurrentState != EPGXLoadingScreenState::Idle && bShouldWaitPSOForCurrentLoad)
	{
		bPSOReady = false;
		bPSOWaitedThisLoad = true;
	}

	if (CurrentState != EPGXLoadingScreenState::Idle)
	{
		OnPSOProgressUpdated(0, 0, ClampedProgress);
	}
}

void UPGXLoadingSubsystem::OnPSOBridgeComplete(FGameplayTag /*Channel*/, const FPGXBridgeLoadingState& Payload)
{
	bPSOBound = true;
	bPSOBridgeWarmUpActive = false;

	PSOProgressValue = FMath::Clamp(Payload.Progress, 0.0f, 1.0f);
	OnPSOCompleted();
}

void UPGXLoadingSubsystem::OnPSOProgressUpdated(int32 Completed, int32 Total, float Percent)
{
	if (CurrentState == EPGXLoadingScreenState::Idle) return;

	PSOProgressValue = Percent;

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("PSO progress: %d/%d (%.1f%%)"), Completed, Total, Percent * 100.0f);
}

void UPGXLoadingSubsystem::OnPSOCompleted()
{
	PGX_LOG_INFO(LogPGXLoading, TEXT("PSO warm-up completed (state=%s)."), *GetStateName(CurrentState));

	bPSOReady = true;
	PSOProgressValue = 1.0f;
	bPSOBridgeWarmUpActive = false;
	StopPSOTimeout();
}

void UPGXLoadingSubsystem::OnNetworkFailure(UWorld* World, UNetDriver* /*NetDriver*/, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (CurrentState == EPGXLoadingScreenState::Idle) return;
	UGameInstance* LocalGI = GetGameInstance();
	if (World && LocalGI && World->GetGameInstance() != LocalGI) return;

	PGX_LOG_WARNING(LogPGXLoading, TEXT("Network failure during loading (type=%d): %s — force closing."),
		static_cast<int32>(FailureType), *ErrorString);

	FailLoading(EPGXLoadingResultCode::ForceClosed,
		FString::Printf(TEXT("Network failure: %s"), *ErrorString));
}

void UPGXLoadingSubsystem::OnTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (CurrentState == EPGXLoadingScreenState::Idle) return;
	UGameInstance* LocalGI = GetGameInstance();
	if (World && LocalGI && World->GetGameInstance() != LocalGI) return;

	PGX_LOG_WARNING(LogPGXLoading, TEXT("Travel failure during loading (type=%d): %s — force closing."),
		static_cast<int32>(FailureType), *ErrorString);

	FailLoading(EPGXLoadingResultCode::ForceClosed,
		FString::Printf(TEXT("Travel failure: %s"), *ErrorString));
}

void UPGXLoadingSubsystem::OnPostLoadMap(UWorld* World)
{
	if (!World) return;
	UGameInstance* LocalGI = GetGameInstance();
	if (!IsValid(LocalGI) || World->GetGameInstance() != LocalGI) return;

	if (AcceptCompletionSignal())
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("PostLoadMap received during %s — enabling close evaluation."),
			*GetStateName(CurrentState));
	}
}

bool UPGXLoadingSubsystem::AcceptCompletionSignal()
{
	const bool bAcceptingState = CurrentState == EPGXLoadingScreenState::Preparing
		|| CurrentState == EPGXLoadingScreenState::FadingIn
		|| CurrentState == EPGXLoadingScreenState::Active
		|| CurrentState == EPGXLoadingScreenState::WaitingClose;
	if (!bAcceptingState || bPostLoadMapReceived)
	{
		return false;
	}
	bPostLoadMapReceived = true;
	PostLoadFrameCount = 0;
	return true;
}

// ============================================================================
// PSO Timeout
// ============================================================================

void UPGXLoadingSubsystem::StartPSOTimeout()
{
	StopPSOTimeout();

	float Timeout = LoadingConfig ? LoadingConfig->PSOWaitTimeout : 15.0f;

	PSOTimeoutHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(
			this, &ThisClass::OnPSOTimeoutTick),
		Timeout);

	PGX_LOG_INFO(LogPGXLoading, TEXT("PSO timeout started: %.1fs"), Timeout);
}

void UPGXLoadingSubsystem::StopPSOTimeout()
{
	if (PSOTimeoutHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PSOTimeoutHandle);
		PSOTimeoutHandle.Reset();
	}
}

bool UPGXLoadingSubsystem::OnPSOTimeoutTick(float /*DeltaTime*/)
{
	PGX_LOG_WARNING(LogPGXLoading, TEXT("PSO wait timeout — marking PSO as ready (forced)."));
	bPSOReady = true;
	PSOProgressValue = 1.0f;
	bPSOBridgeWarmUpActive = false;
	return false; // EN: One-shot / ES: Una sola vez
}

// ============================================================================
// Input Management
// ============================================================================

void UPGXLoadingSubsystem::CaptureInputState()
{
	UGameInstance* GI = GetGameInstance();
	if (!IsValid(GI)) return;

	APlayerController* PC = nullptr;
	for (ULocalPlayer* LP : GI->GetLocalPlayers())
	{
		if (IsValid(LP) && IsValid(LP->GetPlayerController(nullptr)))
		{
			PC = LP->GetPlayerController(nullptr);
			break;
		}
	}
	if (!PC && GI->GetWorld())
	{
		PC = GI->GetWorld()->GetFirstPlayerController();
	}
	if (!IsValid(PC)) return;

	InputSnapshot.bCursorVisible = PC->bShowMouseCursor;
	InputSnapshot.bWasGameOnly = true;
	InputSnapshot.bWasUIOnly = false;
	InputSnapshot.bWasGameAndUI = false;
}

void UPGXLoadingSubsystem::BlockInput()
{
	UGameInstance* GI = GetGameInstance();
	if (!IsValid(GI)) return;

	const EPGXLoadingClosePolicy Policy = ResolvedProfile
		? ResolvedProfile->ClosePolicyOverride
		: (LoadingConfig ? LoadingConfig->DefaultClosePolicy : EPGXLoadingClosePolicy::Automatic);
	const bool bNeedInteractiveCursor = (Policy == EPGXLoadingClosePolicy::ManualOnly)
		|| (ResolvedProfile && ResolvedProfile->bAllowSkip);

	TArray<APlayerController*> Controllers;
	for (ULocalPlayer* LP : GI->GetLocalPlayers())
	{
		if (IsValid(LP))
		{
			if (APlayerController* LPController = LP->GetPlayerController(GI->GetWorld()))
			{
				Controllers.AddUnique(LPController);
			}
		}
	}
	if (Controllers.IsEmpty() && GI->GetWorld())
	{
		if (APlayerController* FirstPC = GI->GetWorld()->GetFirstPlayerController())
		{
			Controllers.Add(FirstPC);
		}
	}

	if (Controllers.IsEmpty())
	{
		return;
	}

	FInputModeUIOnly InputMode;
	for (APlayerController* PC : Controllers)
	{
		if (IsValid(PC))
		{
			PC->SetInputMode(InputMode);
			if (bNeedInteractiveCursor)
			{
				PC->bShowMouseCursor = true;
			}
		}
	}

	bInputBlockedBySubsystem = true;
	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Input blocked (%d controller(s), cursor=%d)."), Controllers.Num(), bNeedInteractiveCursor ? 1 : 0);
}

void UPGXLoadingSubsystem::RestoreInputState()
{
	if (!bInputBlockedBySubsystem)
	{
		return;
	}
	bInputBlockedBySubsystem = false;

	UGameInstance* GI = GetGameInstance();
	if (!IsValid(GI)) return;

	TArray<APlayerController*> Controllers;
	for (ULocalPlayer* LP : GI->GetLocalPlayers())
	{
		if (IsValid(LP))
		{
			if (APlayerController* LPController = LP->GetPlayerController(GI->GetWorld()))
			{
				Controllers.AddUnique(LPController);
			}
		}
	}
	if (Controllers.IsEmpty() && GI->GetWorld())
	{
		if (APlayerController* FirstPC = GI->GetWorld()->GetFirstPlayerController())
		{
			Controllers.Add(FirstPC);
		}
	}

	for (APlayerController* PC : Controllers)
	{
		if (!IsValid(PC)) continue;

		if (InputSnapshot.bWasUIOnly)
		{
			FInputModeUIOnly InputMode;
			PC->SetInputMode(InputMode);
		}
		else if (InputSnapshot.bWasGameAndUI)
		{
			FInputModeGameAndUI InputMode;
			PC->SetInputMode(InputMode);
		}
		else
		{
			FInputModeGameOnly InputMode;
			PC->SetInputMode(InputMode);
		}

		PC->bShowMouseCursor = InputSnapshot.bCursorVisible;
	}

	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Input restored (%d controller(s))."), Controllers.Num());
}

// ============================================================================
// Watchdog
// ============================================================================

void UPGXLoadingSubsystem::StartWatchdog(float TimeoutSeconds)
{
	StopWatchdog();

	WatchdogHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(
			this, &ThisClass::OnWatchdogTick),
		TimeoutSeconds);
}

void UPGXLoadingSubsystem::StopWatchdog()
{
	if (WatchdogHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(WatchdogHandle);
		WatchdogHandle.Reset();
	}
}

bool UPGXLoadingSubsystem::OnWatchdogTick(float /*DeltaTime*/)
{
	PGX_LOG_WARNING(LogPGXLoading, TEXT("Watchdog triggered in state: %s"), *GetStateName(CurrentState));

	if (CurrentState == EPGXLoadingScreenState::Preparing)
	{
		// EN: Preparing timeout — deactivate current strategy, replace with Minimal, continue
		// ES: Timeout de preparacion — desactivar estrategia actual, reemplazar con Minimal, continuar
		PGX_LOG_WARNING(LogPGXLoading, TEXT("Preparing timeout — falling back to Minimal strategy."));
		if (ActiveStrategy)
		{
			ActiveStrategy->Deactivate();
		}
		ActiveStrategy = CreateStrategyForType(EPGXLoadingVisualType::Minimal);
		if (ActiveStrategy)
		{
			ActiveStrategy->InitializeStrategy(ResolvedProfile);
		}
		ActiveVisualType = EPGXLoadingVisualType::Minimal;
		StopEvaluationTicker();
		BeginFadeIn();
	}
	else if (CurrentState == EPGXLoadingScreenState::WaitingClose)
	{
		const EPGXLoadingClosePolicy Policy = ResolvedProfile
			? ResolvedProfile->ClosePolicyOverride
			: (LoadingConfig ? LoadingConfig->DefaultClosePolicy : EPGXLoadingClosePolicy::Automatic);
		if (Policy == EPGXLoadingClosePolicy::ManualOnly)
		{
			return false;
		}
		PGX_LOG_WARNING(LogPGXLoading, TEXT("WaitingClose timeout — forcing close."));
		BeginFadeOut();
	}

	return false; // EN: Don't repeat / ES: No repetir
}

// ============================================================================
// Evaluation Ticker
// ============================================================================

void UPGXLoadingSubsystem::StartEvaluationTicker()
{
	StopEvaluationTicker();

	// EN: Tick every 0.1s to evaluate close conditions
	// ES: Tick cada 0.1s para evaluar condiciones de cierre
	EvaluationTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(
			this, &ThisClass::OnEvaluationTick),
		0.1f);
}

void UPGXLoadingSubsystem::StopEvaluationTicker()
{
	if (EvaluationTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(EvaluationTickerHandle);
		EvaluationTickerHandle.Reset();
	}
}

bool UPGXLoadingSubsystem::OnEvaluationTick(float DeltaTime)
{
	// EN: While Preparing, check if strategy is ready / ES: En Preparing, verificar si estrategia esta lista
	if (CurrentState == EPGXLoadingScreenState::Preparing)
	{
		CheckStrategyReady();
	}

	// EN: While Active/WaitingClose, evaluate close conditions and update strategy
	// ES: En Active/WaitingClose, evaluar condiciones de cierre y actualizar estrategia
	if (CurrentState == EPGXLoadingScreenState::Active ||
		CurrentState == EPGXLoadingScreenState::WaitingClose)
	{
		EvaluateCloseConditions();

		if (ActiveStrategy)
		{
			ActiveStrategy->UpdateVisual(DeltaTime);
		}
	}

	// EN: Continue ticking while not Idle / ES: Continuar tick mientras no sea Idle
	return (CurrentState != EPGXLoadingScreenState::Idle);
}

// ============================================================================
// Fade Animation
// ============================================================================

FPGXFadeConfig UPGXLoadingSubsystem::ResolveFadeConfig() const
{
	// EN: Profile fade override takes priority, then config default, then hardcoded fallback
	// ES: Override de fade del perfil tiene prioridad, luego default del config, luego fallback
	if (ResolvedProfile)
	{
		return ResolvedProfile->FadeConfig;
	}
	if (LoadingConfig)
	{
		return LoadingConfig->DefaultFadeConfig;
	}
	return FPGXFadeConfig(); // EN: Defaults: FadeIn=0.3s, FadeOut=0.5s, no curve
}

float UPGXLoadingSubsystem::EvaluateFadeCurve(float Alpha) const
{
	// EN: If a FadeCurve is loaded, use it for non-linear interpolation
	// ES: Si hay una FadeCurve cargada, usarla para interpolacion no-lineal
	if (LoadedFadeCurve)
	{
		return LoadedFadeCurve->GetFloatValue(Alpha);
	}
	return Alpha; // EN: Linear fallback / ES: Fallback lineal
}

void UPGXLoadingSubsystem::StartFadeAnimation(bool bFadeIn)
{
	StopFadeAnimation();

	FPGXFadeConfig FadeConf = ResolveFadeConfig();

	FadeDuration = bFadeIn ? FadeConf.FadeInDuration : FadeConf.FadeOutDuration;
	FadeCurrentAlpha = bFadeIn ? 0.0f : 1.0f;
	FadeTargetAlpha = bFadeIn ? 1.0f : 0.0f;
	bFadeAnimating = true;

	// EN: If duration is effectively zero, complete instantly / ES: Si duracion es cero, completar al instante
	if (FadeDuration <= KINDA_SMALL_NUMBER)
	{
		FadeCurrentAlpha = FadeTargetAlpha;
		if (OverlayManager)
		{
			OverlayManager->SetOverlayOpacity(FadeTargetAlpha);
		}
		bFadeAnimating = false;

		if (bFadeIn)
		{
			ActivateOverlay();
		}
		else
		{
			CompleteLoading();
		}
		return;
	}

	// EN: Async load FadeCurve if set and not yet loaded / ES: Cargar curva si configurada y no cargada
	if (!FadeConf.FadeCurve.IsNull() && !LoadedFadeCurve)
	{
		UCurveFloat* Loaded = FadeConf.FadeCurve.Get();
		if (Loaded)
		{
			LoadedFadeCurve = Loaded;
		}
		else
		{
			FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
			TWeakObjectPtr<ThisClass> WeakThis(this);
			FadeCurveLoadHandle = StreamableManager.RequestAsyncLoad(
				FadeConf.FadeCurve.ToSoftObjectPath(),
				FStreamableDelegate::CreateLambda([WeakThis, FadeConf]()
				{
					if (ThisClass* StrongThis = WeakThis.Get())
					{
						StrongThis->LoadedFadeCurve = FadeConf.FadeCurve.Get();
						if (StrongThis->LoadedFadeCurve)
						{
							PGX_LOG_VERBOSE(LogPGXLoading, TEXT("FadeCurve loaded: %s"), *StrongThis->LoadedFadeCurve->GetName());
						}
					}
				}),
				FStreamableManager::AsyncLoadHighPriority
			);
		}
	}

	// EN: Set initial opacity / ES: Establecer opacidad inicial
	if (OverlayManager)
	{
		OverlayManager->SetOverlayOpacity(EvaluateFadeCurve(FadeCurrentAlpha));
	}

	// EN: Start per-frame ticker for smooth animation / ES: Iniciar ticker por frame para animacion suave
	FadeTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(
			this, &ThisClass::OnFadeTick),
		0.0f); // EN: Every frame / ES: Cada frame

	PGX_LOG_INFO(LogPGXLoading, TEXT("Fade animation started: %s over %.2fs (curve=%s)"),
		bFadeIn ? TEXT("IN") : TEXT("OUT"), FadeDuration,
		LoadedFadeCurve ? *LoadedFadeCurve->GetName() : TEXT("linear"));
}

void UPGXLoadingSubsystem::StopFadeAnimation()
{
	if (FadeTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FadeTickerHandle);
		FadeTickerHandle.Reset();
	}
	bFadeAnimating = false;
}

bool UPGXLoadingSubsystem::OnFadeTick(float DeltaTime)
{
	if (!bFadeAnimating || FadeDuration <= KINDA_SMALL_NUMBER)
	{
		bFadeAnimating = false;
		return false;
	}

	// EN: Advance alpha toward target / ES: Avanzar alpha hacia objetivo
	float Step = DeltaTime / FadeDuration;
	if (FadeTargetAlpha > FadeCurrentAlpha)
	{
		// EN: Fading in (0 → 1) / ES: Fade in (0 → 1)
		FadeCurrentAlpha = FMath::Min(FadeCurrentAlpha + Step, 1.0f);
	}
	else
	{
		// EN: Fading out (1 → 0) / ES: Fade out (1 → 0)
		FadeCurrentAlpha = FMath::Max(FadeCurrentAlpha - Step, 0.0f);
	}

	// EN: Apply curve-evaluated opacity / ES: Aplicar opacidad evaluada con curva
	float EvaluatedAlpha = EvaluateFadeCurve(FadeCurrentAlpha);
	if (OverlayManager)
	{
		OverlayManager->SetOverlayOpacity(EvaluatedAlpha);
	}

	// EN: Check if fade is complete / ES: Verificar si el fade esta completo
	bool bComplete = FMath::IsNearlyEqual(FadeCurrentAlpha, FadeTargetAlpha, KINDA_SMALL_NUMBER);
	if (bComplete)
	{
		// EN: Snap to exact target / ES: Ajustar al target exacto
		if (OverlayManager)
		{
			OverlayManager->SetOverlayOpacity(FadeTargetAlpha);
		}

		bFadeAnimating = false;

		if (FadeTargetAlpha >= 1.0f)
		{
			// EN: Fade in complete → proceed to Active / ES: Fade in completo → proceder a Active
			ActivateOverlay();
		}
		else
		{
			// EN: Fade out complete → finalize / ES: Fade out completo → finalizar
			CompleteLoading();
		}

		return false; // EN: Stop ticking / ES: Dejar de tickear
	}

	return true; // EN: Continue ticking / ES: Continuar tickeando
}

// ============================================================================
// Deferred Input Restore
// ============================================================================

void UPGXLoadingSubsystem::ScheduleDeferredInputRestore()
{
	if (InputFlushHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(InputFlushHandle);
		InputFlushHandle.Reset();
	}

	InputFlushHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(
			this, &ThisClass::OnInputFlushTick),
		0.0f);
}

bool UPGXLoadingSubsystem::OnInputFlushTick(float /*DeltaTime*/)
{
	InputFlushHandle.Reset();
	if (CurrentState != EPGXLoadingScreenState::Idle)
	{
		return false;
	}
	RestoreInputState();
	PGX_LOG_VERBOSE(LogPGXLoading, TEXT("Deferred input restore completed (1-frame flush)."));
	return false;
}

// ============================================================================
// Console Commands
// ============================================================================

void UPGXLoadingSubsystem::ExecuteConsoleCommand(const FString& CommandName, const TArray<FString>& Args, UWorld* World)
{
	if (CommandName == TEXT("pgx.loading.close"))
	{
		FPGXLoadingResult Result = ForceClose();
		PGX_LOG_INFO(LogPGXLoading, TEXT("ForceClose: %s — %s"),
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAIL"), *Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.loading.config"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== PGX Loading Config ==="));
		if (LoadingConfig)
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("Config: %s"), *LoadingConfig->GetName());
			PGX_LOG_INFO(LogPGXLoading, TEXT("ClosePolicy: %d, ReentryPolicy: %d"),
				static_cast<int32>(LoadingConfig->DefaultClosePolicy),
				static_cast<int32>(LoadingConfig->ReentryPolicy));
			PGX_LOG_INFO(LogPGXLoading, TEXT("FadeIn: %.2fs, FadeOut: %.2fs"),
				LoadingConfig->DefaultFadeConfig.FadeInDuration,
				LoadingConfig->DefaultFadeConfig.FadeOutDuration);
			PGX_LOG_INFO(LogPGXLoading, TEXT("MinDisplayTime: %.1fs"), LoadingConfig->DefaultMinDisplayTime);
			PGX_LOG_INFO(LogPGXLoading, TEXT("PreparingTimeout: %.1fs, WaitingCloseTimeout: %.1fs"),
				LoadingConfig->PreparingTimeout, LoadingConfig->WaitingCloseTimeout);
			PGX_LOG_INFO(LogPGXLoading, TEXT("PSO: Wait=%d, Timeout=%.1fs, Weight=%.2f"),
				LoadingConfig->bWaitForPSOByDefault,
				LoadingConfig->PSOWaitTimeout, LoadingConfig->PSOProgressWeight);
			PGX_LOG_INFO(LogPGXLoading, TEXT("LevelFlow: AutoActivate=%d"),
				LoadingConfig->bAutoActivateOnLevelFlow);
		}
		else
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("No config found — using defaults."));
		}
		return;
	}
	if (CommandName == TEXT("pgx.loading.debug"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== PGX Loading Debug ==="));
		PGX_LOG_INFO(LogPGXLoading, TEXT("State: %s | FadeAlpha: %.3f | FadeAnimating: %d"),
			*GetStateName(CurrentState), FadeCurrentAlpha, bFadeAnimating);
		PGX_LOG_INFO(LogPGXLoading, TEXT("FadeDuration: %.2fs | FadeTarget: %.1f"),
			FadeDuration, FadeTargetAlpha);
		PGX_LOG_INFO(LogPGXLoading, TEXT("FadeCurve: %s"),
			LoadedFadeCurve ? *LoadedFadeCurve->GetName() : TEXT("None (linear)"));
		PGX_LOG_INFO(LogPGXLoading, TEXT("Strategy: %s | Ready: %d"),
			ActiveStrategy ? *ActiveStrategy->GetClass()->GetName() : TEXT("None"),
			ActiveStrategy ? ActiveStrategy->IsReady() : false);
		PGX_LOG_INFO(LogPGXLoading, TEXT("Profile: %s"),
			ResolvedProfile ? *ResolvedProfile->GetName() : TEXT("None"));
		PGX_LOG_INFO(LogPGXLoading, TEXT("Close: MinTime=%d PSO=%d(%.0f%%) PostFrames=%d PostMap=%d"),
			bMinTimeElapsed, bPSOReady, PSOProgressValue * 100.0f,
			bPostLoadFramesElapsed, bPostLoadMapReceived);
		PGX_LOG_INFO(LogPGXLoading, TEXT("PSO Bound: %d | LevelFlow Auto: %d"),
			bPSOBound,
			LoadingConfig ? LoadingConfig->bAutoActivateOnLevelFlow : true);
		if (ResolvedProfile)
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("Profile FadeIn: %.2fs | FadeOut: %.2fs | MinDisplay: %.1fs"),
				ResolvedProfile->FadeConfig.FadeInDuration,
				ResolvedProfile->FadeConfig.FadeOutDuration,
				ResolvedProfile->MinDisplayTime);
		}
		return;
	}
	if (CommandName == TEXT("pgx.loading.history"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== PGX Loading History (%d records) ==="),
			LoadingHistory.Num());
		for (int32 i = LoadingHistory.Num() - 1; i >= 0 && i >= LoadingHistory.Num() - 10; --i)
		{
			const FPGXLoadingRecord& R = LoadingHistory[i];
			PGX_LOG_INFO(LogPGXLoading,
				TEXT("  [%d] %s | Total=%.2fs (Prep=%.2f Act=%.2f Wait=%.2f) | Code=%d PSO=%d Timeout=%d"),
				i, *R.ContextTag.ToString(), R.TotalDuration,
				R.PreparingDuration, R.ActiveDuration, R.WaitingDuration,
				static_cast<int32>(R.ResultCode), R.bPSOWaited, R.bTimedOut);
		}
		return;
	}
	if (CommandName == TEXT("pgx.loading.profiles"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== PGX Loading Profiles ==="));
		PGX_LOG_INFO(LogPGXLoading, TEXT("Discovered: %d profiles, %d context mappings"),
			DiscoveredProfiles.Num(), ContextMap.Num());

		for (const UPGXLoadingProfile* Prof : DiscoveredProfiles)
		{
			if (!Prof) continue;
			PGX_LOG_INFO(LogPGXLoading, TEXT("  Profile: %s (VisualType=%d, Tags=%d, Tips=%d, Images=%d)"),
				*Prof->GetName(),
				static_cast<int32>(Prof->DefaultVisualType),
				Prof->ContextTags.Num(),
				Prof->Tips.Num(),
				Prof->BackgroundImages.Num());
		}

		PGX_LOG_INFO(LogPGXLoading, TEXT("--- Context Map ---"));
		for (const auto& Pair : ContextMap)
		{
			const UPGXLoadingProfile* Prof = Pair.Value.Get();
			PGX_LOG_INFO(LogPGXLoading, TEXT("  %s → %s"),
				*Pair.Key.ToString(),
				Prof ? *Prof->GetName() : TEXT("(unloaded)"));
		}
		return;
	}
	if (CommandName == TEXT("pgx.loading.request"))
	{
		FGameplayTag Tag = TAG_PGX_Loading_Context_Default;
		if (Args.Num() > 0)
		{
			Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
			if (!Tag.IsValid())
			{
				PGX_LOG_WARNING(LogPGXLoading, TEXT("Invalid tag: %s — using Default"), *Args[0]);
				Tag = TAG_PGX_Loading_Context_Default;
			}
		}
		FPGXLoadingResult Result = RequestLoading(Tag);
		PGX_LOG_INFO(LogPGXLoading, TEXT("RequestLoading: %s — %s"),
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAIL"), *Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.loading.simulate"))
	{
		// EN: Request loading with default context — MinTime will keep it visible
		// ES: Solicitar loading con contexto default — MinTime lo mantendra visible
		float Delay = 3.0f;
		if (Args.Num() > 0)
		{
			Delay = FCString::Atof(*Args[0]);
		}
		PGX_LOG_INFO(LogPGXLoading, TEXT("Simulating loading for %.1fs..."), Delay);
		RequestLoading(TAG_PGX_Loading_Context_Default);
		return;
	}
	if (CommandName == TEXT("pgx.loading.simulate.pso"))
	{
		if (CurrentState == EPGXLoadingScreenState::Idle)
		{
			PGX_LOG_INFO(LogPGXLoading, TEXT("No loading active — request loading first."));
			return;
		}
		float Delay = 5.0f;
		if (Args.Num() > 0)
		{
			Delay = FCString::Atof(*Args[0]);
		}
		bPSOReady = false;
		PSOProgressValue = 0.0f;
		StopPSOTimeout();

		TWeakObjectPtr<ThisClass> WeakThis(this);
		PSOTimeoutHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([WeakThis](float)
			{
				if (ThisClass* StrongThis = WeakThis.Get())
				{
					PGX_LOG_INFO(LogPGXLoading, TEXT("Simulated PSO delay complete — PSO marked ready."));
					StrongThis->bPSOReady = true;
					StrongThis->PSOProgressValue = 1.0f;
					StrongThis->StopPSOTimeout();
				}
				return false;
			}),
			Delay);

		PGX_LOG_INFO(LogPGXLoading, TEXT("Simulating PSO delay: %.1fs — bPSOReady=false"), Delay);
		return;
	}
	if (CommandName == TEXT("pgx.loading.skip"))
	{
		FPGXLoadingResult Result = RequestSkip();
		PGX_LOG_INFO(LogPGXLoading, TEXT("RequestSkip: %s — %s"),
			Result.bSuccess ? TEXT("SUCCESS") : TEXT("FAIL"), *Result.Description);
		return;
	}
	if (CommandName == TEXT("pgx.loading.status"))
	{
		PGX_LOG_INFO(LogPGXLoading, TEXT("=== PGX Loading Screen Status ==="));
		PGX_LOG_INFO(LogPGXLoading, TEXT("State: %s"), *GetStateName(CurrentState));
		PGX_LOG_INFO(LogPGXLoading, TEXT("Context: %s"),
			CurrentContextTag.IsValid() ? *CurrentContextTag.ToString() : TEXT("None"));
		PGX_LOG_INFO(LogPGXLoading, TEXT("VisualType: %d"), static_cast<int32>(ActiveVisualType));
		PGX_LOG_INFO(LogPGXLoading, TEXT("Elapsed: %.2fs"), GetElapsedTime());
		PGX_LOG_INFO(LogPGXLoading, TEXT("Close Conditions: MinTime=%d PSO=%d PostFrames=%d PostMap=%d"),
			bMinTimeElapsed, bPSOReady, bPostLoadFramesElapsed, bPostLoadMapReceived);
		PGX_LOG_INFO(LogPGXLoading, TEXT("Profiles: %d, Contexts: %d, History: %d"),
			DiscoveredProfiles.Num(), ContextMap.Num(), LoadingHistory.Num());
		PGX_LOG_INFO(LogPGXLoading, TEXT("Config: %s"),
			LoadingConfig ? *LoadingConfig->GetName() : TEXT("DEFAULT"));
		return;
	}
}


// ============================================================================
// Profile Integration / Integración de Profile
// ============================================================================

void UPGXLoadingSubsystem::ApplyProfileConstraints(const FPGXResolvedProfile& Profile)
{
	// EN: Read the platform-profile loading budget
	//     LoadingBudgets and ASSIGN them to subsystem members so the runtime
	//     gate enforces MinDuration through EvaluateCloseConditions. MaxConcurrent is
	//     retained as the configured concurrency budget for loaders that consume it.
	// ES: Leer LoadingBudgets del perfil de plataforma
	//     de plataforma y ASIGNARLOS a miembros del subsistema para que el gate
	//     runtime aplica MinDuration via EvaluateCloseConditions. MaxConcurrent
	//     queda como budget configurado para loaders que lo consuman.
	EnforcedMaxConcurrentAsyncLoads = 0;
	EnforcedMinLoadingScreenDuration = 0.0f;

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const auto& B = PlatformCfg->LoadingBudgets;
			EnforcedMaxConcurrentAsyncLoads = FMath::Max(0, B.MaxConcurrentAsyncLoads);
			EnforcedMinLoadingScreenDuration = FMath::IsFinite(B.MinLoadingScreenDuration)
				? FMath::Max(0.0f, B.MinLoadingScreenDuration)
				: 0.0f;
		}
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LoadingSubsystem] Profile constraints applied — MaxAsyncLoads=%d, MinDuration=%.1fs, RAM=%lld MB, VRAM=%lld MB"),
		EnforcedMaxConcurrentAsyncLoads, EnforcedMinLoadingScreenDuration,
		Profile.Budgets.RAM_MB, Profile.Budgets.VRAM_MB);
}

void UPGXLoadingSubsystem::HandleProfileChanged(const FPGXResolvedProfile& /*OldProfile*/, const FPGXResolvedProfile& NewProfile)
{
	ApplyProfileConstraints(NewProfile);
}

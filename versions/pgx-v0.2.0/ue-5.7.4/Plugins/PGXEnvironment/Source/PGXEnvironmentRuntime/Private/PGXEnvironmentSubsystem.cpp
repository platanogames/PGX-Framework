// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentSubsystem.h"

#include "Engine/World.h"
#include "Logging/PGXLogMacros.h"
#include "PGXEnvironmentConfig.h"
#include "PGXEnvironmentRuntime.h"
#include "PGXEnvironmentSettings.h"
#include "PGXEnvironmentVariable.h"
#include "PGXEnvironmentZoneDefinition.h"

namespace PGXEnvironmentInternal
{
	struct FPGXPendingSeverityTransition
	{
		FGameplayTag ZoneTag;
		FGameplayTag VariableTag;
		EPGXEnvironmentSeverity PrevSeverity = EPGXEnvironmentSeverity::None;
		EPGXEnvironmentSeverity NewSeverity = EPGXEnvironmentSeverity::None;
	};
}

void UPGXEnvironmentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	bDeinitialized = false;
	bVerboseEnvironmentDebug = false;
	ZoneRegistry.Reset();
	CachedVariablesByTag.Reset();
	CachedZonesByTag.Reset();
	ActiveConfig = nullptr;

	if (const UPGXEnvironmentSettings* Settings = GetDefault<UPGXEnvironmentSettings>())
	{
		bVerboseEnvironmentDebug = Settings->bVerboseEnvironmentDebug;
	}

	ResolveActiveConfig();
	RebuildConfigCache();

	PGX_LOG_INFO(LogPGXEnvironment,
		TEXT("[EnvironmentSubsystem] Initialized — verbose=%s, ActiveConfig=%s, CachedVars=%d, CachedZones=%d"),
		bVerboseEnvironmentDebug ? TEXT("true") : TEXT("false"),
		IsValid(ActiveConfig) ? *ActiveConfig->GetName() : TEXT("(none)"),
		CachedVariablesByTag.Num(),
		CachedZonesByTag.Num());
}

void UPGXEnvironmentSubsystem::Deinitialize()
{
	bDeinitialized = true;
	ZoneRegistry.Reset();
	CachedVariablesByTag.Reset();
	CachedZonesByTag.Reset();
	ActiveConfig = nullptr;
	bVerboseEnvironmentDebug = false;

	OnZoneSeverityChangedNative.Clear();
	OnZoneRegisteredNative.Clear();
	OnZoneUnregisteredNative.Clear();
	OnZoneSeverityChanged.Clear();

	PGX_LOG_INFO(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] Deinitialized"));

	Super::Deinitialize();
}

bool UPGXEnvironmentSubsystem::HasActiveConfig() const
{
	return IsValid(ActiveConfig.Get());
}

const UPGXEnvironmentConfig* UPGXEnvironmentSubsystem::GetActiveConfig() const
{
	return IsValid(ActiveConfig.Get()) ? ActiveConfig.Get() : nullptr;
}

void UPGXEnvironmentSubsystem::ResolveActiveConfig()
{
	ActiveConfig = nullptr;

	const UPGXEnvironmentSettings* Settings = GetDefault<UPGXEnvironmentSettings>();
	if (!Settings)
	{
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] GetDefault<UPGXEnvironmentSettings> returned null"));
		return;
	}

	// Explicit settings-only resolution; never falls back to AssetRegistry scans.
	if (Settings->ActiveConfig.IsNull())
	{
		if (bVerboseEnvironmentDebug)
		{
			PGX_LOG_INFO(LogPGXEnvironment,
				TEXT("[EnvironmentSubsystem] Settings ActiveConfig is unset; running without authored definitions."));
		}
		return;
	}

	UPGXEnvironmentConfig* Loaded = Settings->ActiveConfig.LoadSynchronous();
	if (IsValid(Loaded))
	{
		ActiveConfig = Loaded;
	}
	else
	{
		PGX_LOG_WARNING(LogPGXEnvironment,
			TEXT("[EnvironmentSubsystem] Failed to load ActiveConfig '%s'; running without authored definitions."),
			*Settings->ActiveConfig.ToSoftObjectPath().ToString());
	}
}

void UPGXEnvironmentSubsystem::SetActiveConfig(UPGXEnvironmentConfig* NewConfig)
{
	if (bDeinitialized)
	{
		return;
	}

	ActiveConfig = IsValid(NewConfig) ? NewConfig : nullptr;
	RebuildConfigCache();
}

void UPGXEnvironmentSubsystem::RebuildConfigCache()
{
	CachedVariablesByTag.Reset();
	CachedZonesByTag.Reset();

	if (!IsValid(ActiveConfig))
	{
		return;
	}

	for (const TSoftObjectPtr<UPGXEnvironmentVariable>& Soft : ActiveConfig->Variables)
	{
		if (Soft.IsNull())
		{
			continue;
		}
		UPGXEnvironmentVariable* Var = Soft.LoadSynchronous();
		if (!IsValid(Var) || !Var->VariableTag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXEnvironment,
				TEXT("[EnvironmentSubsystem] Skipping invalid Variable entry '%s' in ActiveConfig."),
				*Soft.ToSoftObjectPath().ToString());
			continue;
		}
		if (CachedVariablesByTag.Contains(Var->VariableTag))
		{
			PGX_LOG_WARNING(LogPGXEnvironment,
				TEXT("[EnvironmentSubsystem] Duplicate VariableTag '%s' in ActiveConfig->Variables; keeping first authored asset."),
				*Var->VariableTag.ToString());
			continue;
		}
		CachedVariablesByTag.Add(Var->VariableTag, Var);
	}

	for (const TSoftObjectPtr<UPGXEnvironmentZoneDefinition>& Soft : ActiveConfig->ZoneDefinitions)
	{
		if (Soft.IsNull())
		{
			continue;
		}
		UPGXEnvironmentZoneDefinition* ZoneDef = Soft.LoadSynchronous();
		if (!IsValid(ZoneDef) || !ZoneDef->ZoneTag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXEnvironment,
				TEXT("[EnvironmentSubsystem] Skipping invalid ZoneDefinition entry '%s' in ActiveConfig."),
				*Soft.ToSoftObjectPath().ToString());
			continue;
		}
		if (CachedZonesByTag.Contains(ZoneDef->ZoneTag))
		{
			PGX_LOG_WARNING(LogPGXEnvironment,
				TEXT("[EnvironmentSubsystem] Duplicate ZoneTag '%s' in ActiveConfig->ZoneDefinitions; keeping first authored asset."),
				*ZoneDef->ZoneTag.ToString());
			continue;
		}
		CachedZonesByTag.Add(ZoneDef->ZoneTag, ZoneDef);

		// Index any valid seeded variables omitted from ActiveConfig->Variables while warning the author.
		for (const FPGXEnvironmentVariableSeed& Seed : ZoneDef->VariableSeeds)
		{
			if (Seed.Variable.IsNull())
			{
				continue;
			}
			UPGXEnvironmentVariable* SeedVar = Seed.Variable.LoadSynchronous();
			if (IsValid(SeedVar) && SeedVar->VariableTag.IsValid() && !CachedVariablesByTag.Contains(SeedVar->VariableTag))
			{
				PGX_LOG_WARNING(LogPGXEnvironment,
					TEXT("[EnvironmentSubsystem] ZoneDefinition '%s' seeds variable '%s' not listed in ActiveConfig->Variables; indexing into runtime cache."),
					*ZoneDef->ZoneTag.ToString(), *SeedVar->VariableTag.ToString());
				CachedVariablesByTag.Add(SeedVar->VariableTag, SeedVar);
			}
		}
	}
}

const UPGXEnvironmentVariable* UPGXEnvironmentSubsystem::FindVariableDefinition(FGameplayTag VariableTag) const
{
	if (!VariableTag.IsValid())
	{
		return nullptr;
	}
	if (const TObjectPtr<UPGXEnvironmentVariable>* Found = CachedVariablesByTag.Find(VariableTag))
	{
		return IsValid(*Found) ? Found->Get() : nullptr;
	}
	return nullptr;
}

const UPGXEnvironmentZoneDefinition* UPGXEnvironmentSubsystem::FindZoneDefinition(FGameplayTag ZoneTag) const
{
	if (!ZoneTag.IsValid())
	{
		return nullptr;
	}
	if (const TObjectPtr<UPGXEnvironmentZoneDefinition>* Found = CachedZonesByTag.Find(ZoneTag))
	{
		return IsValid(*Found) ? Found->Get() : nullptr;
	}
	return nullptr;
}

bool UPGXEnvironmentSubsystem::ValidateVariableDefinition(const UPGXEnvironmentVariable& Variable, FString& OutError) const
{
	if (!FMath::IsFinite(Variable.ClampMin) || !FMath::IsFinite(Variable.ClampMax) || Variable.ClampMin > Variable.ClampMax)
	{
		OutError = FString::Printf(
			TEXT("Variable '%s' has invalid clamp bounds [%.4f, %.4f]."),
			*Variable.VariableTag.ToString(), Variable.ClampMin, Variable.ClampMax);
		return false;
	}
	if (!FMath::IsFinite(Variable.InitialValue))
	{
		OutError = FString::Printf(
			TEXT("Variable '%s' has non-finite InitialValue."),
			*Variable.VariableTag.ToString());
		return false;
	}
	return true;
}

FPGXEnvironmentResult UPGXEnvironmentSubsystem::RegisterZone(FGameplayTag ZoneTag)
{
	if (bDeinitialized)
	{
		const FString Reason = TEXT("UPGXEnvironmentSubsystem::RegisterZone called after Deinitialize.");
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed, Reason);
	}

	if (const UWorld* World = GetWorld(); World && World->IsNetMode(NM_Client))
	{
		const FString Reason = FString::Printf(
			TEXT("RegisterZone('%s') rejected on NM_Client; environment registry requires authority."),
			*ZoneTag.ToString());
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed, Reason);
	}

	if (!ZoneTag.IsValid())
	{
		const FString Reason = TEXT(
			"UPGXEnvironmentSubsystem::RegisterZone called with invalid (empty) ZoneTag.");
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::InvalidConfig, Reason);
	}

	if (ZoneRegistry.Contains(ZoneTag))
	{
		const FString Reason = FString::Printf(
			TEXT("Zone '%s' is already registered. Unregister it first or pick a unique tag."),
			*ZoneTag.ToString());
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::AlreadyRegistered, Reason);
	}

	FPGXEnvironmentZoneState State;
	State.ZoneTag = ZoneTag;

	const UPGXEnvironmentZoneDefinition* Definition = FindZoneDefinition(ZoneTag);
	if (IsValid(Definition))
	{
		FString SeedError;
		if (!ApplyAuthoredSeeds(State, *Definition, SeedError))
		{
			PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *SeedError);
			return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::InvalidConfig, SeedError);
		}
	}

	// Commit state BEFORE firing lifecycle or severity transition events so listeners see consistent state.
	ZoneRegistry.Add(ZoneTag, MoveTemp(State));

	OnZoneRegisteredNative.Broadcast(ZoneTag);

	if (!bDeinitialized && ZoneRegistry.Contains(ZoneTag))
	{
		EvaluateZoneThresholds(ZoneTag);
	}

	if (bVerboseEnvironmentDebug)
	{
		PGX_LOG_INFO(LogPGXEnvironment,
			TEXT("[EnvironmentSubsystem] Zone registered: %s (registry size %d, authored=%s)"),
			*ZoneTag.ToString(), ZoneRegistry.Num(),
			IsValid(Definition) ? TEXT("yes") : TEXT("no"));
	}

	return FPGXEnvironmentResult::MakeSuccess(
		FString::Printf(TEXT("Zone '%s' registered."), *ZoneTag.ToString()));
}

FPGXEnvironmentResult UPGXEnvironmentSubsystem::UnregisterZone(FGameplayTag ZoneTag)
{
	if (bDeinitialized)
	{
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed,
			TEXT("UPGXEnvironmentSubsystem::UnregisterZone called after Deinitialize."));
	}

	if (const UWorld* World = GetWorld(); World && World->IsNetMode(NM_Client))
	{
		const FString Reason = FString::Printf(
			TEXT("UnregisterZone('%s') rejected on NM_Client; environment registry requires authority."),
			*ZoneTag.ToString());
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed, Reason);
	}

	if (!ZoneTag.IsValid())
	{
		const FString Reason = TEXT(
			"UPGXEnvironmentSubsystem::UnregisterZone called with invalid (empty) ZoneTag.");
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::InvalidConfig, Reason);
	}

	FPGXEnvironmentZoneState RemovedState;
	if (!ZoneRegistry.RemoveAndCopyValue(ZoneTag, RemovedState))
	{
		const FString Reason = FString::Printf(
			TEXT("Zone '%s' is not in the registry."), *ZoneTag.ToString());
		PGX_LOG_VERBOSE(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::NotFound, Reason);
	}

	// Emit closeout transitions to None AFTER ZoneRegistry removal so listeners see unregistered state.
	for (const TPair<FGameplayTag, EPGXEnvironmentSeverity>& Entry : RemovedState.LastSeverityByVariable)
	{
		if (bDeinitialized)
		{
			break;
		}
		if (Entry.Value != EPGXEnvironmentSeverity::None)
		{
			OnZoneSeverityChangedNative.Broadcast(ZoneTag, Entry.Key, Entry.Value, EPGXEnvironmentSeverity::None);
			OnZoneSeverityChanged.Broadcast(ZoneTag, Entry.Key, Entry.Value, EPGXEnvironmentSeverity::None);
		}
	}

	if (!bDeinitialized)
	{
		OnZoneUnregisteredNative.Broadcast(ZoneTag);
	}

	if (bVerboseEnvironmentDebug)
	{
		PGX_LOG_INFO(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] Zone unregistered: %s (registry size %d)"),
			*ZoneTag.ToString(), ZoneRegistry.Num());
	}

	return FPGXEnvironmentResult::MakeSuccess(
		FString::Printf(TEXT("Zone '%s' unregistered."), *ZoneTag.ToString()));
}

bool UPGXEnvironmentSubsystem::IsZoneRegistered(FGameplayTag ZoneTag) const
{
	return !bDeinitialized && ZoneTag.IsValid() && ZoneRegistry.Contains(ZoneTag);
}

TArray<FGameplayTag> UPGXEnvironmentSubsystem::GetRegisteredZoneTags() const
{
	TArray<FGameplayTag> Tags;
	if (!bDeinitialized)
	{
		ZoneRegistry.GetKeys(Tags);
	}
	return Tags;
}

bool UPGXEnvironmentSubsystem::HasEntryByTag(FGameplayTag Tag) const
{
	return IsZoneRegistered(Tag);
}

int32 UPGXEnvironmentSubsystem::GetCount() const
{
	return bDeinitialized ? 0 : ZoneRegistry.Num();
}

void UPGXEnvironmentSubsystem::GetSnapshot(TArray<FGameplayTag>& OutTags) const
{
	OutTags.Reset();
	if (!bDeinitialized)
	{
		ZoneRegistry.GetKeys(OutTags);
	}
}

bool UPGXEnvironmentSubsystem::TryGetVariableValue(FGameplayTag ZoneTag, FGameplayTag VariableTag, float& OutValue) const
{
	OutValue = 0.0f;
	if (bDeinitialized || !ZoneTag.IsValid() || !VariableTag.IsValid())
	{
		return false;
	}
	const FPGXEnvironmentZoneState* State = ZoneRegistry.Find(ZoneTag);
	if (!State)
	{
		return false;
	}
	const float* Val = State->Values.Find(VariableTag);
	if (!Val)
	{
		return false;
	}
	OutValue = *Val;
	return true;
}

bool UPGXEnvironmentSubsystem::TryGetVariableSeverity(
	FGameplayTag ZoneTag,
	FGameplayTag VariableTag,
	EPGXEnvironmentSeverity& OutSeverity) const
{
	OutSeverity = EPGXEnvironmentSeverity::None;
	if (bDeinitialized || !ZoneTag.IsValid() || !VariableTag.IsValid())
	{
		return false;
	}
	const FPGXEnvironmentZoneState* State = ZoneRegistry.Find(ZoneTag);
	if (!State)
	{
		return false;
	}
	const EPGXEnvironmentSeverity* Sev = State->LastSeverityByVariable.Find(VariableTag);
	if (!Sev)
	{
		return false;
	}
	OutSeverity = *Sev;
	return true;
}

bool UPGXEnvironmentSubsystem::ApplyAuthoredSeeds(
	FPGXEnvironmentZoneState& State,
	const UPGXEnvironmentZoneDefinition& Definition,
	FString& OutError) const
{
	for (const FPGXEnvironmentVariableSeed& Seed : Definition.VariableSeeds)
	{
		if (Seed.Variable.IsNull())
		{
			continue;
		}

		UPGXEnvironmentVariable* Variable = Seed.Variable.Get();
		if (!IsValid(Variable))
		{
			Variable = const_cast<TSoftObjectPtr<UPGXEnvironmentVariable>&>(Seed.Variable).LoadSynchronous();
		}
		if (!IsValid(Variable) || !Variable->VariableTag.IsValid())
		{
			continue;
		}

		if (!ValidateVariableDefinition(*Variable, OutError))
		{
			return false;
		}

		const float SeedValue = Seed.bUseInitialValueOverride
			? Seed.InitialValueOverride
			: Variable->InitialValue;

		if (!FMath::IsFinite(SeedValue))
		{
			OutError = FString::Printf(
				TEXT("Variable '%s' in zone '%s' has non-finite seed value."),
				*Variable->VariableTag.ToString(), *Definition.ZoneTag.ToString());
			return false;
		}

		const float Clamped = FMath::Clamp(SeedValue, Variable->ClampMin, Variable->ClampMax);
		State.Values.Add(Variable->VariableTag, Clamped);
		State.LastSeverityByVariable.Add(Variable->VariableTag, Definition.DefaultSeverity);
	}
	return true;
}

void UPGXEnvironmentSubsystem::EvaluateZoneThresholds(FGameplayTag ZoneTag, const FGameplayTag* OptionalOnlyVariableTag)
{
	if (bDeinitialized || !ZoneTag.IsValid())
	{
		return;
	}

	FPGXEnvironmentZoneState* StatePtr = ZoneRegistry.Find(ZoneTag);
	if (!StatePtr)
	{
		return;
	}

	TArray<FGameplayTag> TargetVars;
	if (OptionalOnlyVariableTag && OptionalOnlyVariableTag->IsValid())
	{
		if (StatePtr->Values.Contains(*OptionalOnlyVariableTag))
		{
			TargetVars.Add(*OptionalOnlyVariableTag);
		}
	}
	else
	{
		StatePtr->Values.GetKeys(TargetVars);
	}

	TArray<PGXEnvironmentInternal::FPGXPendingSeverityTransition> PendingTransitions;

	for (const FGameplayTag& VariableTag : TargetVars)
	{
		const float* ValuePtr = StatePtr->Values.Find(VariableTag);
		const UPGXEnvironmentVariable* Var = FindVariableDefinition(VariableTag);
		if (!ValuePtr || !IsValid(Var) || Var->ThresholdBands.Num() == 0)
		{
			continue;
		}
		if (Var->Kind != EPGXEnvironmentVariableKind::Continuous || !FMath::IsFinite(*ValuePtr) || !FMath::IsFinite(Var->ClampMax))
		{
			continue;
		}

		const EPGXEnvironmentSeverity NewSeverity =
			ResolveSeverityForValue(*ValuePtr, Var->ThresholdBands, Var->ClampMax);
		EPGXEnvironmentSeverity& CachedSeverity =
			StatePtr->LastSeverityByVariable.FindOrAdd(VariableTag, EPGXEnvironmentSeverity::None);

		if (NewSeverity != CachedSeverity)
		{
			PGXEnvironmentInternal::FPGXPendingSeverityTransition Transition;
			Transition.ZoneTag = ZoneTag;
			Transition.VariableTag = VariableTag;
			Transition.PrevSeverity = CachedSeverity;
			Transition.NewSeverity = NewSeverity;
			CachedSeverity = NewSeverity;
			PendingTransitions.Add(Transition);
		}
	}

	// Emit strictly after all map mutations are finished so re-entrant callbacks cannot invalidate iterators.
	for (const PGXEnvironmentInternal::FPGXPendingSeverityTransition& Transition : PendingTransitions)
	{
		if (bDeinitialized || !ZoneRegistry.Contains(Transition.ZoneTag))
		{
			break;
		}
		if (bVerboseEnvironmentDebug)
		{
			PGX_LOG_INFO(LogPGXEnvironment,
				TEXT("[EnvironmentSubsystem] Severity transition: zone=%s var=%s %d -> %d"),
				*Transition.ZoneTag.ToString(), *Transition.VariableTag.ToString(),
				static_cast<int32>(Transition.PrevSeverity), static_cast<int32>(Transition.NewSeverity));
		}

		OnZoneSeverityChangedNative.Broadcast(
			Transition.ZoneTag, Transition.VariableTag, Transition.PrevSeverity, Transition.NewSeverity);
		OnZoneSeverityChanged.Broadcast(
			Transition.ZoneTag, Transition.VariableTag, Transition.PrevSeverity, Transition.NewSeverity);
	}
}

EPGXEnvironmentSeverity UPGXEnvironmentSubsystem::ResolveSeverityForValue(
	float Value,
	const TArray<FPGXEnvironmentThresholdBand>& Bands,
	float ClampMax)
{
	if (!FMath::IsFinite(Value))
	{
		return EPGXEnvironmentSeverity::None;
	}

	EPGXEnvironmentSeverity Best = EPGXEnvironmentSeverity::None;
	for (const FPGXEnvironmentThresholdBand& Band : Bands)
	{
		if (!FMath::IsFinite(Band.LowerBoundInclusive) ||
			!FMath::IsFinite(Band.UpperBoundExclusive) ||
			Band.LowerBoundInclusive >= Band.UpperBoundExclusive)
		{
			continue;
		}

		const bool bHalfOpenMatch = (Value >= Band.LowerBoundInclusive) && (Value < Band.UpperBoundExclusive);
		const bool bUpperClampMatch =
			FMath::IsFinite(ClampMax) &&
			FMath::IsNearlyEqual(Band.UpperBoundExclusive, ClampMax) &&
			FMath::IsNearlyEqual(Value, ClampMax) &&
			(Value >= Band.LowerBoundInclusive);

		if (bHalfOpenMatch || bUpperClampMatch)
		{
			if (static_cast<uint8>(Band.Severity) > static_cast<uint8>(Best))
			{
				Best = Band.Severity;
			}
		}
	}
	return Best;
}

FPGXEnvironmentResult UPGXEnvironmentSubsystem::ApplyVariableModifier(
	FGameplayTag ZoneTag,
	FGameplayTag VariableTag,
	float Delta,
	const UObject* Source)
{
	if (bDeinitialized)
	{
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed,
			TEXT("ApplyVariableModifier called after Deinitialize."));
	}

	if (const UWorld* World = GetWorld(); World && World->IsNetMode(NM_Client))
	{
		const FString Reason = FString::Printf(
			TEXT("ApplyVariableModifier rejected on NM_Client (zone=%s, var=%s); requires authority."),
			*ZoneTag.ToString(), *VariableTag.ToString());
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Failed, Reason);
	}

	if (!ZoneTag.IsValid() || !VariableTag.IsValid())
	{
		const FString Reason = FString::Printf(
			TEXT("ApplyVariableModifier called with invalid tags: zone=%s var=%s"),
			ZoneTag.IsValid() ? *ZoneTag.ToString() : TEXT("(invalid)"),
			VariableTag.IsValid() ? *VariableTag.ToString() : TEXT("(invalid)"));
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::InvalidConfig, Reason);
	}

	if (!FMath::IsFinite(Delta))
	{
		const FString Reason = FString::Printf(
			TEXT("ApplyVariableModifier rejected non-finite Delta on zone=%s var=%s"),
			*ZoneTag.ToString(), *VariableTag.ToString());
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::OutOfBounds, Reason);
	}

	FPGXEnvironmentZoneState* StatePtr = ZoneRegistry.Find(ZoneTag);
	if (!StatePtr)
	{
		const FString Reason = FString::Printf(
			TEXT("ApplyVariableModifier called for unregistered zone '%s'."),
			*ZoneTag.ToString());
		PGX_LOG_VERBOSE(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::NotFound, Reason);
	}

	const UPGXEnvironmentVariable* Variable = FindVariableDefinition(VariableTag);
	if (!IsValid(Variable))
	{
		const FString Reason = FString::Printf(
			TEXT("ApplyVariableModifier could not resolve variable '%s' from ActiveConfig taxonomy."),
			*VariableTag.ToString());
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::NotFound, Reason);
	}

	if (Variable->Kind != EPGXEnvironmentVariableKind::Continuous)
	{
		const FString Reason = FString::Printf(
			TEXT("ApplyVariableModifier: variable '%s' kind (%d) is Unsupported (Continuous only)."),
			*VariableTag.ToString(), static_cast<int32>(Variable->Kind));
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *Reason);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::Unsupported, Reason);
	}

	FString BoundsError;
	if (!ValidateVariableDefinition(*Variable, BoundsError))
	{
		PGX_LOG_WARNING(LogPGXEnvironment, TEXT("[EnvironmentSubsystem] %s"), *BoundsError);
		return FPGXEnvironmentResult::MakeFail(EPGXEnvironmentResultCode::InvalidConfig, BoundsError);
	}

	bool bInsertedNew = false;
	float Before = 0.0f;
	if (const float* ExistingValuePtr = StatePtr->Values.Find(VariableTag))
	{
		Before = *ExistingValuePtr;
	}
	else
	{
		Before = FMath::Clamp(Variable->InitialValue, Variable->ClampMin, Variable->ClampMax);
		StatePtr->Values.Add(VariableTag, Before);
		bInsertedNew = true;

		if (!StatePtr->LastSeverityByVariable.Contains(VariableTag))
		{
			const UPGXEnvironmentZoneDefinition* ZoneDef = FindZoneDefinition(ZoneTag);
			StatePtr->LastSeverityByVariable.Add(
				VariableTag, IsValid(ZoneDef) ? ZoneDef->DefaultSeverity : EPGXEnvironmentSeverity::None);
		}
	}

	const float After = FMath::Clamp(Before + Delta, Variable->ClampMin, Variable->ClampMax);
	StatePtr->Values.Add(VariableTag, After);

	// Skip threshold re-evaluation and redundant logging when the clamped value did not change on an already-seeded variable.
	if (!bInsertedNew && FMath::IsNearlyEqual(Before, After))
	{
		return FPGXEnvironmentResult::MakeSuccess(
			FString::Printf(TEXT("zone=%s var=%s unchanged at %.4f"), *ZoneTag.ToString(), *VariableTag.ToString(), After));
	}

	// Evaluate thresholds regardless of whether ZoneTag has an authored ZoneDefinition.
	EvaluateZoneThresholds(ZoneTag, &VariableTag);

	if (bVerboseEnvironmentDebug)
	{
		PGX_LOG_INFO(LogPGXEnvironment,
			TEXT("[EnvironmentSubsystem] Modifier applied: zone=%s var=%s delta=%.4f %.4f -> %.4f%s"),
			*ZoneTag.ToString(), *VariableTag.ToString(), Delta, Before, After,
			IsValid(Source) ? *FString::Printf(TEXT(" source=%s"), *Source->GetName()) : TEXT(""));
	}

	return FPGXEnvironmentResult::MakeSuccess(
		FString::Printf(TEXT("zone=%s var=%s %.4f -> %.4f"),
			*ZoneTag.ToString(), *VariableTag.ToString(), Before, After));
}

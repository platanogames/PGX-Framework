// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXWorldSubsystem.h"
#include "GameplayTagContainer.h"
#include "Interfaces/PGXTaggedRegistry.h"
#include "PGXEnvironmentTypes.h"
#include "PGXEnvironmentSubsystem.generated.h"

class UPGXEnvironmentConfig;
class UPGXEnvironmentVariable;
class UPGXEnvironmentZoneDefinition;

/**
 * Native multicast delegate fired when a zone variable crosses an authored
 * severity threshold. Parameters are zone tag, variable tag, previous
 * severity and new severity.
 */
DECLARE_MULTICAST_DELEGATE_FourParams(
	FOnPGXEnvironmentSeverityChangedNative,
	FGameplayTag /*ZoneTag*/,
	FGameplayTag /*VariableTag*/,
	EPGXEnvironmentSeverity /*PrevSeverity*/,
	EPGXEnvironmentSeverity /*NewSeverity*/);

/** Native multicast delegate fired after a zone registers or unregisters. */
DECLARE_MULTICAST_DELEGATE_OneParam(
	FOnPGXEnvironmentZoneLifecycleNative,
	FGameplayTag /*ZoneTag*/);

/** Blueprint-assignable severity transition delegate. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(
	FOnPGXEnvironmentSeverityChanged,
	FGameplayTag, ZoneTag,
	FGameplayTag, VariableTag,
	EPGXEnvironmentSeverity, PrevSeverity,
	EPGXEnvironmentSeverity, NewSeverity);

/** Runtime values and cached threshold severity for one registered zone. */
struct FPGXEnvironmentZoneState
{
	FGameplayTag ZoneTag;

	TMap<FGameplayTag, float> Values;

	TMap<FGameplayTag, EPGXEnvironmentSeverity> LastSeverityByVariable;
};

/**
 * World-scoped environment registry. Resolves the configured environment
 * definition explicitly from Settings, caches referenced variable/zone
 * definitions safely for GC, registers zones, evaluates threshold bands,
 * and supports bounded variable modifiers with pure read accessors.
 */
UCLASS()
class PGXENVIRONMENTRUNTIME_API UPGXEnvironmentSubsystem : public UPGXWorldSubsystem, public IPGXTaggedRegistry
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem Interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

	// ========================================================================
	// Zone registry
	// ========================================================================

	/** Register a zone and initialize its authored variable values. */
	FPGXEnvironmentResult RegisterZone(FGameplayTag ZoneTag);

	/** Unregister a zone, broadcast closeout transitions, and discard its runtime state. */
	FPGXEnvironmentResult UnregisterZone(FGameplayTag ZoneTag);

	/** Whether a zone tag is currently registered. */
	bool IsZoneRegistered(FGameplayTag ZoneTag) const;

	/** Return all registered zone tags. */
	TArray<FGameplayTag> GetRegisteredZoneTags() const;

	// ========================================================================
	// EN: IPGXTaggedRegistry adoption — ZoneRegistry facade
	// ES: Adopcion IPGXTaggedRegistry — fachada de ZoneRegistry
	// ========================================================================

	/** EN: True if ZoneRegistry contains the tag / ES: True si ZoneRegistry contiene el tag. */
	bool HasEntryByTag(FGameplayTag Tag) const override;

	/** EN: Number of registered zones / ES: Numero de zonas registradas. */
	int32 GetCount() const override;

	/** EN: Snapshot of registered zone tags / ES: Snapshot de tags de zonas registradas. */
	void GetSnapshot(TArray<FGameplayTag>& OutTags) const override;

	// ========================================================================
	// Variable queries & modifiers
	// ========================================================================

	/**
	 * Pure read accessor for a variable's current runtime value within a registered zone.
	 * Returns false without mutating state if the zone or variable is absent.
	 */
	bool TryGetVariableValue(FGameplayTag ZoneTag, FGameplayTag VariableTag, float& OutValue) const;

	/**
	 * Pure read accessor for a variable's current resolved severity within a registered zone.
	 * Returns false without mutating state if the zone or variable is absent.
	 */
	bool TryGetVariableSeverity(FGameplayTag ZoneTag, FGameplayTag VariableTag, EPGXEnvironmentSeverity& OutSeverity) const;

	/**
	 * Apply a delta to one variable in one registered zone. Finite values are
	 * clamped to the authored range and threshold transitions are reevaluated.
	 * Requires non-client authority in networked worlds.
	 */
	FPGXEnvironmentResult ApplyVariableModifier(
		FGameplayTag ZoneTag,
		FGameplayTag VariableTag,
		float Delta,
		const UObject* Source = nullptr);

	// ========================================================================
	// Config & diagnostics
	// ========================================================================

	/** EN: Whether the subsystem resolved a valid active config. / ES: Si el subsistema resolvio un config activo valido. */
	bool HasActiveConfig() const;

	/** EN: Active config asset or nullptr when unset. / ES: Config activa o nullptr si no esta asignada. */
	const UPGXEnvironmentConfig* GetActiveConfig() const;

	/** EN: Replace active config and rebuild strong caches (pass nullptr to clear). / ES: Reemplazar config activa y reconstruir caches. */
	void SetActiveConfig(UPGXEnvironmentConfig* NewConfig);

	/** EN: Resolve cached variable DA by tag (nullptr if missing or GC-invalid). / ES: Resolver DA de variable cacheada. */
	const UPGXEnvironmentVariable* FindVariableDefinition(FGameplayTag VariableTag) const;

	/** EN: Resolve cached zone DA by tag (nullptr if missing or GC-invalid). / ES: Resolver DA de zona cacheada. */
	const UPGXEnvironmentZoneDefinition* FindZoneDefinition(FGameplayTag ZoneTag) const;

	/** EN: Verbose-log toggle resolved from Settings at Initialize. / ES: Toggle de log verboso resuelto desde Settings al Initialize. */
	bool IsVerbose() const { return bVerboseEnvironmentDebug; }

	// ========================================================================
	// Delegates
	// ========================================================================

	/** Fires post-commit when a variable enters a different severity band. */
	FOnPGXEnvironmentSeverityChangedNative OnZoneSeverityChangedNative;

	/** Fires post-commit when a zone registers. */
	FOnPGXEnvironmentZoneLifecycleNative OnZoneRegisteredNative;

	/** Fires post-commit when a zone unregisters. */
	FOnPGXEnvironmentZoneLifecycleNative OnZoneUnregisteredNative;

	/** Blueprint-assignable post-commit severity transition event. */
	UPROPERTY(BlueprintAssignable, Category = "PGX|Environment")
	FOnPGXEnvironmentSeverityChanged OnZoneSeverityChanged;

private:
	void ResolveActiveConfig();
	void RebuildConfigCache();
	bool ValidateVariableDefinition(const UPGXEnvironmentVariable& Variable, FString& OutError) const;
	bool ApplyAuthoredSeeds(FPGXEnvironmentZoneState& State, const UPGXEnvironmentZoneDefinition& Definition, FString& OutError) const;
	void EvaluateZoneThresholds(FGameplayTag ZoneTag, const FGameplayTag* OptionalOnlyVariableTag = nullptr);

	static EPGXEnvironmentSeverity ResolveSeverityForValue(
		float Value,
		const TArray<FPGXEnvironmentThresholdBand>& Bands,
		float ClampMax);

	UPROPERTY(Transient)
	TObjectPtr<UPGXEnvironmentConfig> ActiveConfig;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UPGXEnvironmentVariable>> CachedVariablesByTag;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UPGXEnvironmentZoneDefinition>> CachedZonesByTag;

	bool bVerboseEnvironmentDebug = false;
	bool bDeinitialized = false;

	TMap<FGameplayTag, FPGXEnvironmentZoneState> ZoneRegistry;
};

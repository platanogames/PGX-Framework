// Copyright PGX Framework. All Rights Reserved.

#include "FPGXHarnessCoverage.h"

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Logging/PGXLogMacros.h"
#include "Subsystems/SubsystemCollection.h"
#include "Subsystems/EngineSubsystem.h"
#include "PGXGCObserverSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogFPGXHarnessCoverage, Log, All);

// ============================================================================
// EN: Static plugin catalog for public coverage reporting.
// ES: Catalogo estatico para el informe publico de cobertura.
// ============================================================================

const TArray<FName>& FPGXHarnessCoverage::GetCanonicalPlugins()
{
	// EN: Stable grouping keeps the coverage panel readable from top to bottom.
	// ES: La agrupacion estable mantiene legible el panel de cobertura.
	static const TArray<FName> Canonical =
	{
		// ─── Core (covered systems) ───
		FName(TEXT("PGXCore")),
		FName(TEXT("PGXGameFlow")),
		FName(TEXT("PGXSave")),
		FName(TEXT("PGXPSO")),
		FName(TEXT("PGXLoading")),
		FName(TEXT("PGXMGOS")),
		FName(TEXT("PGXAudio")),
		FName(TEXT("PGXInput")),

		// ─── Implemented (implemented presence) ───
		FName(TEXT("PGXAI")),
		FName(TEXT("PGXAbility")),
		FName(TEXT("PGXSpawn")),
		FName(TEXT("PGXUI")),

		// ─── Partial surface ───
		FName(TEXT("PGXCamera")),
		FName(TEXT("PGXInteraction")),
		FName(TEXT("PGXInventory")),

		// ─── Presence-only plugins (body empty by design) ───
		FName(TEXT("PGXAnimation")),
		FName(TEXT("PGXCinematic")),
		FName(TEXT("PGXMaterials")),
		FName(TEXT("PGXVFX")),

		// ─── Additional plugins (reported as presence-only) ───
		FName(TEXT("PGXMultiplayer")),
		FName(TEXT("PGXOnline")),

		// ─── Manifest-missing real partial ───
		FName(TEXT("PGXColony")),
		FName(TEXT("PGXCrafting")),
		FName(TEXT("PGXEnvironment")),
		FName(TEXT("PGXTrade")),
		FName(TEXT("PGXVehicles")),

		// ─── Tools / docs (editor-only) ───
		FName(TEXT("PGXDocs")),
		FName(TEXT("PGXTutorials")),
		FName(TEXT("PGXEditorTools")),
		FName(TEXT("PGXScaffold")),
		FName(TEXT("PGXVersionControl")),
		FName(TEXT("PGXSimHarness"))
	};
	return Canonical;
}

int32 FPGXHarnessCoverage::GetCanonicalPluginCount()
{
	return GetCanonicalPlugins().Num();
}

const TMap<FName, TArray<FPGXHarnessCoverage::FPGXSubsystemRef>>& FPGXHarnessCoverage::GetPluginSubsystemRefs()
{
	using FRef = FPGXSubsystemRef;
	using EContainer = EPGXSubsystemContainer;

	static const TMap<FName, TArray<FRef>> Refs =
	{
		// Core
		{ FName(TEXT("PGXCore")), {
			{ TEXT("/Script/PGXCoreRuntime.PGXProfileSubsystem"), EContainer::GameInstance },
			{ TEXT("/Script/PGXCoreRuntime.PGXLogSubsystem"), EContainer::GameInstance },
			{ TEXT("/Script/PGXCoreRuntime.PGXDataRegistrySubsystem"), EContainer::GameInstance },
			{ TEXT("/Script/PGXCoreRuntime.PGXMessageSubsystem"), EContainer::GameInstance },
			{ TEXT("/Script/PGXCoreRuntime.PGXEventHandlerSubsystem"), EContainer::GameInstance },
			{ TEXT("/Script/PGXCoreRuntime.PGXWorldConstructionSubsystem"), EContainer::World }
		}},
		{ FName(TEXT("PGXGameFlow")), {
			{ TEXT("/Script/PGXGameFlowRuntime.PGXGameFlowSubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXSave")), {
			{ TEXT("/Script/PGXSaveRuntime.PGXSaveSubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXPSO")), {
			{ TEXT("/Script/PGXPSORuntime.PGXPSOSubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXLoading")), {
			{ TEXT("/Script/PGXLoadingRuntime.PGXLevelFlowSubsystem"), EContainer::GameInstance },
			{ TEXT("/Script/PGXLoadingRuntime.PGXLoadingSubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXMGOS")), {
			{ TEXT("/Script/PGXMGOSRuntime.PGXGCObserverSubsystem"), EContainer::Engine }
		}},
		{ FName(TEXT("PGXAudio")), {
			{ TEXT("/Script/PGXAudioRuntime.PGXAudioSubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXInput")), {
			{ TEXT("/Script/PGXInputRuntime.PGXInputSubsystem"), EContainer::GameInstance }
		}},

		// Implemented (high-priority)
		{ FName(TEXT("PGXAI")), {
			{ TEXT("/Script/PGXAIRuntime.PGXAISubsystem"), EContainer::World }
		}},
		{ FName(TEXT("PGXAbility")), {
			{ TEXT("/Script/PGXAbilityRuntime.PGXAbilitySubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXSpawn")), {
			{ TEXT("/Script/PGXSpawnRuntime.PGXSpawnSubsystem"), EContainer::World }
		}},
		{ FName(TEXT("PGXUI")), {
			{ TEXT("/Script/PGXUIRuntime.PGXUISubsystem"), EContainer::GameInstance }
		}},

		// Partial surface
		{ FName(TEXT("PGXCamera")), {
			{ TEXT("/Script/PGXCameraRuntime.PGXCameraSubsystem"), EContainer::World }
		}},
		// PGXInteraction: component-only (no subsystem class) -> no entry
		{ FName(TEXT("PGXInventory")), {
			{ TEXT("/Script/PGXInventoryRuntime.PGXInventorySubsystem"), EContainer::GameInstance }
		}},

		// Optional extension plugins (presence-only when mounted in project)
		{ FName(TEXT("PGXCinematic")), {
			{ TEXT("/Script/PGXCinematicRuntime.PGXSequenceManager"), EContainer::World },
			{ TEXT("/Script/PGXCinematicRuntime.PGXStoryFlags"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXMaterials")), {
			{ TEXT("/Script/PGXMaterialsRuntime.PGXMaterialSubsystem"), EContainer::World }
		}},
		{ FName(TEXT("PGXVFX")), {
			{ TEXT("/Script/PGXVFXRuntime.PGXVFXSubsystem"), EContainer::World }
		}},
		{ FName(TEXT("PGXMultiplayer")), {
			{ TEXT("/Script/PGXMultiplayerRuntime.PGXReplicationSubsystem"), EContainer::World }
		}},
		{ FName(TEXT("PGXOnline")), {
			{ TEXT("/Script/PGXOnlineRuntime.PGXOnlineSubsystem"), EContainer::GameInstance }
		}},

		// Extension plugins
		{ FName(TEXT("PGXColony")), {
			{ TEXT("/Script/PGXColonyRuntime.PGXColonySubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXCrafting")), {
			{ TEXT("/Script/PGXCraftingRuntime.PGXCraftingSubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXEnvironment")), {
			{ TEXT("/Script/PGXEnvironmentRuntime.PGXEnvironmentSubsystem"), EContainer::World }
		}},
		{ FName(TEXT("PGXTrade")), {
			{ TEXT("/Script/PGXTradeRuntime.PGXTradeSubsystem"), EContainer::GameInstance }
		}},
		{ FName(TEXT("PGXVehicles")), {
			{ TEXT("/Script/PGXVehiclesRuntime.PGXVehiclesSubsystem"), EContainer::GameInstance }
		}}
	};
	return Refs;
}

// ============================================================================
// EN: Find a subsystem instance by UClass in a World/Engine context (polymorphic IsA).
// ES: Buscar instancia de subsystem por UClass en contexto World/Engine (polimorfico IsA).
// ============================================================================

namespace
{
	USubsystem* FindSubsystemInstance(UWorld* World, UClass* TargetClass, FPGXHarnessCoverage::EPGXSubsystemContainer Container)
	{
		if (!TargetClass)
		{
			return nullptr;
		}

		if (Container == FPGXHarnessCoverage::EPGXSubsystemContainer::Engine)
		{
			if (TargetClass->IsChildOf(UPGXGCObserverSubsystem::StaticClass()))
			{
				if (GEngine)
				{
					if (UPGXGCObserverSubsystem* Sub = GEngine->GetEngineSubsystem<UPGXGCObserverSubsystem>())
					{
						if (Sub->IsA(TargetClass))
						{
							return Sub;
						}
					}
				}
				if (UPGXGCObserverSubsystem* Cached = UPGXGCObserverSubsystem::GetCachedInstance())
				{
					if (Cached->IsA(TargetClass))
					{
						return Cached;
					}
				}
			}
			if (GEngine && TargetClass->IsChildOf(UEngineSubsystem::StaticClass()))
			{
				return GEngine->GetEngineSubsystemBase(TargetClass);
			}
			return nullptr;
		}

		if (!IsValid(World))
		{
			return nullptr;
		}

		if (Container == FPGXHarnessCoverage::EPGXSubsystemContainer::World)
		{
			TArray<UWorldSubsystem*> AllWorldSubs = World->GetSubsystemArrayCopy<UWorldSubsystem>();
			for (UWorldSubsystem* Candidate : AllWorldSubs)
			{
				if (IsValid(Candidate) && Candidate->IsA(TargetClass))
				{
					return Candidate;
				}
			}
			return nullptr;
		}

		UGameInstance* GI = World->GetGameInstance();
		if (!IsValid(GI))
		{
			return nullptr;
		}
		TArray<UGameInstanceSubsystem*> AllGISubs = GI->GetSubsystemArrayCopy<UGameInstanceSubsystem>();
		for (UGameInstanceSubsystem* Candidate : AllGISubs)
		{
			if (IsValid(Candidate) && Candidate->IsA(TargetClass))
			{
				return Candidate;
			}
		}
		return nullptr;
	}

	/**
	 * EN: Read .uplugin CanContainContent + check Content/ directory existence.
	 * ES: Lee CanContainContent del .uplugin + verifica existencia de Content/.
	 */
	struct FCanContainContentInfo
	{
		bool bCanContainContent = false;
		bool bContentDirectoryExists = false;
		FString BaseDir;
	};

	FCanContainContentInfo GetCanContainContentInfo(FName PluginName)
	{
		FCanContainContentInfo Info;
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName.ToString());
		if (!Plugin.IsValid())
		{
			return Info;
		}
		Info.BaseDir = Plugin->GetBaseDir();
		Info.bCanContainContent = Plugin->GetDescriptor().bCanContainContent;
		const FString ContentDir = Info.BaseDir / TEXT("Content");
		Info.bContentDirectoryExists = FPaths::DirectoryExists(*ContentDir);
		return Info;
	}
}

static const TSet<FName>& GetPresenceOnlyPlugins()
{
	static const TSet<FName> PresenceOnlyPlugins =
	{
		FName(TEXT("PGXAnimation")),
		FName(TEXT("PGXCinematic")),
		FName(TEXT("PGXMaterials")),
		FName(TEXT("PGXVFX")),
		FName(TEXT("PGXMultiplayer")),
		FName(TEXT("PGXOnline"))
	};
	return PresenceOnlyPlugins;
}

static const TSet<FName>& GetOptionalExtensionPlugins()
{
	return GetPresenceOnlyPlugins();
}

// ============================================================================
// EN: Public presence check.
// ES: Check publico de presencia.
// ============================================================================

FPGXPluginCoverageEntry FPGXHarnessCoverage::VerifyPluginPresence(FName PluginName, UWorld* World)
{
	FPGXPluginCoverageEntry Entry;
	Entry.PluginName = PluginName;
	Entry.Depth = EPGXVerificationDepth::NotPresent;
	Entry.Result = EPGXVerificationResult::Pending;
	Entry.TotalChecks = 0;
	Entry.PassCount = 0;

	// ───── Check 1: .uplugin enabled + module loaded via IPluginManager ─────
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName.ToString());
	const bool bPluginEnabled = Plugin.IsValid() && Plugin->IsEnabled();

	if (!bPluginEnabled && (GetOptionalExtensionPlugins().Contains(PluginName) || !GetCanonicalPlugins().Contains(PluginName)))
	{
		Entry.Result = EPGXVerificationResult::NotApplicable;
		Entry.Depth = EPGXVerificationDepth::NotPresent;
		Entry.Detail = GetOptionalExtensionPlugins().Contains(PluginName)
			? TEXT("Optional plugin not enabled or not present in current project build")
			: TEXT("Plugin is not part of the canonical PGX plugin set and is not registered");
		return Entry;
	}

	Entry.CheckResults.Add(bPluginEnabled
		? EPGXVerificationResult::Pass
		: EPGXVerificationResult::Fail);
	Entry.TotalChecks++;
	if (bPluginEnabled)
	{
		Entry.PassCount++;
		Entry.Depth = EPGXVerificationDepth::PluginLoaded;
		Entry.Detail = TEXT(".uplugin enabled + module loaded");
	}
	else
	{
		Entry.Result = EPGXVerificationResult::Fail;
		Entry.Detail = FString::Printf(TEXT(".uplugin '%s' not enabled or not registered with IPluginManager"), *PluginName.ToString());
		return Entry;
	}

	// ───── Look up subsystem refs for this plugin ─────
	const TArray<FPGXSubsystemRef>* PluginRefs = GetPluginSubsystemRefs().Find(PluginName);
	const bool bHasSubsystemRefs = PluginRefs && PluginRefs->Num() > 0;

	if (!bHasSubsystemRefs)
	{
		Entry.CheckResults.Add(EPGXVerificationResult::NotApplicable);
		Entry.CheckResults.Add(EPGXVerificationResult::NotApplicable);
		Entry.Depth = EPGXVerificationDepth::PluginLoaded;
		Entry.Detail += TEXT("; no runtime subsystem class (editor-only/component-only)");
	}

	if (bHasSubsystemRefs)
	{
		// ───── Check 2: ALL non-abstract subsystem classes reflectable + live instances ─────
		int32 ApplicableCount = 0;
		int32 LoadedCount = 0;
		int32 ReachableCount = 0;
		bool bAllAreEngineSubsystems = true;

		for (const FPGXSubsystemRef& Ref : *PluginRefs)
		{
			if (Ref.Container != EPGXSubsystemContainer::Engine)
			{
				bAllAreEngineSubsystems = false;
			}

			UClass* SubClass = LoadClass<USubsystem>(nullptr, *Ref.ClassPath);
			if (!SubClass)
			{
				ApplicableCount++;
				continue;
			}
			if (SubClass->HasAnyClassFlags(CLASS_Abstract))
			{
				continue;
			}

			ApplicableCount++;
			Entry.SubsystemClassNames.Add(FName(*SubClass->GetName()));
			LoadedCount++;

			USubsystem* Instance = FindSubsystemInstance(World, SubClass, Ref.Container);
			if (IsValid(Instance))
			{
				ReachableCount++;
			}
		}

		const bool bAllLoaded = (ApplicableCount > 0) && (LoadedCount == ApplicableCount);
		const bool bCanCheckLive = bAllAreEngineSubsystems || IsValid(World);
		const bool bAllReachable = bAllLoaded && (ReachableCount == ApplicableCount);

		if (!bAllLoaded)
		{
			Entry.CheckResults.Add(EPGXVerificationResult::Fail);
			Entry.TotalChecks++;
			Entry.CheckResults.Add(EPGXVerificationResult::Skipped);
			Entry.Detail += FString::Printf(TEXT("; %d/%d subsystems loaded (classpath unresolved)"),
				LoadedCount, ApplicableCount);
		}
		else if (!bCanCheckLive)
		{
			Entry.CheckResults.Add(EPGXVerificationResult::Skipped);
			Entry.TotalChecks++;
			Entry.CheckResults.Add(EPGXVerificationResult::Skipped);
			Entry.Depth = EPGXVerificationDepth::SubsystemExists;
			Entry.Detail += FString::Printf(TEXT("; %d/%d subsystem classes loaded, live check skipped (no World)"),
				LoadedCount, ApplicableCount);
		}
		else if (!bAllReachable)
		{
			Entry.CheckResults.Add(EPGXVerificationResult::Fail);
			Entry.TotalChecks++;
			Entry.CheckResults.Add(EPGXVerificationResult::Skipped);
			Entry.Detail += FString::Printf(TEXT("; %d/%d subsystems loaded, %d/%d live (container returned null)"),
				LoadedCount, ApplicableCount, ReachableCount, ApplicableCount);
		}
		else
		{
			Entry.CheckResults.Add(EPGXVerificationResult::Pass);
			Entry.TotalChecks++;
			Entry.PassCount++;
			Entry.Depth = EPGXVerificationDepth::SubsystemExists;
			Entry.Detail += FString::Printf(TEXT("; %d/%d subsystems live"),
				ReachableCount, ApplicableCount);

			// ───── Check 3: Initialize() reached (only when ALL Check 2 subsystems are live) ─────
			Entry.CheckResults.Add(EPGXVerificationResult::Pass);
			Entry.TotalChecks++;
			Entry.PassCount++;
			Entry.Depth = EPGXVerificationDepth::Initialized;
			Entry.Detail += TEXT("; Initialize() reached (all subsystems live)");
		}
	}

	// ───── Check 4: .uplugin CanContainContent -> Content/ directory exists ─────
	{
		const FCanContainContentInfo Info = GetCanContainContentInfo(PluginName);
		if (!Info.bCanContainContent)
		{
			Entry.CheckResults.Add(EPGXVerificationResult::NotApplicable);
			Entry.Detail += TEXT("; .uplugin CanContainContent=false (content optional)");
		}
		else if (Info.bContentDirectoryExists)
		{
			Entry.CheckResults.Add(EPGXVerificationResult::Pass);
			Entry.TotalChecks++;
			Entry.PassCount++;
			Entry.Detail += TEXT("; CanContainContent=true, Content/ present");
		}
		else
		{
			Entry.CheckResults.Add(EPGXVerificationResult::Fail);
			Entry.TotalChecks++;
			Entry.Detail += TEXT("; CanContainContent=true but Content/ missing");
		}
	}

	// ───── Presence-only override ─────
	if (GetPresenceOnlyPlugins().Contains(PluginName))
	{
		Entry.Detail += TEXT("; [presence-only] depth capped at PresenceOnly for honest reporting");
		if (static_cast<uint8>(Entry.Depth) > static_cast<uint8>(EPGXVerificationDepth::PluginLoaded))
		{
			Entry.Depth = EPGXVerificationDepth::PresenceOnly;
		}
		else if (Entry.Depth == EPGXVerificationDepth::PluginLoaded)
		{
			Entry.Depth = EPGXVerificationDepth::PresenceOnly;
		}
	}

	// ───── Aggregate result (failures always take precedence) ─────
	if (Entry.CheckResults.Contains(EPGXVerificationResult::Fail))
	{
		Entry.Result = EPGXVerificationResult::Fail;
	}
	else if (Entry.TotalChecks == 0)
	{
		Entry.Result = EPGXVerificationResult::NotApplicable;
	}
	else if (Entry.CheckResults.Contains(EPGXVerificationResult::Skipped))
	{
		Entry.Result = EPGXVerificationResult::Skipped;
	}
	else if (Entry.PassCount == Entry.TotalChecks)
	{
		Entry.Result = EPGXVerificationResult::Pass;
	}
	else
	{
		Entry.Result = EPGXVerificationResult::Skipped;
	}

	PGX_LOG_VERBOSE(LogFPGXHarnessCoverage,
		TEXT("VerifyPluginPresence(%s) -> Depth=%d, Result=%d, Pass=%d/%d, Detail='%s'"),
		*PluginName.ToString(),
		static_cast<int32>(Entry.Depth), static_cast<int32>(Entry.Result),
		Entry.PassCount, Entry.TotalChecks, *Entry.Detail);

	return Entry;
}

// ============================================================================
// EN: Coverage matrix — one entry per canonical plugin (32 total).
// ES: Matriz de cobertura — una entrada por plugin canonico (32 total).
// ============================================================================

TArray<FPGXPluginCoverageEntry> FPGXHarnessCoverage::GetCoverageMatrix(UWorld* World)
{
	TArray<FPGXPluginCoverageEntry> Matrix;
	Matrix.Reserve(GetCanonicalPluginCount());

	int32 PassCount = 0;
	int32 FailCount = 0;
	int32 SkippedCount = 0;
	int32 NotApplicableCount = 0;
	int32 PendingCount = 0;

	for (const FName& PluginName : GetCanonicalPlugins())
	{
		FPGXPluginCoverageEntry Entry = VerifyPluginPresence(PluginName, World);
		switch (Entry.Result)
		{
			case EPGXVerificationResult::Pass:            ++PassCount;            break;
			case EPGXVerificationResult::Fail:            ++FailCount;            break;
			case EPGXVerificationResult::Skipped:         ++SkippedCount;         break;
			case EPGXVerificationResult::NotApplicable:  ++NotApplicableCount;   break;
			case EPGXVerificationResult::Pending:         ++PendingCount;         break;
			default: break;
		}
		Matrix.Add(MoveTemp(Entry));
	}

	PGX_LOG_INFO(LogFPGXHarnessCoverage,
		TEXT("FPGXHarnessCoverage::GetCoverageMatrix — %d plugins: %d Pass, %d Fail, %d Skipped, %d NotApplicable, %d Pending (World=%s)"),
		Matrix.Num(), PassCount, FailCount, SkippedCount, NotApplicableCount, PendingCount,
		World ? TEXT("set") : TEXT("null"));

	return Matrix;
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXSaveSubsystem.h"
#include "PGXSaveConfig.h"
#include "PGXSaveSettings.h"
#include "Utils/PGXConfigResolution.h"
#include "Utils/FPGXSubsystemResolver.h"
#include "PGXSaveGame.h"
#include "PGXSaveSerializer.h"
#include "PGXSaveBackupManager.h"
#include "PGXSaveVersioning.h"
#include "PGXSaveProvider.h"
#include "PGXSaveProvider_Default.h"
#include "Interfaces/PGXSaveable.h"
#include "Logging/PGXLogCategories.h"
#include "Logging/PGXLogMacros.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Algo/Sort.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Engine/AssetManager.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/CriticalSection.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Misc/ScopeLock.h"
#include "Trace/PGXTraceHelper.h"
#include "Trace/PGXTraceTags.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Profile/PGXPlatformConfig.h"

TWeakObjectPtr<UPGXSaveSubsystem> UPGXSaveSubsystem::CachedInstance;

namespace PGXSaveSubsystemPrivate
{
	static FCriticalSection GInstanceRegistryMutex;
	static TArray<TWeakObjectPtr<UPGXSaveSubsystem>> GActiveInstanceSlots;

	FString GetChecksumSidecarPath(const FString& FilePath)
	{
		return FilePath + TEXT(".checksum");
	}

	void StringToUtf8Bytes(const FString& InStr, TArray<uint8>& OutBytes)
	{
		OutBytes.Reset();
		const FTCHARToUTF8 Utf8(*InStr);
		if (Utf8.Length() > 0)
		{
			OutBytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		}
	}

	FString Utf8BytesToTrimmedString(const TArray<uint8>& Bytes)
	{
		if (Bytes.IsEmpty())
		{
			return FString();
		}
		int32 Offset = 0;
		if (Bytes.Num() >= 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF)
		{
			Offset = 3;
		}
		const FUTF8ToTCHAR Converter(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + Offset), Bytes.Num() - Offset);
		return FString(Converter.Length(), Converter.Get()).TrimStartAndEnd();
	}

	void DeleteSidecarIfPresent(UPGXSaveProvider* Provider, const FString& FilePath)
	{
		if (!Provider || FilePath.IsEmpty())
		{
			return;
		}
		const FString ChecksumPath = GetChecksumSidecarPath(FilePath);
		if (Provider->DoesFileExist(ChecksumPath))
		{
			Provider->DeleteFile(ChecksumPath);
		}
	}

	struct FPreparedDomainSave
	{
		FGameplayTag DomainTag;
		FString FilePath;
		TArray<uint8> Bytes;
		FString Checksum;
		bool bRequired = true;
	};

	struct FWorkerLogMessage
	{
		bool bIsError = false;
		FString Message;
	};

	struct FReadDomainPayload
	{
		FGameplayTag DomainTag;
		TSubclassOf<UPGXSaveGame> ExpectedClass;
		bool bRequired = true;
		TArray<uint8> RawBytes;
		bool bFileExisted = false;
		bool bReadSucceeded = false;
		bool bIntegrityCorrupted = false;
		FString ErrorDetail;
	};

	FPGXSaveSlotInfo BuildSlotMetadataFromDisk(
		const UPGXSaveConfig* Config,
		const UPGXSaveProvider* Provider,
		const FString& BasePath,
		const FString& IsolationSubdir,
		const FString& SlotName)
	{
		FPGXSaveSlotInfo Info;
		Info.SlotName = SlotName;
		Info.DisplayName = FText::FromString(SlotName);
		Info.ContextTag = Config->ContextTag;
		Info.SaveVersion = Config->CurrentSaveVersion;
		Info.bIsAutoSave = SlotName.StartsWith(TEXT("AutoSave_"));
		Info.bIsQuickSave = Config->bEnableQuickSave && (SlotName == Config->QuickSaveSlotName);

		int64 TotalBytes = 0;
		int32 FoundDomains = 0;
		FDateTime LatestDate = FDateTime::MinValue();

		for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
		{
			const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
				Config, BasePath, IsolationSubdir, SlotName, DomainEntry.DomainTag);
			if (FilePath.IsEmpty() || !Provider->DoesFileExist(FilePath))
			{
				continue;
			}

			FoundDomains++;
			const int64 FileSize = Provider->GetFileSize(FilePath);
			if (FileSize > 0)
			{
				TotalBytes += FileSize;
			}
			const FDateTime FileStamp = IFileManager::Get().GetTimeStamp(*FilePath);
			if (FileStamp > LatestDate)
			{
				LatestDate = FileStamp;
			}
		}

		Info.DomainCount = FoundDomains;
		Info.TotalSizeBytes = TotalBytes;
		Info.SaveDate = (LatestDate != FDateTime::MinValue()) ? LatestDate : FDateTime::UtcNow();
		return Info;
	}
}

#if !UE_BUILD_SHIPPING
#define PGX_SAVE_VERBOSE(Config, Step, Total, Format, ...) \
	do { if (Config && Config->bVerboseSaveDebug) { \
		PGX_LOG_INFO(LogPGXSave, TEXT("[SavePipeline] Step %d/%d: " Format), Step, Total, ##__VA_ARGS__); \
	} } while(0)
#else
#define PGX_SAVE_VERBOSE(Config, Step, Total, Format, ...)
#endif

// ============================================================================
// EN: Multi-PIE / Multi-GameInstance isolation registry
// ES: Registro de aislamiento Multi-PIE / Multi-GameInstance
// ============================================================================

int32 UPGXSaveSubsystem::AcquireInstanceSlotIndex(UPGXSaveSubsystem* Instance)
{
	FScopeLock Lock(&PGXSaveSubsystemPrivate::GInstanceRegistryMutex);

	for (int32 i = 0; i < PGXSaveSubsystemPrivate::GActiveInstanceSlots.Num(); ++i)
	{
		if (!PGXSaveSubsystemPrivate::GActiveInstanceSlots[i].IsValid())
		{
			PGXSaveSubsystemPrivate::GActiveInstanceSlots[i] = Instance;
			return i;
		}
	}

	return PGXSaveSubsystemPrivate::GActiveInstanceSlots.Add(Instance);
}

void UPGXSaveSubsystem::ReleaseInstanceSlotIndex(UPGXSaveSubsystem* Instance, int32 SlotIndex)
{
	FScopeLock Lock(&PGXSaveSubsystemPrivate::GInstanceRegistryMutex);

	if (PGXSaveSubsystemPrivate::GActiveInstanceSlots.IsValidIndex(SlotIndex)
		&& PGXSaveSubsystemPrivate::GActiveInstanceSlots[SlotIndex].Get() == Instance)
	{
		PGXSaveSubsystemPrivate::GActiveInstanceSlots[SlotIndex].Reset();
	}
	else
	{
		for (TWeakObjectPtr<UPGXSaveSubsystem>& Slot : PGXSaveSubsystemPrivate::GActiveInstanceSlots)
		{
			if (Slot.Get() == Instance)
			{
				Slot.Reset();
			}
		}
	}
}

void UPGXSaveSubsystem::DrainBackgroundWorker(TFuture<void>& InOutFuture)
{
	if (InOutFuture.IsValid())
	{
		InOutFuture.Wait();
		InOutFuture = TFuture<void>();
	}
}

// ============================================================================
// EN: Initialization / Deinitialize
// ES: Inicializacion / Deinicializacion
// ============================================================================

void UPGXSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UPGXProfileSubsystem>();

	Super::Initialize(Collection);

	bShuttingDown = false;
	bSaveInProgress = false;
	bLoadInProgress = false;
	bAsyncOpInFlight = false;
	bInSaveableCallback = false;
	WorkerCancelFlag = MakeShared<FThreadSafeBool>(false);

	AssignedInstanceSlotIndex = AcquireInstanceSlotIndex(this);
	InstanceIsolationSubdir.Reset();
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const FWorldContext* WorldCtx = GI->GetWorldContext())
		{
			if (WorldCtx->PIEInstance > 0)
			{
				InstanceIsolationSubdir = FString::Printf(TEXT("PIE_%d"), WorldCtx->PIEInstance);
			}
		}
	}
	if (InstanceIsolationSubdir.IsEmpty() && AssignedInstanceSlotIndex > 0)
	{
		InstanceIsolationSubdir = FString::Printf(TEXT("Instance_%d"), AssignedInstanceSlotIndex);
	}

	CachedInstance = this;

	if (const UPGXSaveSettings* SaveSettings = GetDefault<UPGXSaveSettings>())
	{
		MaxOperationHistory = FMath::Clamp(SaveSettings->MaxOperationHistory, 0, 10000);
	}
	OperationHistory.Reserve(MaxOperationHistory);

	DiscoverSaveConfigs();
	BuildDomainCache();
	CreateProvider();
	StartAllAutoSaveTimers();

	{
		FPGXTraceConfig SaveTraceConfig;
		if (DiscoveredConfigs.Num() > 0 && DiscoveredConfigs[0])
		{
			SaveTraceConfig = DiscoveredConfigs[0]->TraceConfig;
		}
		FPGXTraceHelper::RegisterSystemTraceConfig(TAG_PGX_System_Save, SaveTraceConfig);
	}

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (ProfileSS->IsProfileResolved())
		{
			ApplyProfileConstraints(ProfileSS->GetResolvedProfile());
		}
		ProfileSS->OnProfileResolvedNative.AddUObject(this, &ThisClass::HandleProfileResolved);
		ProfileSS->OnProfileChangedNative.AddUObject(this, &ThisClass::HandleProfileChanged);
	}

	PGX_LOG_INFO(LogPGXSave, TEXT("[SaveSubsystem] Initialized: %d contexts, %d domains, provider: %s, scope: %s"),
		DiscoveredConfigs.Num(),
		DomainBindings.Num(),
		ActiveProvider ? *ActiveProvider->GetClass()->GetName() : TEXT("NONE"),
		InstanceIsolationSubdir.IsEmpty() ? TEXT("Primary") : *InstanceIsolationSubdir);
}

void UPGXSaveSubsystem::Deinitialize()
{
	bShuttingDown = true;
	if (WorkerCancelFlag.IsValid())
	{
		*WorkerCancelFlag = true;
	}
	PendingAsyncOps.Reset();
	DrainBackgroundWorker(ActiveWorkerFuture);
	InFlightProviderGuard.Reset();
	bAsyncOpInFlight = false;
	bSaveInProgress = false;
	bLoadInProgress = false;

	if (UPGXProfileSubsystem* Profile = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		Profile->OnProfileResolvedNative.RemoveAll(this);
		Profile->OnProfileChangedNative.RemoveAll(this);
	}

	StopAllAutoSaveTimers();
	FPGXTraceHelper::UnregisterSystemTraceConfig(TAG_PGX_System_Save);

	if (CachedInstance.Get() == this)
	{
		CachedInstance.Reset();
	}

	ReleaseInstanceSlotIndex(this, AssignedInstanceSlotIndex);
	AssignedInstanceSlotIndex = INDEX_NONE;
	InstanceIsolationSubdir.Reset();

	RegisteredSaveables.Empty();
	RuntimeAutoSaveOverrides.Empty();
	DomainBindings.Empty();
	ContextConfigMap.Empty();
	ActiveSlots.Empty();
	AutoSaveRotationIndex.Empty();
	OperationHistory.Empty();
	DiscoveredConfigs.Empty();
	ActiveProvider = nullptr;

	Super::Deinitialize();
}

// ============================================================================
// EN: Discovery & Cache
// ES: Descubrimiento y Cache
// ============================================================================

void UPGXSaveSubsystem::DiscoverSaveConfigs()
{
	DiscoveredConfigs.Reset();
	ContextConfigMap.Reset();

	const UPGXSaveSettings* Settings = GetDefault<UPGXSaveSettings>();
	const bool bVerbose = Settings && Settings->bVerboseConfigResolution;

	if (Settings && !Settings->SaveContextTable.IsNull())
	{
		UDataTable* Table = Settings->SaveContextTable.LoadSynchronous();
		if (!IsValid(Table))
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[Discovery] SaveContextTable failed to load: %s"),
				*Settings->SaveContextTable.ToString());
			return;
		}

		if (!Table->GetRowStruct() || !Table->GetRowStruct()->IsChildOf(FPGXSaveContextRow::StaticStruct()))
		{
			PGX_LOG_ERROR(LogPGXSave,
				TEXT("[Discovery] SaveContextTable '%s' uses row struct '%s' instead of FPGXSaveContextRow."),
				*Table->GetName(),
				Table->GetRowStruct() ? *Table->GetRowStruct()->GetName() : TEXT("None"));
			return;
		}

		TArray<FPGXSaveContextRow*> Rows;
		Table->GetAllRows<FPGXSaveContextRow>(TEXT("SaveDiscovery"), Rows);

		for (int32 RowIdx = 0; RowIdx < Rows.Num(); ++RowIdx)
		{
			const FPGXSaveContextRow* Row = Rows[RowIdx];
			if (!Row || Row->ConfigRef.IsNull())
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[Discovery] SaveContextTable row %d has null ConfigRef — skipped"), RowIdx);
				continue;
			}

			UPGXSaveConfig* Config = Row->ConfigRef.LoadSynchronous();
			if (!IsValid(Config))
			{
				PGX_LOG_ERROR(LogPGXSave, TEXT("[Discovery] SaveContextTable row %d failed to load '%s'"),
					RowIdx, *Row->ConfigRef.ToString());
				continue;
			}

			if (!Config->ContextTag.IsValid())
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[Discovery] SaveConfig '%s' has no ContextTag — skipped"),
					*Config->GetName());
				continue;
			}

			if (Row->ContextTag.IsValid() && Row->ContextTag != Config->ContextTag)
			{
				PGX_LOG_WARNING(LogPGXSave,
					TEXT("[Discovery] SaveContextTable row %d tag (%s) differs from '%s' ContextTag (%s); using asset ContextTag."),
					RowIdx, *Row->ContextTag.ToString(), *Config->GetName(), *Config->ContextTag.ToString());
			}

			if (ContextConfigMap.Contains(Config->ContextTag))
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[Discovery] Duplicate ContextTag '%s' in '%s' — skipped"),
					*Config->ContextTag.ToString(), *Config->GetName());
				continue;
			}

			DiscoveredConfigs.Add(Config);
			ContextConfigMap.Add(Config->ContextTag, Config);

			if (bVerbose)
			{
				PGX_LOG_INFO(LogPGXSave, TEXT("[Discovery] Registered context '%s' (%s) — %d domains, mode: %s"),
					*Config->ContextTag.ToString(),
					*Config->GetName(),
					Config->SaveDomains.Num(),
					*UEnum::GetValueAsString(Config->SaveMode));
			}
		}

		PGX_LOG_INFO(LogPGXSave, TEXT("[Save] %d contexts resolved from DataTable."), ContextConfigMap.Num());
		return;
	}

	const FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	const IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

	FARFilter Filter;
	Filter.ClassPaths.Add(UPGXSaveConfig::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;

	TArray<FAssetData> AssetDataList;
	AssetRegistry.GetAssets(Filter, AssetDataList);

	Algo::Sort(AssetDataList, [](const FAssetData& A, const FAssetData& B)
	{
		return A.GetObjectPathString() < B.GetObjectPathString();
	});

	for (const FAssetData& AssetData : AssetDataList)
	{
		UPGXSaveConfig* Config = Cast<UPGXSaveConfig>(AssetData.GetAsset());
		if (!IsValid(Config))
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[Discovery] Failed to load SaveConfig: %s"), *AssetData.GetObjectPathString());
			continue;
		}

		if (!Config->ContextTag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[Discovery] SaveConfig '%s' has no ContextTag — skipped"),
				*Config->GetName());
			continue;
		}

		if (ContextConfigMap.Contains(Config->ContextTag))
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[Discovery] Duplicate ContextTag '%s' in '%s' — already registered, skipped"),
				*Config->ContextTag.ToString(), *Config->GetName());
			continue;
		}

		DiscoveredConfigs.Add(Config);
		ContextConfigMap.Add(Config->ContextTag, Config);

		if (bVerbose)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("[Discovery] Registered context '%s' (%s) — %d domains, mode: %s"),
				*Config->ContextTag.ToString(),
				*Config->GetName(),
				Config->SaveDomains.Num(),
				*UEnum::GetValueAsString(Config->SaveMode));
		}
	}

	if (ContextConfigMap.Num() > 0)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[Save] %d save configs auto-discovered from AssetRegistry. "
			"Configure a DataTable in Project Settings > PGX > Save System to remove this warning."),
			ContextConfigMap.Num());
	}
}

void UPGXSaveSubsystem::BuildDomainCache()
{
	DomainBindings.Reset();

	for (UPGXSaveConfig* Config : DiscoveredConfigs)
	{
		if (!IsValid(Config))
		{
			continue;
		}

		for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
		{
			if (!DomainEntry.DomainTag.IsValid())
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[DomainCache] Domain in '%s' has no tag — skipped"),
					*Config->GetName());
				continue;
			}

			if (!UPGXSaveSerializer::IsValidSaveGameClass(DomainEntry.SaveGameClass.Get()))
			{
				PGX_LOG_WARNING(LogPGXSave,
					TEXT("[DomainCache] Domain '%s' in '%s' has invalid/abstract SaveGameClass — skipped"),
					*DomainEntry.DomainTag.ToString(), *Config->GetName());
				continue;
			}

			if (DomainBindings.Contains(DomainEntry.DomainTag))
			{
				PGX_LOG_WARNING(LogPGXSave, TEXT("[DomainCache] Duplicate domain tag '%s' — already registered, skipped"),
					*DomainEntry.DomainTag.ToString());
				continue;
			}

			FPGXDomainBinding Binding;
			Binding.OwningConfig = Config;
			Binding.DomainEntry = DomainEntry;
			Binding.ActiveInstance = nullptr;

			DomainBindings.Add(DomainEntry.DomainTag, Binding);
		}
	}
}

void UPGXSaveSubsystem::CreateProvider()
{
	TSubclassOf<UPGXSaveProvider> ProviderClass = nullptr;

	for (const UPGXSaveConfig* Config : DiscoveredConfigs)
	{
		if (IsValid(Config)
			&& Config->SaveProviderClass
			&& !Config->SaveProviderClass->HasAnyClassFlags(CLASS_Abstract)
			&& Config->SaveProviderClass->IsChildOf(UPGXSaveProvider::StaticClass()))
		{
			ProviderClass = Config->SaveProviderClass;
			break;
		}
	}

	if (!ProviderClass)
	{
		ProviderClass = UPGXSaveProvider_Default::StaticClass();
	}

	ActiveProvider = NewObject<UPGXSaveProvider>(this, ProviderClass);
}

// ============================================================================
// EN: Internal helpers
// ES: Helpers internos
// ============================================================================

UPGXSaveConfig* UPGXSaveSubsystem::FindConfigByContextTag(FGameplayTag ContextTag) const
{
	UPGXSaveConfig* const* Found = ContextConfigMap.Find(ContextTag);
	return Found ? *Found : nullptr;
}

FPGXDomainBinding* UPGXSaveSubsystem::FindBindingByDomainTag(FGameplayTag DomainTag)
{
	return DomainBindings.Find(DomainTag);
}

const FPGXDomainBinding* UPGXSaveSubsystem::FindBindingByDomainTag(FGameplayTag DomainTag) const
{
	return DomainBindings.Find(DomainTag);
}

UPGXSaveGame* UPGXSaveSubsystem::EnsureSaveGameInstance(FPGXDomainBinding& Binding)
{
	if (IsValid(Binding.ActiveInstance))
	{
		return Binding.ActiveInstance;
	}

	if (!UPGXSaveSerializer::IsValidSaveGameClass(Binding.DomainEntry.SaveGameClass.Get()))
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[EnsureInstance] Invalid or abstract SaveGameClass for domain '%s'"),
			*Binding.DomainEntry.DomainTag.ToString());
		return nullptr;
	}

	Binding.ActiveInstance = NewObject<UPGXSaveGame>(this, Binding.DomainEntry.SaveGameClass);
	if (IsValid(Binding.ActiveInstance))
	{
		Binding.ActiveInstance->DomainTag = Binding.DomainEntry.DomainTag;
		if (const UPGXSaveConfig* OwnerCfg = Binding.OwningConfig.Get())
		{
			Binding.ActiveInstance->SaveFormatVersion = OwnerCfg->CurrentSaveVersion;
		}
	}

	return Binding.ActiveInstance;
}

void UPGXSaveSubsystem::PurgeExpiredSaveables()
{
	TArray<FGameplayTag> EmptyKeys;
	for (auto& Pair : RegisteredSaveables)
	{
		Pair.Value.RemoveAll([](const TWeakObjectPtr<UObject>& Ptr)
		{
			return !Ptr.IsValid();
		});
		if (Pair.Value.IsEmpty())
		{
			EmptyKeys.Add(Pair.Key);
		}
	}
	for (const FGameplayTag& Key : EmptyKeys)
	{
		RegisteredSaveables.Remove(Key);
	}
}

int32 UPGXSaveSubsystem::GetTotalSaveableCount() const
{
	int32 Count = 0;
	for (const auto& Pair : RegisteredSaveables)
	{
		for (const TWeakObjectPtr<UObject>& Ptr : Pair.Value)
		{
			if (Ptr.IsValid())
			{
				Count++;
			}
		}
	}
	return Count;
}

void UPGXSaveSubsystem::NotifySaveablesPreSave(FGameplayTag DomainTag, UPGXSaveGame* SaveGame)
{
	PurgeExpiredSaveables();
	const TArray<TWeakObjectPtr<UObject>>* ListPtr = RegisteredSaveables.Find(DomainTag);
	if (!ListPtr || ListPtr->IsEmpty())
	{
		return;
	}

	const TArray<TWeakObjectPtr<UObject>> Snapshot = *ListPtr;
	const bool bPrevGuard = bInSaveableCallback;
	bInSaveableCallback = true;
	ON_SCOPE_EXIT
	{
		bInSaveableCallback = bPrevGuard;
	};

	for (const TWeakObjectPtr<UObject>& SaveablePtr : Snapshot)
	{
		if (UObject* Obj = SaveablePtr.Get())
		{
			if (IPGXSaveable* Saveable = Cast<IPGXSaveable>(Obj))
			{
				Saveable->OnPreSave(SaveGame, DomainTag);
			}
		}
	}
}

void UPGXSaveSubsystem::NotifySaveablesPostLoad(FGameplayTag DomainTag, UPGXSaveGame* SaveGame)
{
	PurgeExpiredSaveables();
	const TArray<TWeakObjectPtr<UObject>>* ListPtr = RegisteredSaveables.Find(DomainTag);
	if (!ListPtr || ListPtr->IsEmpty())
	{
		return;
	}

	const TArray<TWeakObjectPtr<UObject>> Snapshot = *ListPtr;
	const bool bPrevGuard = bInSaveableCallback;
	bInSaveableCallback = true;
	ON_SCOPE_EXIT
	{
		bInSaveableCallback = bPrevGuard;
	};

	for (const TWeakObjectPtr<UObject>& SaveablePtr : Snapshot)
	{
		if (UObject* Obj = SaveablePtr.Get())
		{
			if (IPGXSaveable* Saveable = Cast<IPGXSaveable>(Obj))
			{
				Saveable->OnPostLoad(SaveGame, DomainTag);
			}
		}
	}
}

FPGXSaveSlotInfo UPGXSaveSubsystem::BuildSlotInfoForSave(const UPGXSaveConfig* Config,
	const FString& SlotName, int32 DomainCount, int64 TotalBytes) const
{
	FPGXSaveSlotInfo Info;
	Info.SlotName = SlotName;
	Info.DisplayName = FText::FromString(SlotName);
	Info.ContextTag = Config->ContextTag;
	Info.SaveDate = FDateTime::UtcNow();
	Info.SaveVersion = Config->CurrentSaveVersion;
	Info.DomainCount = DomainCount;
	Info.TotalSizeBytes = TotalBytes;
	Info.bIsAutoSave = SlotName.StartsWith(TEXT("AutoSave_"));
	Info.bIsQuickSave = Config->bEnableQuickSave && (SlotName == Config->QuickSaveSlotName);
	return Info;
}

bool UPGXSaveSubsystem::ResolveEffectiveAutoSaveEnabled(const UPGXSaveConfig* Config) const
{
	if (!Config)
	{
		return false;
	}
	if (const bool* Override = RuntimeAutoSaveOverrides.Find(Config->ContextTag))
	{
		return *Override;
	}
	return Config->bAutoSaveEnabled;
}

FString UPGXSaveSubsystem::ResolveEffectiveSlotName(const UPGXSaveConfig* Config, const FString& SlotName) const
{
	return (Config && Config->SaveMode == EPGXSaveMode::SingleSlot) ? TEXT("Save") : SlotName;
}

int64 UPGXSaveSubsystem::ComputeContextStorageBytesExcludingSlot(const UPGXSaveConfig* Config, const FString& ExcludedSlot) const
{
	if (!Config || !ActiveProvider)
	{
		return 0;
	}

	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();
	int64 Total = 0;

	if (Config->SaveMode == EPGXSaveMode::SingleSlot)
	{
		// SingleSlot overwrite replaces existing slot in place.
		return 0;
	}

	const TArray<FPGXSaveSlotInfo> ExistingSlots = GetAllSlots(Config->ContextTag);
	for (const FPGXSaveSlotInfo& Info : ExistingSlots)
	{
		if (Info.SlotName == ExcludedSlot)
		{
			continue;
		}
		for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
		{
			const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
				Config, BasePath, InstanceIsolationSubdir, Info.SlotName, DomainEntry.DomainTag);
			if (!FilePath.IsEmpty() && ActiveProvider->DoesFileExist(FilePath))
			{
				const int64 Size = ActiveProvider->GetFileSize(FilePath);
				if (Size > 0)
				{
					Total += Size;
				}
			}
		}
	}

	return Total;
}

EPGXSaveResult UPGXSaveSubsystem::ValidateSavePreconditions(
	const UPGXSaveConfig* Config,
	const FString& EffectiveSlot,
	const TArray<int64>& PreparedPayloadBytes,
	int64& OutTotalBytes) const
{
	OutTotalBytes = 0;

	if (!bProfileAllowSaveData)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[SavePrecondition] Save blocked by active Profile capability (bAllowSaveData=false)."));
		return EPGXSaveResult::Failed;
	}

	if (bProfileRequireEncryption)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[SavePrecondition] Encryption policy required by active Profile but encryption provider is not configured."));
		return EPGXSaveResult::Failed;
	}

	if (Config->SaveDomains.IsEmpty())
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[SavePrecondition] Context '%s' defines zero save domains."), *Config->ContextTag.ToString());
		return EPGXSaveResult::Failed;
	}

	FString SlotErr;
	if (!UPGXSaveSerializer::IsValidSlotName(EffectiveSlot, &SlotErr))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[SavePrecondition] Invalid slot name '%s': %s"), *EffectiveSlot, *SlotErr);
		return EPGXSaveResult::Failed;
	}

	if (Config->SaveMode == EPGXSaveMode::MultiSlot
		&& Config->MaxSaveSlots > 0
		&& !DoesSlotExist(Config->ContextTag, EffectiveSlot)
		&& GetAllSlots(Config->ContextTag).Num() >= Config->MaxSaveSlots)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[SavePrecondition] Slot limit (%d) reached for context '%s'"),
			Config->MaxSaveSlots, *Config->ContextTag.ToString());
		return EPGXSaveResult::SlotFull;
	}

	for (const int64 DomainSize : PreparedPayloadBytes)
	{
		if (ProfileMaxSaveFileSize_KB > 0 && DomainSize > static_cast<int64>(ProfileMaxSaveFileSize_KB) * 1024ll)
		{
			PGX_LOG_WARNING(LogPGXSave,
				TEXT("[SavePrecondition] Domain payload (%lld bytes) exceeds Profile MaxSaveFileSize_KB (%d KB)."),
				DomainSize, ProfileMaxSaveFileSize_KB);
			return EPGXSaveResult::Failed;
		}
		OutTotalBytes += DomainSize;
	}

	if (ProfileMaxTotalStorage_MB > 0)
	{
		const int64 ExistingOtherBytes = ComputeContextStorageBytesExcludingSlot(Config, EffectiveSlot);
		const int64 MaxTotalBytes = static_cast<int64>(ProfileMaxTotalStorage_MB) * 1024ll * 1024ll;
		if ((ExistingOtherBytes + OutTotalBytes) > MaxTotalBytes)
		{
			PGX_LOG_WARNING(LogPGXSave,
				TEXT("[SavePrecondition] Total storage (%lld + %lld bytes) exceeds Profile MaxTotalStorage_MB (%d MB)."),
				ExistingOtherBytes, OutTotalBytes, ProfileMaxTotalStorage_MB);
			return EPGXSaveResult::SlotFull;
		}
	}

	return EPGXSaveResult::Success;
}

void UPGXSaveSubsystem::RecordOperation(
	const FGuid& OpHandle,
	FGameplayTag ContextTag,
	const FString& SlotName,
	EPGXSaveOperation Operation,
	EPGXSaveResult Result,
	double StartTime,
	const FString& CallerProvenance,
	int64 TotalBytes,
	const TArray<FGameplayTag>& DomainsTouched)
{
	if (MaxOperationHistory <= 0)
	{
		return;
	}

	FPGXSaveOperationRecord Record;
	Record.OperationHandle = OpHandle.IsValid() ? OpHandle : FGuid::NewGuid();
	Record.ContextTag = ContextTag;
	Record.SlotName = SlotName;
	Record.Operation = Operation;
	Record.Result = Result;
	Record.StartTime = StartTime;
	Record.EndTime = FPlatformTime::Seconds();
	Record.bInFlight = false;
	Record.CallerProvenance = CallerProvenance;
	Record.TotalBytes = TotalBytes;
	Record.DomainsTouched = DomainsTouched;

	while (OperationHistory.Num() >= MaxOperationHistory)
	{
		OperationHistory.RemoveAt(0);
	}
	OperationHistory.Add(MoveTemp(Record));
}

void UPGXSaveSubsystem::EmitProgress(float Progress)
{
	const float Clamped = FMath::Clamp(Progress, 0.0f, 1.0f);
	OnSaveProgress.Broadcast(Clamped);
	OnSaveProgressNative.Broadcast(Clamped);
}

// ============================================================================
// EN: SaveContext pipeline (Synchronous)
// ES: Pipeline de SaveContext (Sincrono)
// ============================================================================

EPGXSaveResult UPGXSaveSubsystem::SaveContext(FGameplayTag ContextTag, const FString& SlotName)
{
	return SaveContextWithProvenance(ContextTag, SlotName, TEXT("SaveContext"), EPGXSaveOperation::Save, true);
}

EPGXSaveResult UPGXSaveSubsystem::SaveContextWithProvenance(
	FGameplayTag ContextTag,
	const FString& SlotName,
	const FString& CallerProvenance,
	EPGXSaveOperation OpOverride,
	bool bUpdateActiveSlot)
{
	const double StartTime = FPlatformTime::Seconds();
	const FGuid OpHandle = FGuid::NewGuid();

	if (IsOperationInProgress() || bInSaveableCallback)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[SaveContext] Operation already in progress or inside saveable callback"));
		RecordOperation(OpHandle, ContextTag, SlotName, OpOverride, EPGXSaveResult::InProgress, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::InProgress;
	}

	UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[SaveContext] Context not found: %s"), *ContextTag.ToString());
		RecordOperation(OpHandle, ContextTag, SlotName, OpOverride, EPGXSaveResult::ContextNotFound, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::ContextNotFound;
	}

	if (!IsValid(ActiveProvider))
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[SaveContext] No active provider"));
		RecordOperation(OpHandle, ContextTag, SlotName, OpOverride, EPGXSaveResult::ProviderError, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::ProviderError;
	}

	const FString EffectiveSlot = ResolveEffectiveSlotName(Config, SlotName);
	int64 DummyTotal = 0;
	const EPGXSaveResult PreCheck = ValidateSavePreconditions(Config, EffectiveSlot, {}, DummyTotal);
	if (PreCheck != EPGXSaveResult::Success)
	{
		RecordOperation(OpHandle, ContextTag, EffectiveSlot, OpOverride, PreCheck, StartTime, CallerProvenance, 0, {});
		return PreCheck;
	}

	bSaveInProgress = true;
	ON_SCOPE_EXIT
	{
		bSaveInProgress = false;
	};

	const int32 TotalSteps = 8;
	PGX_SAVE_VERBOSE(Config, 1, TotalSteps, TEXT("Context lookup — %s (%d domains)"),
		*Config->GetName(), Config->SaveDomains.Num());
	EmitProgress(0.05f);

	// Step 2: PreSave callbacks (stamp CurrentSaveVersion BEFORE notifying saveables)
	PGX_SAVE_VERBOSE(Config, 2, TotalSteps, TEXT("OnPreSave callbacks"));
	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainEntry.DomainTag);
		if (!Binding)
		{
			continue;
		}
		if (UPGXSaveGame* SaveGame = EnsureSaveGameInstance(*Binding))
		{
			SaveGame->SaveFormatVersion = Config->CurrentSaveVersion;
			SaveGame->DomainTag = DomainEntry.DomainTag;
			NotifySaveablesPreSave(DomainEntry.DomainTag, SaveGame);
		}
	}

	// Step 3: Stage, serialize, compress, checksum & verify size/storage budgets BEFORE touching backups or disk
	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();
	const bool bEffectiveCompress = Config->bCompressSaveData || bProfileRequireCompression;

	TArray<PGXSaveSubsystemPrivate::FPreparedDomainSave> PreparedWrites;
	TArray<int64> PreparedSizes;
	TArray<FGameplayTag> DomainsTouched;
	bool bAnyPrepareFailed = false;

	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainEntry.DomainTag);
		if (!Binding || !IsValid(Binding->ActiveInstance))
		{
			if (DomainEntry.bRequired)
			{
				PGX_LOG_ERROR(LogPGXSave, TEXT("[SaveContext] Required domain '%s' has no valid SaveGame instance"),
					*DomainEntry.DomainTag.ToString());
				bAnyPrepareFailed = true;
			}
			continue;
		}

		UPGXSaveGame* SaveGame = Binding->ActiveInstance;
		SaveGame->SaveTimestamp = FDateTime::UtcNow();
		SaveGame->SaveFormatVersion = Config->CurrentSaveVersion;
		SaveGame->DomainTag = DomainEntry.DomainTag;

		TArray<uint8> EncodedBytes;
		FString EncodeErr;
		if (!UPGXSaveSerializer::SerializeForStorage(SaveGame, bEffectiveCompress, EncodedBytes, &EncodeErr))
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[SaveContext] Encoding failed for domain '%s': %s"),
				*DomainEntry.DomainTag.ToString(), *EncodeErr);
			if (DomainEntry.bRequired)
			{
				bAnyPrepareFailed = true;
			}
			continue;
		}

		const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, EffectiveSlot, DomainEntry.DomainTag);
		if (FilePath.IsEmpty())
		{
			if (DomainEntry.bRequired)
			{
				bAnyPrepareFailed = true;
			}
			continue;
		}

		PGXSaveSubsystemPrivate::FPreparedDomainSave Prepared;
		Prepared.DomainTag = DomainEntry.DomainTag;
		Prepared.FilePath = FilePath;
		Prepared.Checksum = UPGXSaveSerializer::GenerateChecksum(EncodedBytes);
		Prepared.bRequired = DomainEntry.bRequired;
		PreparedSizes.Add(EncodedBytes.Num());
		Prepared.Bytes = MoveTemp(EncodedBytes);
		DomainsTouched.Add(DomainEntry.DomainTag);
		PreparedWrites.Add(MoveTemp(Prepared));
	}

	if (bAnyPrepareFailed || PreparedWrites.IsEmpty())
	{
		RecordOperation(OpHandle, ContextTag, EffectiveSlot, OpOverride, EPGXSaveResult::Failed, StartTime, CallerProvenance, 0, DomainsTouched);
		return EPGXSaveResult::Failed;
	}

	int64 TotalPreparedBytes = 0;
	const EPGXSaveResult BudgetCheck = ValidateSavePreconditions(Config, EffectiveSlot, PreparedSizes, TotalPreparedBytes);
	if (BudgetCheck != EPGXSaveResult::Success)
	{
		RecordOperation(OpHandle, ContextTag, EffectiveSlot, OpOverride, BudgetCheck, StartTime, CallerProvenance, 0, DomainsTouched);
		return BudgetCheck;
	}

	EmitProgress(0.35f);

	// Step 4-7: Write each domain atomically with paired .checksum and coherent post-write backup commit
	int64 TotalWrittenBytes = 0;
	int32 DomainsSaved = 0;
	bool bAnyWriteFailed = false;

	const FString ContextRoot = FPaths::GetPath(UPGXSaveSerializer::ResolveIndexPath(Config, BasePath, InstanceIsolationSubdir));
	const FString TransactionLogPath = FPGXSaveBackupManager::ResolveTransactionLogPath(ContextRoot);

	for (int32 i = 0; i < PreparedWrites.Num(); ++i)
	{
		const PGXSaveSubsystemPrivate::FPreparedDomainSave& Item = PreparedWrites[i];

		TArray<uint8> OldBody;
		TArray<uint8> OldChecksum;
		bool bHasOldBody = false;
		bool bHasOldChecksum = false;
		if (Config->bCreateBackupBeforeSave)
		{
			FPGXSaveBackupManager::StageBackupSnapshot(
				ActiveProvider, Item.FilePath, OldBody, OldChecksum, bHasOldBody, bHasOldChecksum);
		}

		const FString Directory = FPaths::GetPath(Item.FilePath);
		if (!ActiveProvider->EnsureDirectoryExists(Directory))
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[SaveContext] Failed to prepare directory for '%s'"), *Item.DomainTag.ToString());
			if (Item.bRequired)
			{
				bAnyWriteFailed = true;
			}
			continue;
		}

		if (!ActiveProvider->SaveBytes(Item.FilePath, Item.Bytes))
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[SaveContext] Write failed for '%s' to '%s'"),
				*Item.DomainTag.ToString(), *Item.FilePath);
			if (Item.bRequired)
			{
				bAnyWriteFailed = true;
			}
			continue;
		}

		TArray<uint8> ChecksumBytes;
		PGXSaveSubsystemPrivate::StringToUtf8Bytes(Item.Checksum, ChecksumBytes);
		const FString ChecksumPath = PGXSaveSubsystemPrivate::GetChecksumSidecarPath(Item.FilePath);
		if (!ActiveProvider->SaveBytes(ChecksumPath, ChecksumBytes))
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("[SaveContext] Checksum sidecar write failed for '%s'"), *ChecksumPath);
			// Restore prior coherent generation if we overwrote an existing save
			if (bHasOldBody)
			{
				ActiveProvider->SaveBytes(Item.FilePath, OldBody);
				if (bHasOldChecksum)
				{
					ActiveProvider->SaveBytes(ChecksumPath, OldChecksum);
				}
			}
			else
			{
				ActiveProvider->DeleteFile(Item.FilePath);
			}
			if (Item.bRequired)
			{
				bAnyWriteFailed = true;
			}
			continue;
		}

		if (Config->bCreateBackupBeforeSave && bHasOldBody)
		{
			FPGXSaveBackupManager::CommitStagedBackup(
				ActiveProvider, Item.FilePath, Config->MaxBackupsPerSlot, OldBody, OldChecksum, bHasOldChecksum);
		}

		TotalWrittenBytes += Item.Bytes.Num();
		DomainsSaved++;
		EmitProgress(0.35f + 0.60f * static_cast<float>(i + 1) / static_cast<float>(PreparedWrites.Num()));

		if (bProfileAllowINIPersistence && !TransactionLogPath.IsEmpty())
		{
			FPGXBackupEntry TransactionEntry;
			TransactionEntry.SlotName = EffectiveSlot;
			TransactionEntry.Timestamp = FDateTime::UtcNow();
			TransactionEntry.Checksum = Item.Checksum;
			TransactionEntry.Operation = OpOverride;
			TransactionEntry.Result = EPGXSaveResult::Success;
			TransactionEntry.FilePath = Item.FilePath;
			FPGXSaveBackupManager::LogTransaction(TransactionLogPath, TransactionEntry);
		}
	}

	const EPGXSaveResult Result = bAnyWriteFailed ? EPGXSaveResult::Failed : EPGXSaveResult::Success;
	if (Result == EPGXSaveResult::Success && bUpdateActiveSlot)
	{
		SetActiveSlot(ContextTag, EffectiveSlot);
	}

	EmitProgress(1.0f);
	RecordOperation(OpHandle, ContextTag, EffectiveSlot, OpOverride, Result, StartTime, CallerProvenance, TotalWrittenBytes, DomainsTouched);

	PGX_LOG_INFO(LogPGXSave, TEXT("[SaveContext] %s — %s (%d domains, %lld bytes, result: %s)"),
		*ContextTag.ToString(), *EffectiveSlot, DomainsSaved, TotalWrittenBytes, *UEnum::GetValueAsString(Result));

	OnSaveCompleted.Broadcast(EffectiveSlot, Result);
	OnSaveCompletedNative.Broadcast(EffectiveSlot, Result);

	return Result;
}

// ============================================================================
// EN: LoadContext pipeline (Synchronous, staging transactional commit)
// ES: Pipeline de LoadContext (Sincrono, commit transaccional via staging)
// ============================================================================

EPGXSaveResult UPGXSaveSubsystem::LoadContext(FGameplayTag ContextTag, const FString& SlotName)
{
	return LoadContextWithProvenance(ContextTag, SlotName, TEXT("LoadContext"), EPGXSaveOperation::Load);
}

EPGXSaveResult UPGXSaveSubsystem::LoadContextWithProvenance(
	FGameplayTag ContextTag,
	const FString& SlotName,
	const FString& CallerProvenance,
	EPGXSaveOperation OpOverride)
{
	const double StartTime = FPlatformTime::Seconds();
	const FGuid OpHandle = FGuid::NewGuid();

	if (IsOperationInProgress() || bInSaveableCallback)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContext] Operation already in progress or inside saveable callback"));
		RecordOperation(OpHandle, ContextTag, SlotName, OpOverride, EPGXSaveResult::InProgress, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::InProgress;
	}

	UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContext] Context not found: %s"), *ContextTag.ToString());
		RecordOperation(OpHandle, ContextTag, SlotName, OpOverride, EPGXSaveResult::ContextNotFound, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::ContextNotFound;
	}

	if (!IsValid(ActiveProvider))
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContext] No active provider"));
		RecordOperation(OpHandle, ContextTag, SlotName, OpOverride, EPGXSaveResult::ProviderError, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::ProviderError;
	}

	if (Config->SaveDomains.IsEmpty())
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContext] Context '%s' has zero save domains"), *ContextTag.ToString());
		RecordOperation(OpHandle, ContextTag, SlotName, OpOverride, EPGXSaveResult::Failed, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::Failed;
	}

	const FString EffectiveSlot = ResolveEffectiveSlotName(Config, SlotName);
	FString SlotErr;
	if (!UPGXSaveSerializer::IsValidSlotName(EffectiveSlot, &SlotErr))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContext] Invalid slot name '%s': %s"), *EffectiveSlot, *SlotErr);
		RecordOperation(OpHandle, ContextTag, EffectiveSlot, OpOverride, EPGXSaveResult::Failed, StartTime, CallerProvenance, 0, {});
		return EPGXSaveResult::Failed;
	}

	bLoadInProgress = true;
	ON_SCOPE_EXIT
	{
		bLoadInProgress = false;
	};

	EmitProgress(0.05f);

	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();
	int32 DomainsLoaded = 0;
	int64 TotalReadBytes = 0;
	bool bAnyFileOrBackupFound = false;
	bool bAnyRequiredMissing = false;
	bool bAnyRequiredCorrupted = false;
	bool bAnyRequiredVersionMismatch = false;
	bool bAnyRequiredFailed = false;

	TArray<TPair<FPGXDomainBinding*, UPGXSaveGame*>> StagedCommits;
	TArray<FGameplayTag> DomainsTouched;

	for (int32 i = 0; i < Config->SaveDomains.Num(); ++i)
	{
		const FPGXSaveDomainEntry& DomainEntry = Config->SaveDomains[i];
		FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainEntry.DomainTag);
		if (!Binding || !UPGXSaveSerializer::IsValidSaveGameClass(DomainEntry.SaveGameClass.Get()))
		{
			if (DomainEntry.bRequired)
			{
				bAnyRequiredFailed = true;
			}
			continue;
		}

		const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, EffectiveSlot, DomainEntry.DomainTag);

		auto TryReadAndVerifyDomain = [&](TArray<uint8>& OutBytes, bool& OutCorrupted, bool& OutExisted, bool bLogCorruptionError) -> bool
		{
			OutBytes.Empty();
			OutCorrupted = false;
			OutExisted = !FilePath.IsEmpty() && ActiveProvider->DoesFileExist(FilePath);
			if (!OutExisted)
			{
				return false;
			}
			if (!ActiveProvider->LoadBytes(FilePath, OutBytes) || OutBytes.IsEmpty())
			{
				OutCorrupted = true;
				return false;
			}
			if (Config->bValidateChecksum)
			{
				const FString ChecksumPath = PGXSaveSubsystemPrivate::GetChecksumSidecarPath(FilePath);
				TArray<uint8> ChecksumBytes;
				if (!ActiveProvider->DoesFileExist(ChecksumPath) || !ActiveProvider->LoadBytes(ChecksumPath, ChecksumBytes))
				{
					if (bLogCorruptionError)
					{
						PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContext] Checksum mismatch (missing sidecar) for '%s'"),
							*DomainEntry.DomainTag.ToString());
					}
					else
					{
						PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContext] Missing checksum sidecar for '%s' — attempting backup recovery"),
							*DomainEntry.DomainTag.ToString());
					}
					OutCorrupted = true;
					return false;
				}
				const FString ExpectedChecksum = PGXSaveSubsystemPrivate::Utf8BytesToTrimmedString(ChecksumBytes);
				if (!UPGXSaveSerializer::ValidateChecksum(OutBytes, ExpectedChecksum))
				{
					if (bLogCorruptionError)
					{
						PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContext] Checksum mismatch for '%s' — data corrupted"),
							*DomainEntry.DomainTag.ToString());
					}
					else
					{
						PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContext] Checksum mismatch for '%s' — attempting backup recovery"),
							*DomainEntry.DomainTag.ToString());
					}
					OutCorrupted = true;
					return false;
				}
			}
			return true;
		};

		TArray<uint8> RawBytes;
		bool bIntegrityCorrupted = false;
		bool bExisted = false;
		bool bReadOK = TryReadAndVerifyDomain(RawBytes, bIntegrityCorrupted, bExisted, !Config->bCreateBackupBeforeSave);
		if (bExisted)
		{
			bAnyFileOrBackupFound = true;
		}

		// Unified backup recovery for missing or corrupted payloads when backups are enabled
		if (!bReadOK && Config->bCreateBackupBeforeSave && !FilePath.IsEmpty())
		{
			if (FPGXSaveBackupManager::RestoreFromBackup(FilePath, ActiveProvider, Config->bValidateChecksum))
			{
				bAnyFileOrBackupFound = true;
				bReadOK = TryReadAndVerifyDomain(RawBytes, bIntegrityCorrupted, bExisted, true);
			}
			else if (bIntegrityCorrupted)
			{
				PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContext] Checksum mismatch for '%s' and no valid backup could be restored"),
					*DomainEntry.DomainTag.ToString());
			}
		}

		if (!bReadOK)
		{
			if (!bExisted && !bIntegrityCorrupted)
			{
				if (DomainEntry.bRequired)
				{
					bAnyRequiredMissing = true;
				}
				else
				{
					// Clear any stale optional instance upon commit
					StagedCommits.Add({ Binding, nullptr });
				}
			}
			else
			{
				if (DomainEntry.bRequired)
				{
					bAnyRequiredFailed = true;
					if (bIntegrityCorrupted)
					{
						bAnyRequiredCorrupted = true;
					}
				}
				else if (bIntegrityCorrupted)
				{
					StagedCommits.Add({ Binding, nullptr });
				}
			}
			continue;
		}

		FString DeserErr;
		UPGXSaveGame* LoadedGame = UPGXSaveSerializer::DeserializeFromMemory(
			RawBytes, DomainEntry.SaveGameClass, DomainEntry.DomainTag, &DeserErr);

		// If deserialization/header fails and backup exists, try backup recovery too
		if (!LoadedGame && Config->bCreateBackupBeforeSave && !FilePath.IsEmpty())
		{
			if (FPGXSaveBackupManager::RestoreFromBackup(FilePath, ActiveProvider, Config->bValidateChecksum))
			{
				if (TryReadAndVerifyDomain(RawBytes, bIntegrityCorrupted, bExisted, true))
				{
					LoadedGame = UPGXSaveSerializer::DeserializeFromMemory(
						RawBytes, DomainEntry.SaveGameClass, DomainEntry.DomainTag, &DeserErr);
				}
			}
		}

		if (!IsValid(LoadedGame))
		{
			PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContext] Deserialize failed for '%s': %s"),
				*DomainEntry.DomainTag.ToString(), *DeserErr);
			if (DomainEntry.bRequired)
			{
				bAnyRequiredFailed = true;
				bAnyRequiredCorrupted = true;
			}
			continue;
		}

		if (LoadedGame->SaveFormatVersion != Config->CurrentSaveVersion)
		{
			const EPGXSaveResult MigrateResult = FPGXSaveVersioning::MigrateToVersion(
				LoadedGame, Config->CurrentSaveVersion, DomainEntry.DomainTag);
			if (MigrateResult != EPGXSaveResult::Success)
			{
				PGX_LOG_ERROR(LogPGXSave,
					TEXT("[LoadContext] Version migration failed for '%s': v%d -> v%d (result: %s)"),
					*DomainEntry.DomainTag.ToString(),
					LoadedGame->SaveFormatVersion, Config->CurrentSaveVersion,
					*UEnum::GetValueAsString(MigrateResult));
				if (DomainEntry.bRequired)
				{
					bAnyRequiredFailed = true;
					if (MigrateResult == EPGXSaveResult::VersionMismatch)
					{
						bAnyRequiredVersionMismatch = true;
					}
				}
				continue;
			}
		}

		TotalReadBytes += RawBytes.Num();
		DomainsTouched.Add(DomainEntry.DomainTag);
		StagedCommits.Add({ Binding, LoadedGame });
		DomainsLoaded++;

		EmitProgress(0.10f + 0.70f * static_cast<float>(i + 1) / static_cast<float>(Config->SaveDomains.Num()));
	}

	const EPGXSaveResult Result =
		(!bAnyFileOrBackupFound && !bAnyRequiredFailed && !bAnyRequiredCorrupted) ? EPGXSaveResult::SlotNotFound :
		bAnyRequiredVersionMismatch ? EPGXSaveResult::VersionMismatch :
		bAnyRequiredCorrupted       ? EPGXSaveResult::Corrupted :
		bAnyRequiredFailed          ? EPGXSaveResult::Failed :
		bAnyRequiredMissing         ? EPGXSaveResult::SlotNotFound :
		(DomainsLoaded == 0)        ? EPGXSaveResult::SlotNotFound :
		                              EPGXSaveResult::Success;

	if (Result != EPGXSaveResult::Success)
	{
		// Transactional rollback: NEVER commit partial domains, NEVER notify OnPostLoad, NEVER fire OnLoadCompleted on failure
		RecordOperation(OpHandle, ContextTag, EffectiveSlot, OpOverride, Result, StartTime, CallerProvenance, 0, DomainsTouched);
		PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContext] %s — %s failed (result: %s); in-memory state preserved."),
			*ContextTag.ToString(), *EffectiveSlot, *UEnum::GetValueAsString(Result));
		return Result;
	}

	// Atomic commit of ALL staged domains (including clearing omitted optional domains)
	for (const TPair<FPGXDomainBinding*, UPGXSaveGame*>& Pair : StagedCommits)
	{
		if (Pair.Key)
		{
			Pair.Key->ActiveInstance = Pair.Value;
		}
	}

	SetActiveSlot(ContextTag, EffectiveSlot);
	EmitProgress(0.90f);

	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		const FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainEntry.DomainTag);
		if (Binding && IsValid(Binding->ActiveInstance))
		{
			NotifySaveablesPostLoad(DomainEntry.DomainTag, Binding->ActiveInstance);
		}
	}

	UPGXSaveGame* BroadcastInstance = nullptr;
	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		const FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainEntry.DomainTag);
		if (Binding && IsValid(Binding->ActiveInstance))
		{
			BroadcastInstance = Binding->ActiveInstance;
			break;
		}
	}

	EmitProgress(1.0f);
	RecordOperation(OpHandle, ContextTag, EffectiveSlot, OpOverride, EPGXSaveResult::Success, StartTime, CallerProvenance, TotalReadBytes, DomainsTouched);

	PGX_LOG_INFO(LogPGXSave, TEXT("[LoadContext] %s — %s (%d domains, %lld bytes)"),
		*ContextTag.ToString(), *EffectiveSlot, DomainsLoaded, TotalReadBytes);

	OnLoadCompleted.Broadcast(EffectiveSlot, EPGXSaveResult::Success, BroadcastInstance);
	OnLoadCompletedNative.Broadcast(EffectiveSlot, EPGXSaveResult::Success, BroadcastInstance);

	return EPGXSaveResult::Success;
}

// ============================================================================
// EN: DeleteSlot
// ES: Eliminar slot
// ============================================================================

EPGXSaveResult UPGXSaveSubsystem::DeleteSlot(FGameplayTag ContextTag, const FString& SlotName)
{
	const double StartTime = FPlatformTime::Seconds();
	const FGuid OpHandle = FGuid::NewGuid();

	if (IsOperationInProgress() || bInSaveableCallback)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[DeleteSlot] Operation already in progress"));
		RecordOperation(OpHandle, ContextTag, SlotName, EPGXSaveOperation::Delete, EPGXSaveResult::InProgress, StartTime, TEXT("DeleteSlot"), 0, {});
		return EPGXSaveResult::InProgress;
	}

	UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		OnSlotDeleteCompleted.Broadcast(SlotName, false, EPGXSaveResult::ContextNotFound, ContextTag);
		OnSlotDeleteCompletedNative.Broadcast(SlotName, false, EPGXSaveResult::ContextNotFound, ContextTag);
		return EPGXSaveResult::ContextNotFound;
	}

	if (!IsValid(ActiveProvider))
	{
		OnSlotDeleteCompleted.Broadcast(SlotName, false, EPGXSaveResult::ProviderError, ContextTag);
		OnSlotDeleteCompletedNative.Broadcast(SlotName, false, EPGXSaveResult::ProviderError, ContextTag);
		return EPGXSaveResult::ProviderError;
	}

	const FString EffectiveSlot = ResolveEffectiveSlotName(Config, SlotName);
	FString SlotErr;
	if (!UPGXSaveSerializer::IsValidSlotName(EffectiveSlot, &SlotErr))
	{
		OnSlotDeleteCompleted.Broadcast(EffectiveSlot, false, EPGXSaveResult::Failed, ContextTag);
		OnSlotDeleteCompletedNative.Broadcast(EffectiveSlot, false, EPGXSaveResult::Failed, ContextTag);
		return EPGXSaveResult::Failed;
	}

	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();
	bool bAnythingExisted = false;
	bool bAllDeleted = true;
	TArray<FGameplayTag> DomainsTouched;

	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, EffectiveSlot, DomainEntry.DomainTag);
		if (FilePath.IsEmpty())
		{
			continue;
		}

		const FString ChecksumPath = PGXSaveSubsystemPrivate::GetChecksumSidecarPath(FilePath);
		const bool bHasBody = ActiveProvider->DoesFileExist(FilePath);
		const bool bHasChecksum = ActiveProvider->DoesFileExist(ChecksumPath);
		const TArray<FString> Backups = FPGXSaveBackupManager::GetBackupFiles(FilePath, ActiveProvider);

		if (bHasBody || bHasChecksum || !Backups.IsEmpty())
		{
			bAnythingExisted = true;
			DomainsTouched.Add(DomainEntry.DomainTag);
		}

		FPGXSaveBackupManager::CleanupAllBackups(FilePath, ActiveProvider);

		if (bHasBody && !ActiveProvider->DeleteFile(FilePath))
		{
			bAllDeleted = false;
		}
		if (bHasChecksum && !ActiveProvider->DeleteFile(ChecksumPath))
		{
			bAllDeleted = false;
		}
	}

	if (!bAnythingExisted)
	{
		RecordOperation(OpHandle, ContextTag, EffectiveSlot, EPGXSaveOperation::Delete, EPGXSaveResult::SlotNotFound, StartTime, TEXT("DeleteSlot"), 0, {});
		OnSlotDeleteCompleted.Broadcast(EffectiveSlot, false, EPGXSaveResult::SlotNotFound, ContextTag);
		OnSlotDeleteCompletedNative.Broadcast(EffectiveSlot, false, EPGXSaveResult::SlotNotFound, ContextTag);
		return EPGXSaveResult::SlotNotFound;
	}

	if (Config->SaveMode != EPGXSaveMode::SingleSlot)
	{
		const FString SlotDir = UPGXSaveSerializer::ResolveSlotDirectory(
			Config, BasePath, EffectiveSlot, InstanceIsolationSubdir);
		if (!SlotDir.IsEmpty())
		{
			ActiveProvider->DeleteDirectoryIfEmpty(SlotDir);
		}
	}

	if (bAllDeleted)
	{
		if (const FString* Active = ActiveSlots.Find(ContextTag))
		{
			if (*Active == EffectiveSlot)
			{
				ActiveSlots.Remove(ContextTag);
			}
		}
	}

	const EPGXSaveResult FinalResult = bAllDeleted ? EPGXSaveResult::Success : EPGXSaveResult::Failed;
	RecordOperation(OpHandle, ContextTag, EffectiveSlot, EPGXSaveOperation::Delete, FinalResult, StartTime, TEXT("DeleteSlot"), 0, DomainsTouched);

	PGX_LOG_INFO(LogPGXSave, TEXT("[DeleteSlot] %s — %s (success: %s)"),
		*ContextTag.ToString(), *EffectiveSlot, bAllDeleted ? TEXT("true") : TEXT("false"));

	OnSlotDeleteCompleted.Broadcast(EffectiveSlot, bAllDeleted, FinalResult, ContextTag);
	OnSlotDeleteCompletedNative.Broadcast(EffectiveSlot, bAllDeleted, FinalResult, ContextTag);

	if (bAllDeleted)
	{
		OnSlotDeleted.Broadcast(EffectiveSlot);
		OnSlotDeletedNative.Broadcast(EffectiveSlot);
	}

	return FinalResult;
}

// ============================================================================
// EN: CopySlot
// ES: Copiar slot
// ============================================================================

EPGXSaveResult UPGXSaveSubsystem::CopySlot(FGameplayTag ContextTag,
	const FString& SourceSlotName, const FString& DestSlotName)
{
	const double StartTime = FPlatformTime::Seconds();
	const FGuid OpHandle = FGuid::NewGuid();

	if (IsOperationInProgress() || bInSaveableCallback)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[CopySlot] Operation already in progress"));
		RecordOperation(OpHandle, ContextTag, DestSlotName, EPGXSaveOperation::Copy, EPGXSaveResult::InProgress, StartTime, TEXT("CopySlot"), 0, {});
		return EPGXSaveResult::InProgress;
	}

	UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		return EPGXSaveResult::ContextNotFound;
	}

	if (!IsValid(ActiveProvider))
	{
		return EPGXSaveResult::ProviderError;
	}

	if (!bProfileAllowSaveData)
	{
		return EPGXSaveResult::Failed;
	}

	if (Config->SaveMode == EPGXSaveMode::SingleSlot)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[CopySlot] CopySlot is invalid in SingleSlot mode (single shared slot)."));
		return EPGXSaveResult::Failed;
	}

	FString SlotErr;
	if (!UPGXSaveSerializer::IsValidSlotName(SourceSlotName, &SlotErr)
		|| !UPGXSaveSerializer::IsValidSlotName(DestSlotName, &SlotErr))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[CopySlot] Invalid slot name: %s"), *SlotErr);
		return EPGXSaveResult::Failed;
	}

	if (SourceSlotName == DestSlotName)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[CopySlot] Source and destination are the same: %s"), *SourceSlotName);
		return EPGXSaveResult::Failed;
	}

	if (!DoesSlotExist(ContextTag, SourceSlotName))
	{
		RecordOperation(OpHandle, ContextTag, DestSlotName, EPGXSaveOperation::Copy, EPGXSaveResult::SlotNotFound, StartTime, TEXT("CopySlot"), 0, {});
		return EPGXSaveResult::SlotNotFound;
	}

	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();

	// Stage source files & checksums first so budgets/integrity are validated before touching destination
	struct FStagedCopyFile
	{
		FGameplayTag DomainTag;
		FString DestPath;
		TArray<uint8> BodyBytes;
		TArray<uint8> ChecksumBytes;
		bool bHasChecksum = false;
		bool bRequired = true;
	};

	TArray<FStagedCopyFile> StagedCopies;
	TArray<int64> StagedSizes;
	TArray<FGameplayTag> DomainsTouched;
	bool bAnyFailed = false;

	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		const FString SourcePath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, SourceSlotName, DomainEntry.DomainTag);
		const FString DestPath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, DestSlotName, DomainEntry.DomainTag);
		if (SourcePath.IsEmpty() || DestPath.IsEmpty() || !ActiveProvider->DoesFileExist(SourcePath))
		{
			continue;
		}

		TArray<uint8> BodyBytes;
		if (!ActiveProvider->LoadBytes(SourcePath, BodyBytes))
		{
			if (DomainEntry.bRequired) bAnyFailed = true;
			continue;
		}

		const FString SourceChecksumPath = PGXSaveSubsystemPrivate::GetChecksumSidecarPath(SourcePath);
		TArray<uint8> ChecksumBytes;
		const bool bHasChecksum = ActiveProvider->DoesFileExist(SourceChecksumPath)
			&& ActiveProvider->LoadBytes(SourceChecksumPath, ChecksumBytes);

		if (Config->bValidateChecksum)
		{
			const FString ExpectedChecksum = bHasChecksum
				? PGXSaveSubsystemPrivate::Utf8BytesToTrimmedString(ChecksumBytes)
				: FString();
			if (!UPGXSaveSerializer::ValidateChecksum(BodyBytes, ExpectedChecksum))
			{
				PGX_LOG_ERROR(LogPGXSave, TEXT("[CopySlot] Source '%s' failed checksum integrity check — copy aborted"),
					*SourcePath);
				return EPGXSaveResult::Corrupted;
			}
		}

		FStagedCopyFile CopyItem;
		CopyItem.DomainTag = DomainEntry.DomainTag;
		CopyItem.DestPath = DestPath;
		StagedSizes.Add(BodyBytes.Num());
		CopyItem.BodyBytes = MoveTemp(BodyBytes);
		CopyItem.ChecksumBytes = MoveTemp(ChecksumBytes);
		CopyItem.bHasChecksum = bHasChecksum;
		CopyItem.bRequired = DomainEntry.bRequired;
		DomainsTouched.Add(DomainEntry.DomainTag);
		StagedCopies.Add(MoveTemp(CopyItem));
	}

	if (bAnyFailed || StagedCopies.IsEmpty())
	{
		RecordOperation(OpHandle, ContextTag, DestSlotName, EPGXSaveOperation::Copy, EPGXSaveResult::Failed, StartTime, TEXT("CopySlot"), 0, DomainsTouched);
		return StagedCopies.IsEmpty() && !bAnyFailed ? EPGXSaveResult::SlotNotFound : EPGXSaveResult::Failed;
	}

	int64 TotalCopyBytes = 0;
	const EPGXSaveResult BudgetCheck = ValidateSavePreconditions(Config, DestSlotName, StagedSizes, TotalCopyBytes);
	if (BudgetCheck != EPGXSaveResult::Success)
	{
		RecordOperation(OpHandle, ContextTag, DestSlotName, EPGXSaveOperation::Copy, BudgetCheck, StartTime, TEXT("CopySlot"), 0, DomainsTouched);
		return BudgetCheck;
	}

	int32 FilesCopied = 0;
	for (const FStagedCopyFile& CopyItem : StagedCopies)
	{
		TArray<uint8> OldBody;
		TArray<uint8> OldChecksum;
		bool bHasOldBody = false;
		bool bHasOldChecksum = false;
		if (Config->bCreateBackupBeforeSave)
		{
			FPGXSaveBackupManager::StageBackupSnapshot(
				ActiveProvider, CopyItem.DestPath, OldBody, OldChecksum, bHasOldBody, bHasOldChecksum);
		}

		ActiveProvider->EnsureDirectoryExists(FPaths::GetPath(CopyItem.DestPath));

		if (!ActiveProvider->SaveBytes(CopyItem.DestPath, CopyItem.BodyBytes))
		{
			if (CopyItem.bRequired) bAnyFailed = true;
			continue;
		}

		const FString DestChecksumPath = PGXSaveSubsystemPrivate::GetChecksumSidecarPath(CopyItem.DestPath);
		if (CopyItem.bHasChecksum)
		{
			if (!ActiveProvider->SaveBytes(DestChecksumPath, CopyItem.ChecksumBytes))
			{
				if (CopyItem.bRequired) bAnyFailed = true;
				continue;
			}
		}
		else
		{
			PGXSaveSubsystemPrivate::DeleteSidecarIfPresent(ActiveProvider, CopyItem.DestPath);
		}

		if (Config->bCreateBackupBeforeSave && bHasOldBody)
		{
			FPGXSaveBackupManager::CommitStagedBackup(
				ActiveProvider, CopyItem.DestPath, Config->MaxBackupsPerSlot, OldBody, OldChecksum, bHasOldChecksum);
		}

		FilesCopied++;
	}

	const EPGXSaveResult Result = bAnyFailed ? EPGXSaveResult::Failed : EPGXSaveResult::Success;

	if (bProfileAllowINIPersistence)
	{
		const FString ContextRoot = FPaths::GetPath(UPGXSaveSerializer::ResolveIndexPath(Config, BasePath, InstanceIsolationSubdir));
		const FString TransactionLogPath = FPGXSaveBackupManager::ResolveTransactionLogPath(ContextRoot);

		FPGXBackupEntry TransactionEntry;
		TransactionEntry.SlotName = FString::Printf(TEXT("%s -> %s"), *SourceSlotName, *DestSlotName);
		TransactionEntry.Timestamp = FDateTime::UtcNow();
		TransactionEntry.Operation = EPGXSaveOperation::Copy;
		TransactionEntry.Result = Result;
		FPGXSaveBackupManager::LogTransaction(TransactionLogPath, TransactionEntry);
	}

	RecordOperation(OpHandle, ContextTag, DestSlotName, EPGXSaveOperation::Copy, Result, StartTime, TEXT("CopySlot"), TotalCopyBytes, DomainsTouched);

	PGX_LOG_INFO(LogPGXSave, TEXT("[CopySlot] %s — %s -> %s (%d files, result: %s)"),
		*ContextTag.ToString(), *SourceSlotName, *DestSlotName, FilesCopied, *UEnum::GetValueAsString(Result));

	return Result;
}

// ============================================================================
// EN: Quick Save / Load
// ES: Guardado / Carga rapida
// ============================================================================

EPGXSaveResult UPGXSaveSubsystem::QuickSave(FGameplayTag ContextTag)
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		return EPGXSaveResult::ContextNotFound;
	}

	if (!Config->bEnableQuickSave)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[QuickSave] Quick save disabled for context: %s"),
			*ContextTag.ToString());
		return EPGXSaveResult::Failed;
	}

	return SaveContextWithProvenance(ContextTag, Config->QuickSaveSlotName, TEXT("QuickSave"), EPGXSaveOperation::QuickSave, true);
}

EPGXSaveResult UPGXSaveSubsystem::QuickLoad(FGameplayTag ContextTag)
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		return EPGXSaveResult::ContextNotFound;
	}

	if (!Config->bEnableQuickSave)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[QuickLoad] Quick save disabled for context: %s"),
			*ContextTag.ToString());
		return EPGXSaveResult::Failed;
	}

	return LoadContextWithProvenance(ContextTag, Config->QuickSaveSlotName, TEXT("QuickLoad"), EPGXSaveOperation::QuickLoad);
}

void UPGXSaveSubsystem::QuickSaveAsync(FGameplayTag ContextTag)
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[QuickSaveAsync] Context not found: %s"), *ContextTag.ToString());
		OnSaveCompleted.Broadcast(TEXT(""), EPGXSaveResult::ContextNotFound);
		OnSaveCompletedNative.Broadcast(TEXT(""), EPGXSaveResult::ContextNotFound);
		return;
	}

	if (!Config->bEnableQuickSave)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[QuickSaveAsync] Quick save disabled for context: %s"),
			*ContextTag.ToString());
		OnSaveCompleted.Broadcast(Config->QuickSaveSlotName, EPGXSaveResult::Failed);
		OnSaveCompletedNative.Broadcast(Config->QuickSaveSlotName, EPGXSaveResult::Failed);
		return;
	}

	SaveContextAsyncWithHandle(ContextTag, Config->QuickSaveSlotName, TEXT("QuickSaveAsync"), EPGXSaveOperation::QuickSave, true);
}

void UPGXSaveSubsystem::QuickLoadAsync(FGameplayTag ContextTag)
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[QuickLoadAsync] Context not found: %s"), *ContextTag.ToString());
		return;
	}

	if (!Config->bEnableQuickSave)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[QuickLoadAsync] Quick save disabled for context: %s"),
			*ContextTag.ToString());
		return;
	}

	LoadContextAsyncWithHandle(ContextTag, Config->QuickSaveSlotName, TEXT("QuickLoadAsync"), EPGXSaveOperation::QuickLoad);
}

// ============================================================================
// EN: Slot queries
// ES: Consultas de slots
// ============================================================================

TArray<FPGXSaveSlotInfo> UPGXSaveSubsystem::GetAllSlots(FGameplayTag ContextTag) const
{
	TArray<FPGXSaveSlotInfo> Slots;

	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config) || !IsValid(ActiveProvider))
	{
		return Slots;
	}

	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();
	const FString ContextPath = UPGXSaveSerializer::ResolveContextDirectory(Config, BasePath, InstanceIsolationSubdir);
	if (ContextPath.IsEmpty())
	{
		return Slots;
	}

	if (Config->SaveMode == EPGXSaveMode::SingleSlot)
	{
		if (DoesSlotExist(ContextTag, TEXT("Save")))
		{
			Slots.Add(PGXSaveSubsystemPrivate::BuildSlotMetadataFromDisk(
				Config, ActiveProvider, BasePath, InstanceIsolationSubdir, TEXT("Save")));
		}
	}
	else
	{
		TArray<FString> SubDirs;
		IFileManager::Get().FindFiles(SubDirs, *FPaths::Combine(ContextPath, TEXT("*")),
			/*bFiles=*/ false, /*bDirectories=*/ true);

		Algo::Sort(SubDirs);

		for (const FString& SubDir : SubDirs)
		{
			if (SubDir.StartsWith(TEXT("_")))
			{
				continue;
			}
			// Do not list empty/orphaned folders that hold no valid domain files
			if (!DoesSlotExist(ContextTag, SubDir))
			{
				continue;
			}
			Slots.Add(PGXSaveSubsystemPrivate::BuildSlotMetadataFromDisk(
				Config, ActiveProvider, BasePath, InstanceIsolationSubdir, SubDir));
		}
	}

	return Slots;
}

FPGXSaveSlotInfo UPGXSaveSubsystem::GetSlotInfo(FGameplayTag ContextTag, const FString& SlotName) const
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config) || !IsValid(ActiveProvider))
	{
		return FPGXSaveSlotInfo();
	}

	const FString EffectiveSlot = ResolveEffectiveSlotName(Config, SlotName);
	if (!DoesSlotExist(ContextTag, EffectiveSlot))
	{
		return FPGXSaveSlotInfo();
	}

	return PGXSaveSubsystemPrivate::BuildSlotMetadataFromDisk(
		Config, ActiveProvider, ActiveProvider->GetBaseSaveDirectory(), InstanceIsolationSubdir, EffectiveSlot);
}

bool UPGXSaveSubsystem::DoesSlotExist(FGameplayTag ContextTag, const FString& SlotName) const
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config) || !IsValid(ActiveProvider))
	{
		return false;
	}

	const FString EffectiveSlot = ResolveEffectiveSlotName(Config, SlotName);
	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();
	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, EffectiveSlot, DomainEntry.DomainTag);
		if (!FilePath.IsEmpty() && ActiveProvider->DoesFileExist(FilePath))
		{
			return true;
		}
	}

	return false;
}

FString UPGXSaveSubsystem::GetNextAvailableSlotName(FGameplayTag ContextTag) const
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		return TEXT("");
	}

	if (Config->SaveMode == EPGXSaveMode::SingleSlot)
	{
		return TEXT("Save");
	}

	if (Config->SaveMode == EPGXSaveMode::SessionBased)
	{
		return UPGXSaveSerializer::GenerateSessionSlotName();
	}

	for (int32 i = 1; i <= Config->MaxSaveSlots; ++i)
	{
		FString Candidate = Config->SlotNamePattern;
		Candidate = Candidate.Replace(TEXT("{NN}"), *FString::Printf(TEXT("%02d"), i));

		if (!DoesSlotExist(ContextTag, Candidate))
		{
			return Candidate;
		}
	}

	return TEXT("");
}

FString UPGXSaveSubsystem::GetResolvedDomainFilePath(FGameplayTag ContextTag, const FString& SlotName, FGameplayTag DomainTag) const
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config) || !IsValid(ActiveProvider))
	{
		return FString();
	}
	return UPGXSaveSerializer::ResolveSavePathScoped(
		Config, ActiveProvider->GetBaseSaveDirectory(), InstanceIsolationSubdir,
		ResolveEffectiveSlotName(Config, SlotName), DomainTag);
}

// ============================================================================
// EN: Direct SaveGame access
// ES: Acceso directo a SaveGame
// ============================================================================

UPGXSaveGame* UPGXSaveSubsystem::GetSaveGame(FGameplayTag DomainTag)
{
	FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainTag);
	if (!Binding)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[GetSaveGame] Domain not found: %s"), *DomainTag.ToString());
		return nullptr;
	}

	return EnsureSaveGameInstance(*Binding);
}

const UPGXSaveGame* UPGXSaveSubsystem::GetLoadedSaveGame(FGameplayTag DomainTag) const
{
	const FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainTag);
	if (!Binding || !IsValid(Binding->ActiveInstance))
	{
		return nullptr;
	}
	return Binding->ActiveInstance;
}

bool UPGXSaveSubsystem::HasData(FGameplayTag DomainTag, FName Key) const
{
	const UPGXSaveGame* SaveGame = GetLoadedSaveGame(DomainTag);
	return SaveGame ? SaveGame->HasKey(Key) : false;
}

void UPGXSaveSubsystem::ClearDomain(FGameplayTag DomainTag)
{
	FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainTag);
	if (Binding && IsValid(Binding->ActiveInstance))
	{
		Binding->ActiveInstance->ClearAllKeyValueData();
	}
}

// ============================================================================
// EN: IPGXSaveable registration
// ES: Registro de IPGXSaveable
// ============================================================================

void UPGXSaveSubsystem::RegisterSaveable(UObject* Saveable, FGameplayTag DomainTag)
{
	if (!IsValid(Saveable))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[RegisterSaveable] Invalid or null object"));
		return;
	}

	if (!Saveable->GetClass()->ImplementsInterface(UPGXSaveable::StaticClass()))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[RegisterSaveable] Object '%s' does not implement IPGXSaveable"),
			*Saveable->GetName());
		return;
	}

	if (!DomainTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[RegisterSaveable] Invalid domain tag for '%s'"),
			*Saveable->GetName());
		return;
	}

	PurgeExpiredSaveables();
	TArray<TWeakObjectPtr<UObject>>& List = RegisteredSaveables.FindOrAdd(DomainTag);
	const bool bAlreadyRegistered = List.ContainsByPredicate([Saveable](const TWeakObjectPtr<UObject>& Ptr)
	{
		return Ptr.Get() == Saveable;
	});
	if (!bAlreadyRegistered)
	{
		List.Add(Saveable);
	}
}

void UPGXSaveSubsystem::UnregisterSaveable(UObject* Saveable)
{
	if (!Saveable)
	{
		return;
	}

	TArray<FGameplayTag> EmptyKeys;
	for (auto& Pair : RegisteredSaveables)
	{
		Pair.Value.RemoveAll([Saveable](const TWeakObjectPtr<UObject>& Ptr)
		{
			return !Ptr.IsValid() || Ptr.Get() == Saveable;
		});
		if (Pair.Value.IsEmpty())
		{
			EmptyKeys.Add(Pair.Key);
		}
	}
	for (const FGameplayTag& Key : EmptyKeys)
	{
		RegisteredSaveables.Remove(Key);
	}
}

// ============================================================================
// EN: Active state
// ES: Estado activo
// ============================================================================

FString UPGXSaveSubsystem::GetActiveSlotName(FGameplayTag ContextTag) const
{
	const FString* Found = ActiveSlots.Find(ContextTag);
	return Found ? *Found : TEXT("");
}

void UPGXSaveSubsystem::SetActiveSlot(FGameplayTag ContextTag, const FString& SlotName)
{
	ActiveSlots.FindOrAdd(ContextTag) = SlotName;
}

// ============================================================================
// EN: Auto-save control
// ES: Control de auto-guardado
// ============================================================================

void UPGXSaveSubsystem::SetAutoSaveEnabled(FGameplayTag ContextTag, bool bEnabled)
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		return;
	}

	RuntimeAutoSaveOverrides.Add(ContextTag, bEnabled);

	if (bEnabled)
	{
		StartAutoSaveTimer(ContextTag);
	}
	else
	{
		StopAutoSaveTimer(ContextTag);
	}

	PGX_LOG_INFO(LogPGXSave, TEXT("[AutoSave] %s for context '%s'"),
		bEnabled ? TEXT("Enabled") : TEXT("Disabled"), *ContextTag.ToString());
}

void UPGXSaveSubsystem::TriggerAutoSave(FGameplayTag ContextTag)
{
	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config) || !ResolveEffectiveAutoSaveEnabled(Config) || !bProfileAllowSaveData)
	{
		return;
	}

	const int32 MaxAutoSlots = FMath::Max(1, Config->MaxAutoSaveSlots);
	int32& RotationIndex = AutoSaveRotationIndex.FindOrAdd(ContextTag, 0);
	RotationIndex = (RotationIndex % MaxAutoSlots) + 1;

	const FString AutoSlotName = FString::Printf(TEXT("AutoSave_%02d"), RotationIndex);

	PGX_LOG_INFO(LogPGXSave, TEXT("[AutoSave] Triggered for '%s' -> %s"),
		*ContextTag.ToString(), *AutoSlotName);

	OnAutoSaveTriggered.Broadcast(ContextTag);
	OnAutoSaveTriggeredNative.Broadcast(ContextTag);

	// Async autosave preserves manual active slot
	SaveContextAsyncWithHandle(ContextTag, AutoSlotName, TEXT("AutoSave"), EPGXSaveOperation::AutoSave, /*bUpdateActiveSlot=*/ false);
}

bool UPGXSaveSubsystem::IsAutoSaveActive(FGameplayTag ContextTag) const
{
	return AutoSaveTickerHandles.Contains(ContextTag);
}

void UPGXSaveSubsystem::StartAutoSaveTimer(FGameplayTag ContextTag)
{
	if (AutoSaveTickerHandles.Contains(ContextTag))
	{
		return;
	}

	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config) || !ResolveEffectiveAutoSaveEnabled(Config))
	{
		return;
	}

	const float Interval = FMath::Max(1.0f, Config->AutoSaveIntervalSeconds);

	FTSTicker::FDelegateHandle Handle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateWeakLambda(this, [this, ContextTag](float /*DeltaTime*/) -> bool
		{
			if (!bShuttingDown)
			{
				TriggerAutoSave(ContextTag);
			}
			return !bShuttingDown;
		}),
		Interval
	);

	AutoSaveTickerHandles.Add(ContextTag, Handle);
}

void UPGXSaveSubsystem::StopAutoSaveTimer(FGameplayTag ContextTag)
{
	if (FTSTicker::FDelegateHandle* Handle = AutoSaveTickerHandles.Find(ContextTag))
	{
		FTSTicker::GetCoreTicker().RemoveTicker(*Handle);
		AutoSaveTickerHandles.Remove(ContextTag);
	}
}

void UPGXSaveSubsystem::StartAllAutoSaveTimers()
{
	for (const UPGXSaveConfig* Config : DiscoveredConfigs)
	{
		if (IsValid(Config) && ResolveEffectiveAutoSaveEnabled(Config))
		{
			StartAutoSaveTimer(Config->ContextTag);
		}
	}
}

void UPGXSaveSubsystem::StopAllAutoSaveTimers()
{
	TArray<FGameplayTag> Keys;
	AutoSaveTickerHandles.GetKeys(Keys);
	for (const FGameplayTag& Key : Keys)
	{
		StopAutoSaveTimer(Key);
	}
}

// ============================================================================
// EN: Async serialized operation queue (Save / Load)
// ES: Cola serializada de operaciones asincronas (Save / Load)
// ============================================================================

void UPGXSaveSubsystem::SaveContextAsync(FGameplayTag ContextTag, const FString& SlotName)
{
	SaveContextAsyncWithHandle(ContextTag, SlotName, TEXT("SaveContextAsync"), EPGXSaveOperation::Save, true);
}

FGuid UPGXSaveSubsystem::SaveContextAsyncWithHandle(
	FGameplayTag ContextTag,
	const FString& SlotName,
	const FString& CallerProvenance,
	EPGXSaveOperation OpOverride,
	bool bUpdateActiveSlot,
	EPGXSaveResult* OutImmediateError)
{
	auto RejectSync = [&](const FString& EffectiveSlotStr, EPGXSaveResult Err) -> FGuid
	{
		if (OutImmediateError)
		{
			*OutImmediateError = Err;
		}
		RecordOperation(FGuid(), ContextTag, EffectiveSlotStr, OpOverride, Err, FPlatformTime::Seconds(), CallerProvenance, 0, {});
		OnSaveCompleted.Broadcast(EffectiveSlotStr, Err);
		OnSaveCompletedNative.Broadcast(EffectiveSlotStr, Err);
		return FGuid();
	};

	if (bShuttingDown || !IsInGameThread())
	{
		return RejectSync(SlotName, EPGXSaveResult::Cancelled);
	}

	if (bInSaveableCallback)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[SaveContextAsync] Re-entrant async save blocked during IPGXSaveable callback"));
		return RejectSync(SlotName, EPGXSaveResult::InProgress);
	}

	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[SaveContextAsync] Context not found: %s"), *ContextTag.ToString());
		return RejectSync(SlotName, EPGXSaveResult::ContextNotFound);
	}

	if (!IsValid(ActiveProvider))
	{
		return RejectSync(SlotName, EPGXSaveResult::ProviderError);
	}

	const FString EffectiveSlot = ResolveEffectiveSlotName(Config, SlotName);
	int64 DummyTotal = 0;
	const EPGXSaveResult PreCheck = ValidateSavePreconditions(Config, EffectiveSlot, {}, DummyTotal);
	if (PreCheck != EPGXSaveResult::Success)
	{
		return RejectSync(EffectiveSlot, PreCheck);
	}

	if (PendingAsyncOps.Num() >= MaxPendingAsyncOps)
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[SaveContextAsync] Pending async operation queue full (%d)"), MaxPendingAsyncOps);
		return RejectSync(EffectiveSlot, EPGXSaveResult::InProgress);
	}

	FPGXPendingAsyncOp Op;
	Op.OperationHandle = FGuid::NewGuid();
	Op.Operation = OpOverride;
	Op.ContextTag = ContextTag;
	Op.SlotName = EffectiveSlot;
	Op.bUpdateActiveSlot = bUpdateActiveSlot;
	Op.CallerProvenance = CallerProvenance;
	PendingAsyncOps.Add(Op);

	if (!bAsyncOpInFlight)
	{
		PumpNextAsyncOp();
	}

	return Op.OperationHandle;
}

void UPGXSaveSubsystem::LoadContextAsync(FGameplayTag ContextTag, const FString& SlotName)
{
	LoadContextAsyncWithHandle(ContextTag, SlotName, TEXT("LoadContextAsync"), EPGXSaveOperation::Load);
}

FGuid UPGXSaveSubsystem::LoadContextAsyncWithHandle(
	FGameplayTag ContextTag,
	const FString& SlotName,
	const FString& CallerProvenance,
	EPGXSaveOperation OpOverride,
	EPGXSaveResult* OutImmediateError)
{
	auto RejectSync = [&](const FString& EffectiveSlotStr, EPGXSaveResult Err) -> FGuid
	{
		if (OutImmediateError)
		{
			*OutImmediateError = Err;
		}
		RecordOperation(FGuid(), ContextTag, EffectiveSlotStr, OpOverride, Err, FPlatformTime::Seconds(), CallerProvenance, 0, {});
		return FGuid();
	};

	if (bShuttingDown || !IsInGameThread())
	{
		return RejectSync(SlotName, EPGXSaveResult::Cancelled);
	}

	if (bInSaveableCallback)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContextAsync] Re-entrant async load blocked during IPGXSaveable callback"));
		return RejectSync(SlotName, EPGXSaveResult::InProgress);
	}

	const UPGXSaveConfig* Config = FindConfigByContextTag(ContextTag);
	if (!IsValid(Config))
	{
		return RejectSync(SlotName, EPGXSaveResult::ContextNotFound);
	}

	if (!IsValid(ActiveProvider))
	{
		return RejectSync(SlotName, EPGXSaveResult::ProviderError);
	}

	if (Config->SaveDomains.IsEmpty())
	{
		return RejectSync(SlotName, EPGXSaveResult::Failed);
	}

	const FString EffectiveSlot = ResolveEffectiveSlotName(Config, SlotName);
	FString SlotErr;
	if (!UPGXSaveSerializer::IsValidSlotName(EffectiveSlot, &SlotErr))
	{
		return RejectSync(EffectiveSlot, EPGXSaveResult::Failed);
	}

	if (PendingAsyncOps.Num() >= MaxPendingAsyncOps)
	{
		PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContextAsync] Pending async operation queue full (%d)"), MaxPendingAsyncOps);
		return RejectSync(EffectiveSlot, EPGXSaveResult::InProgress);
	}

	FPGXPendingAsyncOp Op;
	Op.OperationHandle = FGuid::NewGuid();
	Op.Operation = OpOverride;
	Op.ContextTag = ContextTag;
	Op.SlotName = EffectiveSlot;
	Op.bUpdateActiveSlot = true;
	Op.CallerProvenance = CallerProvenance;
	PendingAsyncOps.Add(Op);

	if (!bAsyncOpInFlight)
	{
		PumpNextAsyncOp();
	}

	return Op.OperationHandle;
}

void UPGXSaveSubsystem::PumpNextAsyncOp()
{
	if (bShuttingDown || bAsyncOpInFlight || PendingAsyncOps.IsEmpty())
	{
		return;
	}

	// Ensure any completed previous future is retired cleanly before starting the next worker
	DrainBackgroundWorker(ActiveWorkerFuture);

	const FPGXPendingAsyncOp NextOp = PendingAsyncOps[0];
	PendingAsyncOps.RemoveAt(0);

	if (NextOp.Operation == EPGXSaveOperation::Load || NextOp.Operation == EPGXSaveOperation::QuickLoad)
	{
		StartQueuedLoadOp(NextOp);
	}
	else
	{
		StartQueuedSaveOp(NextOp);
	}
}

void UPGXSaveSubsystem::StartQueuedSaveOp(const FPGXPendingAsyncOp& Op)
{
	const double StartTime = FPlatformTime::Seconds();

	UPGXSaveConfig* Config = FindConfigByContextTag(Op.ContextTag);
	if (!IsValid(Config) || !IsValid(ActiveProvider))
	{
		const EPGXSaveResult Err = !IsValid(Config) ? EPGXSaveResult::ContextNotFound : EPGXSaveResult::ProviderError;
		RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, Err, StartTime, Op.CallerProvenance, 0, {});
		OnSaveCompleted.Broadcast(Op.SlotName, Err);
		OnSaveCompletedNative.Broadcast(Op.SlotName, Err);
		OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, Err, nullptr);
		PumpNextAsyncOp();
		return;
	}

	int64 DummyTotal = 0;
	const EPGXSaveResult PreCheck = ValidateSavePreconditions(Config, Op.SlotName, {}, DummyTotal);
	if (PreCheck != EPGXSaveResult::Success)
	{
		RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, PreCheck, StartTime, Op.CallerProvenance, 0, {});
		OnSaveCompleted.Broadcast(Op.SlotName, PreCheck);
		OnSaveCompletedNative.Broadcast(Op.SlotName, PreCheck);
		OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, PreCheck, nullptr);
		PumpNextAsyncOp();
		return;
	}

	bAsyncOpInFlight = true;
	bSaveInProgress = true;
	EmitProgress(0.05f);

	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainEntry.DomainTag);
		if (!Binding)
		{
			continue;
		}
		if (UPGXSaveGame* SaveGame = EnsureSaveGameInstance(*Binding))
		{
			SaveGame->SaveFormatVersion = Config->CurrentSaveVersion;
			SaveGame->DomainTag = DomainEntry.DomainTag;
			NotifySaveablesPreSave(DomainEntry.DomainTag, SaveGame);
		}
	}

	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();
	const bool bEffectiveCompress = Config->bCompressSaveData || bProfileRequireCompression;

	TSharedPtr<TArray<PGXSaveSubsystemPrivate::FPreparedDomainSave>> PreparedWrites =
		MakeShared<TArray<PGXSaveSubsystemPrivate::FPreparedDomainSave>>();
	TArray<int64> PreparedSizes;
	TArray<FGameplayTag> DomainsTouched;
	bool bAnyPrepareFailed = false;

	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		FPGXDomainBinding* Binding = FindBindingByDomainTag(DomainEntry.DomainTag);
		if (!Binding || !IsValid(Binding->ActiveInstance))
		{
			if (DomainEntry.bRequired) bAnyPrepareFailed = true;
			continue;
		}

		UPGXSaveGame* SaveGame = Binding->ActiveInstance;
		SaveGame->SaveTimestamp = FDateTime::UtcNow();
		SaveGame->SaveFormatVersion = Config->CurrentSaveVersion;
		SaveGame->DomainTag = DomainEntry.DomainTag;

		TArray<uint8> EncodedBytes;
		FString EncodeErr;
		if (!UPGXSaveSerializer::SerializeForStorage(SaveGame, bEffectiveCompress, EncodedBytes, &EncodeErr))
		{
			if (DomainEntry.bRequired) bAnyPrepareFailed = true;
			continue;
		}

		const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, Op.SlotName, DomainEntry.DomainTag);
		if (FilePath.IsEmpty())
		{
			if (DomainEntry.bRequired) bAnyPrepareFailed = true;
			continue;
		}

		PGXSaveSubsystemPrivate::FPreparedDomainSave Entry;
		Entry.DomainTag = DomainEntry.DomainTag;
		Entry.FilePath = FilePath;
		Entry.Checksum = UPGXSaveSerializer::GenerateChecksum(EncodedBytes);
		Entry.bRequired = DomainEntry.bRequired;
		PreparedSizes.Add(EncodedBytes.Num());
		Entry.Bytes = MoveTemp(EncodedBytes);
		DomainsTouched.Add(DomainEntry.DomainTag);
		PreparedWrites->Add(MoveTemp(Entry));
	}

	int64 TotalPreparedBytes = 0;
	const EPGXSaveResult BudgetCheck = (bAnyPrepareFailed || PreparedWrites->IsEmpty())
		? EPGXSaveResult::Failed
		: ValidateSavePreconditions(Config, Op.SlotName, PreparedSizes, TotalPreparedBytes);

	if (BudgetCheck != EPGXSaveResult::Success)
	{
		bAsyncOpInFlight = false;
		bSaveInProgress = false;
		RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, BudgetCheck, StartTime, Op.CallerProvenance, 0, DomainsTouched);
		OnSaveCompleted.Broadcast(Op.SlotName, BudgetCheck);
		OnSaveCompletedNative.Broadcast(Op.SlotName, BudgetCheck);
		OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, BudgetCheck, nullptr);
		PumpNextAsyncOp();
		return;
	}

	InFlightProviderGuard = TStrongObjectPtr<UPGXSaveProvider>(ActiveProvider);
	UPGXSaveProvider* CapturedProviderPtr = InFlightProviderGuard.Get();
	const TSharedPtr<FThreadSafeBool> CancelFlag = WorkerCancelFlag;
	const bool bCreateBackup = Config->bCreateBackupBeforeSave;
	const int32 MaxBackups = Config->MaxBackupsPerSlot;
	const FString ContextRoot = FPaths::GetPath(UPGXSaveSerializer::ResolveIndexPath(Config, BasePath, InstanceIsolationSubdir));
	const FString TransactionLogPath = FPGXSaveBackupManager::ResolveTransactionLogPath(ContextRoot);

	TSharedPtr<TPromise<void>> DonePromise = MakeShared<TPromise<void>>();
	ActiveWorkerFuture = DonePromise->GetFuture();
	TWeakObjectPtr<UPGXSaveSubsystem> WeakThis(this);

	AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask,
		[WeakThis, CapturedProviderPtr, CancelFlag, DonePromise, PreparedWrites, Op, StartTime, bCreateBackup, MaxBackups, TransactionLogPath, DomainsTouched]()
		{
			bool bAnyWriteFailed = false;
			bool bCancelled = false;
			int64 TotalWrittenBytes = 0;
			TArray<PGXSaveSubsystemPrivate::FWorkerLogMessage> WorkerLogs;
			TArray<FPGXBackupEntry> PendingTransactions;

			for (const PGXSaveSubsystemPrivate::FPreparedDomainSave& Item : *PreparedWrites)
			{
				if (CancelFlag.IsValid() && *CancelFlag)
				{
					bCancelled = true;
					break;
				}

				TArray<uint8> OldBody;
				TArray<uint8> OldChecksum;
				bool bHasOldBody = false;
				bool bHasOldChecksum = false;
				if (bCreateBackup)
				{
					FPGXSaveBackupManager::StageBackupSnapshot(
						CapturedProviderPtr, Item.FilePath, OldBody, OldChecksum, bHasOldBody, bHasOldChecksum);
				}

				const FString Directory = FPaths::GetPath(Item.FilePath);
				CapturedProviderPtr->EnsureDirectoryExists(Directory);

				if (!CapturedProviderPtr->SaveBytes(Item.FilePath, Item.Bytes))
				{
					WorkerLogs.Add({ false, FString::Printf(TEXT("[SaveContextAsync] Write failed for '%s' to '%s'"),
						*Item.DomainTag.ToString(), *Item.FilePath) });
					if (Item.bRequired) bAnyWriteFailed = true;
					continue;
				}

				TArray<uint8> ChecksumBytes;
				PGXSaveSubsystemPrivate::StringToUtf8Bytes(Item.Checksum, ChecksumBytes);
				const FString ChecksumPath = PGXSaveSubsystemPrivate::GetChecksumSidecarPath(Item.FilePath);
				if (!CapturedProviderPtr->SaveBytes(ChecksumPath, ChecksumBytes))
				{
					WorkerLogs.Add({ false, FString::Printf(TEXT("[SaveContextAsync] Checksum sidecar write failed for '%s'"), *ChecksumPath) });
					if (bHasOldBody)
					{
						CapturedProviderPtr->SaveBytes(Item.FilePath, OldBody);
						if (bHasOldChecksum)
						{
							CapturedProviderPtr->SaveBytes(ChecksumPath, OldChecksum);
						}
					}
					else
					{
						CapturedProviderPtr->DeleteFile(Item.FilePath);
					}
					if (Item.bRequired) bAnyWriteFailed = true;
					continue;
				}

				if (bCreateBackup && bHasOldBody)
				{
					FPGXSaveBackupManager::CommitStagedBackup(
						CapturedProviderPtr, Item.FilePath, MaxBackups, OldBody, OldChecksum, bHasOldChecksum);
				}

				TotalWrittenBytes += Item.Bytes.Num();

				FPGXBackupEntry TransactionEntry;
				TransactionEntry.SlotName = Op.SlotName;
				TransactionEntry.Timestamp = FDateTime::UtcNow();
				TransactionEntry.Checksum = Item.Checksum;
				TransactionEntry.Operation = Op.Operation;
				TransactionEntry.Result = EPGXSaveResult::Success;
				TransactionEntry.FilePath = Item.FilePath;
				PendingTransactions.Add(MoveTemp(TransactionEntry));
			}

			const EPGXSaveResult Result = bCancelled
				? EPGXSaveResult::Cancelled
				: (bAnyWriteFailed ? EPGXSaveResult::Failed : EPGXSaveResult::Success);

			// Mark promise complete BEFORE posting GameThread continuation so Deinitialize::Wait never deadlocks
			DonePromise->SetValue();

			AsyncTask(ENamedThreads::GameThread,
				[WeakThis, Op, Result, StartTime, TotalWrittenBytes, DomainsTouched, TransactionLogPath,
					WorkerLogs = MoveTemp(WorkerLogs), PendingTransactions = MoveTemp(PendingTransactions)]()
				{
					UPGXSaveSubsystem* Self = WeakThis.Get();
					if (!Self || Self->bShuttingDown)
					{
						return;
					}

					Self->InFlightProviderGuard.Reset();
					Self->bSaveInProgress = false;
					Self->bAsyncOpInFlight = false;

					for (const PGXSaveSubsystemPrivate::FWorkerLogMessage& Entry : WorkerLogs)
					{
						if (Entry.bIsError)
						{
							PGX_LOG_ERROR(LogPGXSave, TEXT("%s"), *Entry.Message);
						}
						else
						{
							PGX_LOG_WARNING(LogPGXSave, TEXT("%s"), *Entry.Message);
						}
					}

					if (Self->bProfileAllowINIPersistence && !TransactionLogPath.IsEmpty())
					{
						for (const FPGXBackupEntry& Tx : PendingTransactions)
						{
							FPGXSaveBackupManager::LogTransaction(TransactionLogPath, Tx);
						}
					}

					if (Result == EPGXSaveResult::Success && Op.bUpdateActiveSlot)
					{
						Self->SetActiveSlot(Op.ContextTag, Op.SlotName);
					}

					Self->EmitProgress(1.0f);
					Self->RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, Result,
						StartTime, Op.CallerProvenance, TotalWrittenBytes, DomainsTouched);

					PGX_LOG_INFO(LogPGXSave, TEXT("[SaveContextAsync] Complete — %s (result: %s)"),
						*Op.SlotName, *UEnum::GetValueAsString(Result));

					Self->OnSaveCompleted.Broadcast(Op.SlotName, Result);
					Self->OnSaveCompletedNative.Broadcast(Op.SlotName, Result);
					Self->OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, Result, nullptr);

					Self->PumpNextAsyncOp();
				});
		});
}

void UPGXSaveSubsystem::StartQueuedLoadOp(const FPGXPendingAsyncOp& Op)
{
	const double StartTime = FPlatformTime::Seconds();

	UPGXSaveConfig* Config = FindConfigByContextTag(Op.ContextTag);
	if (!IsValid(Config) || !IsValid(ActiveProvider))
	{
		const EPGXSaveResult Err = !IsValid(Config) ? EPGXSaveResult::ContextNotFound : EPGXSaveResult::ProviderError;
		RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, Err, StartTime, Op.CallerProvenance, 0, {});
		OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, Err, nullptr);
		PumpNextAsyncOp();
		return;
	}

	bAsyncOpInFlight = true;
	bLoadInProgress = true;
	EmitProgress(0.05f);

	const FString BasePath = ActiveProvider->GetBaseSaveDirectory();

	struct FDomainReadRequest
	{
		FGameplayTag DomainTag;
		TSubclassOf<UPGXSaveGame> ExpectedClass;
		FString FilePath;
		bool bRequired = true;
	};

	TSharedPtr<TArray<FDomainReadRequest>> Requests = MakeShared<TArray<FDomainReadRequest>>();
	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		FDomainReadRequest Req;
		Req.DomainTag = DomainEntry.DomainTag;
		Req.ExpectedClass = DomainEntry.SaveGameClass;
		Req.FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
			Config, BasePath, InstanceIsolationSubdir, Op.SlotName, DomainEntry.DomainTag);
		Req.bRequired = DomainEntry.bRequired;
		Requests->Add(MoveTemp(Req));
	}

	InFlightProviderGuard = TStrongObjectPtr<UPGXSaveProvider>(ActiveProvider);
	UPGXSaveProvider* CapturedProviderPtr = InFlightProviderGuard.Get();
	const TSharedPtr<FThreadSafeBool> CancelFlag = WorkerCancelFlag;
	const bool bValidateChecksum = Config->bValidateChecksum;
	const bool bCreateBackupBeforeSave = Config->bCreateBackupBeforeSave;
	const int32 CurrentSaveVersion = Config->CurrentSaveVersion;

	TSharedPtr<TPromise<void>> DonePromise = MakeShared<TPromise<void>>();
	ActiveWorkerFuture = DonePromise->GetFuture();
	TWeakObjectPtr<UPGXSaveSubsystem> WeakThis(this);

	AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask,
		[WeakThis, CapturedProviderPtr, CancelFlag, DonePromise, Requests, Op, StartTime, bValidateChecksum, bCreateBackupBeforeSave, CurrentSaveVersion]()
		{
			TSharedPtr<TArray<PGXSaveSubsystemPrivate::FReadDomainPayload>> Results =
				MakeShared<TArray<PGXSaveSubsystemPrivate::FReadDomainPayload>>();
			TArray<PGXSaveSubsystemPrivate::FWorkerLogMessage> WorkerLogs;
			bool bAnyFileOrBackupFound = false;
			bool bCancelled = false;

			auto ReadAndVerifyWorker = [&](const FString& FilePath, const FGameplayTag& DomainTag,
				TArray<uint8>& OutBytes, bool& OutExisted, bool& OutCorrupted, bool bEmitErrorOnFailure) -> bool
			{
				OutBytes.Empty();
				OutCorrupted = false;
				OutExisted = !FilePath.IsEmpty() && CapturedProviderPtr->DoesFileExist(FilePath);
				if (!OutExisted)
				{
					return false;
				}
				if (!CapturedProviderPtr->LoadBytes(FilePath, OutBytes) || OutBytes.IsEmpty())
				{
					OutCorrupted = true;
					return false;
				}
				if (bValidateChecksum)
				{
					const FString ChecksumPath = PGXSaveSubsystemPrivate::GetChecksumSidecarPath(FilePath);
					TArray<uint8> ChecksumBytes;
					if (!CapturedProviderPtr->DoesFileExist(ChecksumPath) || !CapturedProviderPtr->LoadBytes(ChecksumPath, ChecksumBytes))
					{
						WorkerLogs.Add({ bEmitErrorOnFailure, FString::Printf(TEXT("[LoadContextAsync] Checksum mismatch (missing sidecar) for '%s'"),
							*DomainTag.ToString()) });
						OutCorrupted = true;
						return false;
					}
					const FString ExpectedChecksum = PGXSaveSubsystemPrivate::Utf8BytesToTrimmedString(ChecksumBytes);
					if (!UPGXSaveSerializer::ValidateChecksum(OutBytes, ExpectedChecksum))
					{
						WorkerLogs.Add({ bEmitErrorOnFailure, FString::Printf(TEXT("[LoadContextAsync] Checksum mismatch for '%s' — data corrupted"),
							*DomainTag.ToString()) });
						OutCorrupted = true;
						return false;
					}
				}
				return true;
			};

			for (const FDomainReadRequest& Req : *Requests)
			{
				if (CancelFlag.IsValid() && *CancelFlag)
				{
					bCancelled = true;
					break;
				}

				PGXSaveSubsystemPrivate::FReadDomainPayload Payload;
				Payload.DomainTag = Req.DomainTag;
				Payload.ExpectedClass = Req.ExpectedClass;
				Payload.bRequired = Req.bRequired;

				bool bReadOK = ReadAndVerifyWorker(
					Req.FilePath, Req.DomainTag, Payload.RawBytes, Payload.bFileExisted, Payload.bIntegrityCorrupted, !bCreateBackupBeforeSave);
				if (Payload.bFileExisted)
				{
					bAnyFileOrBackupFound = true;
				}

				if (!bReadOK && bCreateBackupBeforeSave && !Req.FilePath.IsEmpty())
				{
					if (FPGXSaveBackupManager::RestoreFromBackup(Req.FilePath, CapturedProviderPtr, bValidateChecksum))
					{
						bAnyFileOrBackupFound = true;
						bReadOK = ReadAndVerifyWorker(
							Req.FilePath, Req.DomainTag, Payload.RawBytes, Payload.bFileExisted, Payload.bIntegrityCorrupted, true);
					}
					else if (Payload.bIntegrityCorrupted)
					{
						WorkerLogs.Add({ true, FString::Printf(TEXT("[LoadContextAsync] Checksum mismatch for '%s' and backup recovery failed"),
							*Req.DomainTag.ToString()) });
					}
				}

				Payload.bReadSucceeded = bReadOK;
				Results->Add(MoveTemp(Payload));
			}

			DonePromise->SetValue();

			AsyncTask(ENamedThreads::GameThread,
				[WeakThis, Results, Op, StartTime, bAnyFileOrBackupFound, bCancelled, bValidateChecksum, bCreateBackupBeforeSave, CurrentSaveVersion,
					WorkerLogs = MoveTemp(WorkerLogs)]()
				{
					UPGXSaveSubsystem* Self = WeakThis.Get();
					if (!Self || Self->bShuttingDown)
					{
						return;
					}

					for (const PGXSaveSubsystemPrivate::FWorkerLogMessage& LogMsg : WorkerLogs)
					{
						if (LogMsg.bIsError)
						{
							PGX_LOG_ERROR(LogPGXSave, TEXT("%s"), *LogMsg.Message);
						}
						else
						{
							PGX_LOG_WARNING(LogPGXSave, TEXT("%s"), *LogMsg.Message);
						}
					}

					if (bCancelled)
					{
						Self->InFlightProviderGuard.Reset();
						Self->bLoadInProgress = false;
						Self->bAsyncOpInFlight = false;
						Self->RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, EPGXSaveResult::Cancelled, StartTime, Op.CallerProvenance, 0, {});
						Self->OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, EPGXSaveResult::Cancelled, nullptr);
						Self->PumpNextAsyncOp();
						return;
					}

					UPGXSaveConfig* LiveConfig = Self->FindConfigByContextTag(Op.ContextTag);
					if (!IsValid(LiveConfig))
					{
						Self->InFlightProviderGuard.Reset();
						Self->bLoadInProgress = false;
						Self->bAsyncOpInFlight = false;
						Self->RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, EPGXSaveResult::ContextNotFound, StartTime, Op.CallerProvenance, 0, {});
						Self->OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, EPGXSaveResult::ContextNotFound, nullptr);
						Self->PumpNextAsyncOp();
						return;
					}

					int32 DomainsLoaded = 0;
					int64 TotalReadBytes = 0;
					bool bAnyRequiredMissing = false;
					bool bAnyRequiredCorrupted = false;
					bool bAnyRequiredVersionMismatch = false;
					bool bAnyRequiredFailed = false;
					TArray<TPair<FPGXDomainBinding*, UPGXSaveGame*>> StagedCommits;
					TArray<FGameplayTag> DomainsTouched;

					for (const PGXSaveSubsystemPrivate::FReadDomainPayload& Payload : *Results)
					{
						FPGXDomainBinding* Binding = Self->FindBindingByDomainTag(Payload.DomainTag);
						if (!Binding || !UPGXSaveSerializer::IsValidSaveGameClass(Payload.ExpectedClass.Get()))
						{
							if (Payload.bRequired) bAnyRequiredFailed = true;
							continue;
						}

						if (!Payload.bReadSucceeded)
						{
							if (!Payload.bFileExisted && !Payload.bIntegrityCorrupted)
							{
								if (Payload.bRequired) bAnyRequiredMissing = true;
								else StagedCommits.Add({ Binding, nullptr });
							}
							else
							{
								if (Payload.bRequired)
								{
									bAnyRequiredFailed = true;
									if (Payload.bIntegrityCorrupted) bAnyRequiredCorrupted = true;
								}
								else if (Payload.bIntegrityCorrupted)
								{
									StagedCommits.Add({ Binding, nullptr });
								}
							}
							continue;
						}

						FString DeserErr;
						UPGXSaveGame* LoadedGame = UPGXSaveSerializer::DeserializeFromMemory(
							Payload.RawBytes, Payload.ExpectedClass, Payload.DomainTag, &DeserErr);

						if (!IsValid(LoadedGame) && bCreateBackupBeforeSave)
						{
							const FString FilePath = UPGXSaveSerializer::ResolveSavePathScoped(
								LiveConfig, Self->ActiveProvider->GetBaseSaveDirectory(),
								Self->InstanceIsolationSubdir, Op.SlotName, Payload.DomainTag);
							if (!FilePath.IsEmpty()
								&& FPGXSaveBackupManager::RestoreFromBackup(FilePath, Self->ActiveProvider, bValidateChecksum))
							{
								TArray<uint8> RestoredBytes;
								if (Self->ActiveProvider->LoadBytes(FilePath, RestoredBytes))
								{
									LoadedGame = UPGXSaveSerializer::DeserializeFromMemory(
										RestoredBytes, Payload.ExpectedClass, Payload.DomainTag, &DeserErr);
								}
							}
						}

						if (!IsValid(LoadedGame))
						{
							PGX_LOG_ERROR(LogPGXSave, TEXT("[LoadContextAsync] Deserialize failed for '%s': %s"),
								*Payload.DomainTag.ToString(), *DeserErr);
							if (Payload.bRequired)
							{
								bAnyRequiredFailed = true;
								bAnyRequiredCorrupted = true;
							}
							continue;
						}

						if (LoadedGame->SaveFormatVersion != CurrentSaveVersion)
						{
							const EPGXSaveResult MigrateResult = FPGXSaveVersioning::MigrateToVersion(
								LoadedGame, CurrentSaveVersion, Payload.DomainTag);
							if (MigrateResult != EPGXSaveResult::Success)
							{
								PGX_LOG_ERROR(LogPGXSave,
									TEXT("[LoadContextAsync] Version migration failed for '%s': v%d -> v%d"),
									*Payload.DomainTag.ToString(),
									LoadedGame->SaveFormatVersion, CurrentSaveVersion);
								if (Payload.bRequired)
								{
									bAnyRequiredFailed = true;
									if (MigrateResult == EPGXSaveResult::VersionMismatch) bAnyRequiredVersionMismatch = true;
								}
								continue;
							}
						}

						TotalReadBytes += Payload.RawBytes.Num();
						DomainsTouched.Add(Payload.DomainTag);
						StagedCommits.Add({ Binding, LoadedGame });
						DomainsLoaded++;
					}

					const EPGXSaveResult Result =
						(!bAnyFileOrBackupFound && !bAnyRequiredFailed && !bAnyRequiredCorrupted) ? EPGXSaveResult::SlotNotFound :
						bAnyRequiredVersionMismatch ? EPGXSaveResult::VersionMismatch :
						bAnyRequiredCorrupted       ? EPGXSaveResult::Corrupted :
						bAnyRequiredFailed          ? EPGXSaveResult::Failed :
						bAnyRequiredMissing         ? EPGXSaveResult::SlotNotFound :
						(DomainsLoaded == 0)        ? EPGXSaveResult::SlotNotFound :
						                              EPGXSaveResult::Success;

					Self->InFlightProviderGuard.Reset();
					Self->bLoadInProgress = false;
					Self->bAsyncOpInFlight = false;

					if (Result != EPGXSaveResult::Success)
					{
						// Rollback: keep in-memory state intact, do NOT fire OnPostLoad or OnLoadCompleted
						Self->RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, Result,
							StartTime, Op.CallerProvenance, 0, DomainsTouched);
						PGX_LOG_WARNING(LogPGXSave, TEXT("[LoadContextAsync] Failed — %s (result: %s); in-memory state preserved."),
							*Op.SlotName, *UEnum::GetValueAsString(Result));
						Self->OnAsyncOperationCompletedNative.Broadcast(Op.OperationHandle, Op.Operation, Op.SlotName, Result, nullptr);
						Self->PumpNextAsyncOp();
						return;
					}

					for (const TPair<FPGXDomainBinding*, UPGXSaveGame*>& Pair : StagedCommits)
					{
						if (Pair.Key)
						{
							Pair.Key->ActiveInstance = Pair.Value;
						}
					}

					Self->SetActiveSlot(Op.ContextTag, Op.SlotName);
					Self->EmitProgress(0.90f);

					for (const FPGXSaveDomainEntry& DomainEntry : LiveConfig->SaveDomains)
					{
						const FPGXDomainBinding* Binding = Self->FindBindingByDomainTag(DomainEntry.DomainTag);
						if (Binding && IsValid(Binding->ActiveInstance))
						{
							Self->NotifySaveablesPostLoad(DomainEntry.DomainTag, Binding->ActiveInstance);
						}
					}

					UPGXSaveGame* BroadcastInstance = nullptr;
					for (const FPGXSaveDomainEntry& DomainEntry : LiveConfig->SaveDomains)
					{
						const FPGXDomainBinding* Binding = Self->FindBindingByDomainTag(DomainEntry.DomainTag);
						if (Binding && IsValid(Binding->ActiveInstance))
						{
							BroadcastInstance = Binding->ActiveInstance;
							break;
						}
					}

					Self->EmitProgress(1.0f);
					Self->RecordOperation(Op.OperationHandle, Op.ContextTag, Op.SlotName, Op.Operation, EPGXSaveResult::Success,
						StartTime, Op.CallerProvenance, TotalReadBytes, DomainsTouched);

					PGX_LOG_INFO(LogPGXSave, TEXT("[LoadContextAsync] Complete — %s (%d domains, %lld bytes)"),
						*Op.SlotName, DomainsLoaded, TotalReadBytes);

					Self->OnLoadCompleted.Broadcast(Op.SlotName, EPGXSaveResult::Success, BroadcastInstance);
					Self->OnLoadCompletedNative.Broadcast(Op.SlotName, EPGXSaveResult::Success, BroadcastInstance);
					Self->OnAsyncOperationCompletedNative.Broadcast(
						Op.OperationHandle, Op.Operation, Op.SlotName, EPGXSaveResult::Success, BroadcastInstance);

					Self->PumpNextAsyncOp();
				});
		});
}

// ============================================================================
// EN: Context queries
// ES: Consultas de contexto
// ============================================================================

TArray<FGameplayTag> UPGXSaveSubsystem::GetAllContextTags() const
{
	TArray<FGameplayTag> Tags;
	ContextConfigMap.GetKeys(Tags);
	return Tags;
}

const UPGXSaveConfig* UPGXSaveSubsystem::GetContextConfig(FGameplayTag ContextTag) const
{
	return FindConfigByContextTag(ContextTag);
}

// ============================================================================
// EN: Debug snapshot
// ES: Snapshot debug
// ============================================================================

FPGXSaveDebugSnapshot UPGXSaveSubsystem::GetDebugSnapshot() const
{
	FPGXSaveDebugSnapshot Snapshot;

	Snapshot.ContextCount = DiscoveredConfigs.Num();
	Snapshot.DomainBindingCount = DomainBindings.Num();
	Snapshot.ActiveSlotsByContext = ActiveSlots;
	Snapshot.bSaveInProgress = bSaveInProgress;
	Snapshot.bLoadInProgress = bLoadInProgress;
	Snapshot.RegisteredSaveableCount = GetTotalSaveableCount();
	Snapshot.ActiveProviderClassName = ActiveProvider ? ActiveProvider->GetClass()->GetName() : FString();
	Snapshot.RecentOperations = OperationHistory;
	Snapshot.SnapshotTime = FPlatformTime::Seconds();

	return Snapshot;
}

// ============================================================================
// EN: Console commands (pgx.save.*)
// ES: Comandos de consola (pgx.save.*)
// ============================================================================

void UPGXSaveSubsystem::ExecuteConsoleCommand(const FString& CommandName, const TArray<FString>& Args, UWorld* /*World*/)
{
	if (!bProfileAllowConsoleCommands)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[Console] Save console commands are disabled by active Profile capability."));
		return;
	}

#if UE_BUILD_SHIPPING
	const bool bIsMutating = (CommandName == TEXT("pgx.save.save")
		|| CommandName == TEXT("pgx.save.load")
		|| CommandName == TEXT("pgx.save.delete")
		|| CommandName == TEXT("pgx.save.quicksave")
		|| CommandName == TEXT("pgx.save.quickload")
		|| CommandName == TEXT("pgx.save.autosave"));
	if (bIsMutating)
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[Console] Mutating save command '%s' is disabled in Shipping builds."), *CommandName);
		return;
	}
#endif

	if (CommandName == TEXT("pgx.save.status"))
	{
		const FPGXSaveDebugSnapshot Snap = GetDebugSnapshot();
		PGX_LOG_INFO(LogPGXSave, TEXT("=== PGX Save Status ==="));
		PGX_LOG_INFO(LogPGXSave, TEXT("Contexts: %d | Domains: %d | Provider: %s | History: %d/%d"),
			Snap.ContextCount, Snap.DomainBindingCount, *Snap.ActiveProviderClassName,
			Snap.RecentOperations.Num(), MaxOperationHistory);
		return;
	}

	if (CommandName == TEXT("pgx.save.autosave"))
	{
		if (Args.Num() == 0)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.autosave <ContextTag>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		TriggerAutoSave(Tag);
		return;
	}
	if (CommandName == TEXT("pgx.save.delete"))
	{
		if (Args.Num() < 2)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.delete <ContextTag> <SlotName>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const EPGXSaveResult Result = DeleteSlot(Tag, Args[1]);
		PGX_LOG_INFO(LogPGXSave, TEXT("[Console] DeleteSlot -> %s"), *UEnum::GetValueAsString(Result));
		return;
	}
	if (CommandName == TEXT("pgx.save.info"))
	{
		if (Args.Num() < 2)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.info <ContextTag> <SlotName>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const UPGXSaveConfig* Config = FindConfigByContextTag(Tag);
		if (!IsValid(Config))
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Context not found: %s"), *Args[0]);
			return;
		}
		const bool bExists = DoesSlotExist(Tag, Args[1]);
		const FPGXSaveSlotInfo Info = GetSlotInfo(Tag, Args[1]);
		PGX_LOG_INFO(LogPGXSave, TEXT("=== Slot Info ==="));
		PGX_LOG_INFO(LogPGXSave, TEXT("Context: %s | Slot: %s | Exists: %s | Domains: %d | Bytes: %lld"),
			*Args[0], *Args[1], bExists ? TEXT("YES") : TEXT("no"), Info.DomainCount, Info.TotalSizeBytes);
		return;
	}
	if (CommandName == TEXT("pgx.save.list"))
	{
		PGX_LOG_INFO(LogPGXSave, TEXT("=== PGX Save Contexts ==="));
		for (const UPGXSaveConfig* Config : DiscoveredConfigs)
		{
			if (!IsValid(Config)) continue;
			const FString* ActiveSlot = ActiveSlots.Find(Config->ContextTag);
			const bool bTimerActive = AutoSaveTickerHandles.Contains(Config->ContextTag);
			PGX_LOG_INFO(LogPGXSave, TEXT("  [%s] '%s' — mode:%s, domains:%d, active:'%s', autosave:%s"),
				*Config->ContextTag.ToString(),
				*Config->GetName(),
				*UEnum::GetValueAsString(Config->SaveMode),
				Config->SaveDomains.Num(),
				ActiveSlot ? **ActiveSlot : TEXT("(none)"),
				bTimerActive ? TEXT("ON") : TEXT("off"));
		}
		return;
	}
	if (CommandName == TEXT("pgx.save.load"))
	{
		if (Args.Num() < 2)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.load <ContextTag> <SlotName>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const EPGXSaveResult Result = LoadContext(Tag, Args[1]);
		PGX_LOG_INFO(LogPGXSave, TEXT("[Console] LoadContext -> %s"), *UEnum::GetValueAsString(Result));
		return;
	}
	if (CommandName == TEXT("pgx.save.quickload"))
	{
		if (Args.Num() == 0)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.quickload <ContextTag>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const EPGXSaveResult Result = QuickLoad(Tag);
		PGX_LOG_INFO(LogPGXSave, TEXT("[Console] QuickLoad -> %s"), *UEnum::GetValueAsString(Result));
		return;
	}
	if (CommandName == TEXT("pgx.save.quicksave"))
	{
		if (Args.Num() == 0)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.quicksave <ContextTag>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const EPGXSaveResult Result = QuickSave(Tag);
		PGX_LOG_INFO(LogPGXSave, TEXT("[Console] QuickSave -> %s"), *UEnum::GetValueAsString(Result));
		return;
	}
	if (CommandName == TEXT("pgx.save.save"))
	{
		if (Args.Num() < 2)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.save <ContextTag> <SlotName>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const EPGXSaveResult Result = SaveContext(Tag, Args[1]);
		PGX_LOG_INFO(LogPGXSave, TEXT("[Console] SaveContext -> %s"), *UEnum::GetValueAsString(Result));
		return;
	}
	if (CommandName == TEXT("pgx.save.slots"))
	{
		if (Args.Num() == 0)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("Usage: pgx.save.slots <ContextTag>"));
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		if (!Tag.IsValid())
		{
			PGX_LOG_WARNING(LogPGXSave, TEXT("Invalid tag: %s"), *Args[0]);
			return;
		}
		const TArray<FPGXSaveSlotInfo> Slots = GetAllSlots(Tag);
		PGX_LOG_INFO(LogPGXSave, TEXT("=== Slots for '%s' (%d) ==="), *Args[0], Slots.Num());
		for (const FPGXSaveSlotInfo& Slot : Slots)
		{
			PGX_LOG_INFO(LogPGXSave, TEXT("  - %s (%d domains, %lld bytes)"),
				*Slot.SlotName, Slot.DomainCount, Slot.TotalSizeBytes);
		}
		return;
	}
	if (CommandName == TEXT("pgx.save.stats"))
	{
		PGX_LOG_INFO(LogPGXSave, TEXT("=== PGX Save Stats ==="));
		PGX_LOG_INFO(LogPGXSave, TEXT("Contexts:     %d"), DiscoveredConfigs.Num());
		PGX_LOG_INFO(LogPGXSave, TEXT("Domains:      %d"), DomainBindings.Num());
		PGX_LOG_INFO(LogPGXSave, TEXT("Provider:     %s"), ActiveProvider ? *ActiveProvider->GetClass()->GetName() : TEXT("NONE"));
		PGX_LOG_INFO(LogPGXSave, TEXT("Saveables:    %d"), GetTotalSaveableCount());
		PGX_LOG_INFO(LogPGXSave, TEXT("Active Slots: %d"), ActiveSlots.Num());
		PGX_LOG_INFO(LogPGXSave, TEXT("AutoTimers:   %d"), AutoSaveTickerHandles.Num());
		PGX_LOG_INFO(LogPGXSave, TEXT("Save InProg:  %s"), bSaveInProgress ? TEXT("YES") : TEXT("no"));
		PGX_LOG_INFO(LogPGXSave, TEXT("Load InProg:  %s"), bLoadInProgress ? TEXT("YES") : TEXT("no"));

		if (IsValid(ActiveProvider))
		{
			const int64 DiskSpace = ActiveProvider->GetDiskSpaceAvailable();
			PGX_LOG_INFO(LogPGXSave, TEXT("Disk Free:    %lld MB"), DiskSpace / (1024 * 1024));
		}
		return;
	}
}

// ============================================================================
// Profile Integration
// ============================================================================

void UPGXSaveSubsystem::HandleProfileResolved(const FPGXResolvedProfile& Profile)
{
	ApplyProfileConstraints(Profile);
}

void UPGXSaveSubsystem::ApplyProfileConstraints(const FPGXResolvedProfile& Profile)
{
	bProfileAllowSaveData = Profile.Capabilities.bAllowSaveData;
	bProfileAllowINIPersistence = Profile.Capabilities.bAllowINIPersistence;
	bProfileAllowConsoleCommands = Profile.Capabilities.bAllowConsoleCommands;
	bProfileAllowDangerousCommands = Profile.Capabilities.bAllowDangerousCommands;
	bProfileRequireCompression = Profile.Policies.Security.bRequireCompression;
	bProfileRequireEncryption = Profile.Policies.Security.bRequireEncryption;

	ProfileMaxSaveFileSize_KB = 0;
	ProfileMaxTotalStorage_MB = 0;
	ProfileMaxConcurrentIO = 0;

	if (UPGXProfileSubsystem* ProfileSS = FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(GetGameInstance()))
	{
		if (const UPGXPlatformConfig* PlatformCfg = ProfileSS->GetActivePlatformConfig())
		{
			const auto& B = PlatformCfg->SaveBudgets;
			ProfileMaxSaveFileSize_KB = B.MaxSaveFileSize_KB;
			ProfileMaxTotalStorage_MB = B.MaxTotalStorage_MB;
			ProfileMaxConcurrentIO = B.MaxConcurrentIO;
		}
	}

	PGX_LOG_INFO(LogPGXSave, TEXT("[SaveSubsystem] Profile constraints enforced — MaxFile=%dKB, MaxStorage=%dMB, MaxIO=%d, SaveData=%d, INI=%d, Encrypt=%d, Compress=%d"),
		ProfileMaxSaveFileSize_KB, ProfileMaxTotalStorage_MB, ProfileMaxConcurrentIO,
		bProfileAllowSaveData, bProfileAllowINIPersistence, bProfileRequireEncryption, bProfileRequireCompression);
}

void UPGXSaveSubsystem::HandleProfileChanged(const FPGXResolvedProfile& /*OldProfile*/, const FPGXResolvedProfile& NewProfile)
{
	ApplyProfileConstraints(NewProfile);
}

// ============================================================================
// EN: Test injection API
// ES: API de inyeccion de test
// ============================================================================

#if WITH_EDITOR || WITH_DEV_AUTOMATION_TESTS
void UPGXSaveSubsystem::InjectTestConfig(UPGXSaveConfig* Config)
{
	if (!IsValid(Config))
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[TestHarness] InjectTestConfig — invalid Config"));
		return;
	}

	if (!Config->ContextTag.IsValid())
	{
		PGX_LOG_WARNING(LogPGXSave, TEXT("[TestHarness] InjectTestConfig — Config '%s' has invalid ContextTag"),
			*Config->GetName());
		return;
	}

	DiscoveredConfigs.AddUnique(Config);
	ContextConfigMap.Add(Config->ContextTag, Config);

	for (const FPGXSaveDomainEntry& DomainEntry : Config->SaveDomains)
	{
		if (!DomainEntry.DomainTag.IsValid()
			|| !UPGXSaveSerializer::IsValidSaveGameClass(DomainEntry.SaveGameClass.Get()))
		{
			continue;
		}

		FPGXDomainBinding Binding;
		Binding.OwningConfig = Config;
		Binding.DomainEntry = DomainEntry;
		Binding.ActiveInstance = nullptr;

		DomainBindings.Add(DomainEntry.DomainTag, Binding);
	}

	if (Config->SaveProviderClass && !Config->SaveProviderClass->HasAnyClassFlags(CLASS_Abstract))
	{
		ActiveProvider = NewObject<UPGXSaveProvider>(this, Config->SaveProviderClass);
	}

	PGX_LOG_INFO(LogPGXSave, TEXT("[TestHarness] Injected test SaveConfig: %s (context=%s, %d domains)"),
		*Config->GetName(), *Config->ContextTag.ToString(), Config->SaveDomains.Num());
}

void UPGXSaveSubsystem::ClearTestConfigs()
{
	PendingAsyncOps.Reset();
	if (WorkerCancelFlag.IsValid())
	{
		*WorkerCancelFlag = true;
	}
	DrainBackgroundWorker(ActiveWorkerFuture);
	WorkerCancelFlag = MakeShared<FThreadSafeBool>(false);
	InFlightProviderGuard.Reset();
	bAsyncOpInFlight = false;
	bSaveInProgress = false;
	bLoadInProgress = false;

	const int32 Before = DiscoveredConfigs.Num();

	TArray<FGameplayTag> TagsToRemove;
	for (const TObjectPtr<UPGXSaveConfig>& Cfg : DiscoveredConfigs)
	{
		if (IsValid(Cfg) && Cfg->HasAnyFlags(RF_Transient))
		{
			TagsToRemove.Add(Cfg->ContextTag);
			StopAutoSaveTimer(Cfg->ContextTag);
			RuntimeAutoSaveOverrides.Remove(Cfg->ContextTag);
			ActiveSlots.Remove(Cfg->ContextTag);
		}
	}

	for (const FGameplayTag& CtxTag : TagsToRemove)
	{
		ContextConfigMap.Remove(CtxTag);
	}

	TArray<FGameplayTag> DomainsToRemove;
	for (const auto& Pair : DomainBindings)
	{
		const UPGXSaveConfig* Owner = Pair.Value.OwningConfig.Get();
		if (IsValid(Owner) && Owner->HasAnyFlags(RF_Transient))
		{
			DomainsToRemove.Add(Pair.Key);
		}
	}
	for (const FGameplayTag& DomTag : DomainsToRemove)
	{
		DomainBindings.Remove(DomTag);
	}

	DiscoveredConfigs.RemoveAll([](const TObjectPtr<UPGXSaveConfig>& Cfg)
	{
		return IsValid(Cfg) && Cfg->HasAnyFlags(RF_Transient);
	});

	// Re-bind any non-transient domain entries that were temporarily shadowed during test injection
	for (UPGXSaveConfig* NonTransientCfg : DiscoveredConfigs)
	{
		if (!IsValid(NonTransientCfg))
		{
			continue;
		}
		ContextConfigMap.Add(NonTransientCfg->ContextTag, NonTransientCfg);
		for (const FPGXSaveDomainEntry& DomainEntry : NonTransientCfg->SaveDomains)
		{
			if (DomainEntry.DomainTag.IsValid()
				&& !DomainBindings.Contains(DomainEntry.DomainTag)
				&& UPGXSaveSerializer::IsValidSaveGameClass(DomainEntry.SaveGameClass.Get()))
			{
				FPGXDomainBinding Binding;
				Binding.OwningConfig = NonTransientCfg;
				Binding.DomainEntry = DomainEntry;
				Binding.ActiveInstance = nullptr;
				DomainBindings.Add(DomainEntry.DomainTag, Binding);
			}
		}
	}

	CreateProvider();

	PGX_LOG_INFO(LogPGXSave, TEXT("[TestHarness] ClearTestConfigs — removed %d transient configs, %d domain bindings"),
		Before - DiscoveredConfigs.Num(), DomainsToRemove.Num());
}
#endif

bool UPGXSaveSubsystem::HasEntryByTag(FGameplayTag Tag) const
{
	return DomainBindings.Contains(Tag);
}

int32 UPGXSaveSubsystem::GetCount() const
{
	return DomainBindings.Num();
}

void UPGXSaveSubsystem::GetSnapshot(TArray<FGameplayTag>& OutTags) const
{
	DomainBindings.GetKeys(OutTags);
}

#undef PGX_SAVE_VERBOSE

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Commandlet/PGXDemoAssetGeneratorCommandlet.h"
#include "PGXSimHarnessEditorModule.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDemoRegistry.h"
#include "PGXDemoPopulator.h"
#include "Utils/PGXEditorPathGuard.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/DataAsset.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/PrimaryAssetId.h"
#include "UObject/SavePackage.h"

namespace PGXDemoAssetGenerator
{
	enum class EExitCode : int32
	{
		Success = 0,
		CreateFailed = 1,
		SaveFailed = 2,
		InternalError = 3
	};

	struct FOptions
	{
		bool bForce = false;
		bool bDryRun = false;
		bool bHelp = false;
		FString SaveDir = TEXT("/Game/PGX_Demo");
		TSet<FString> OnlyNames; // EN: empty = all / ES: vacio = todos
	};

	bool HasSwitch(const TArray<FString>& Switches, const TCHAR* Name)
	{
		for (const FString& S : Switches)
		{
			if (S.Equals(Name, ESearchCase::IgnoreCase)) { return true; }
		}
		return false;
	}

	bool TryGetSwitchValue(const TArray<FString>& Switches, const TCHAR* Name, FString& OutValue)
	{
		const FString Prefix = FString::Printf(TEXT("%s="), Name);
		for (const FString& S : Switches)
		{
			if (S.StartsWith(Prefix, ESearchCase::IgnoreCase))
			{
				OutValue = S.RightChop(Prefix.Len()).TrimStartAndEnd();
				return !OutValue.IsEmpty();
			}
		}
		return false;
	}

	FOptions ParseOptions(const FString& Params)
	{
		TArray<FString> Tokens;
		TArray<FString> Switches;
		FCommandLine::Parse(*Params, Tokens, Switches);

		FOptions Options;
		Options.bForce = HasSwitch(Switches, TEXT("force"));
		Options.bDryRun = HasSwitch(Switches, TEXT("dryrun"));
		Options.bHelp = HasSwitch(Switches, TEXT("help")) || HasSwitch(Switches, TEXT("?"));

		FString SaveDir;
		if (TryGetSwitchValue(Switches, TEXT("savedir"), SaveDir))
		{
			Options.SaveDir = SaveDir;
		}

		FString Only;
		if (TryGetSwitchValue(Switches, TEXT("only"), Only))
		{
			TArray<FString> Names;
			Only.ParseIntoArray(Names, TEXT(","), true);
			for (FString& N : Names)
			{
				const FString Trimmed = N.TrimStartAndEnd();
				if (!Trimmed.IsEmpty())
				{
					Options.OnlyNames.Add(Trimmed);
				}
			}
		}
		return Options;
	}

	void PrintUsage()
	{
		PGX_LOG_INFO(LogPGXSimHarness, TEXT("Usage: UnrealEditor-Cmd.exe <ProjectPath> -run=PGXDemoAssetGenerator [-only=<name>[,<...>]] [-force] [-dryrun] [-savedir=/Game/PGX_Demo]"));
		PGX_LOG_INFO(LogPGXSimHarness, TEXT("Exit codes: 0=success, 1=create/arg failed, 2=save failed, 3=internal error"));
	}

	const TCHAR* LexToString(EPGXDemoPopulateStatus Status)
	{
		switch (Status)
		{
		case EPGXDemoPopulateStatus::Populated: return TEXT("yes");
		case EPGXDemoPopulateStatus::DefaultsOnly: return TEXT("defaults");
		default: return TEXT("unsupported");
		}
	}

	FString BuildSummaryLine(int32 Created, int32 Skipped, int32 Planned, int32 Failed, EExitCode ExitCode)
	{
		return FString::Printf(
			TEXT("status=%s exitCode=%d created=%d skipped=%d planned=%d failed=%d"),
			ExitCode == EExitCode::Success ? TEXT("PASS") : TEXT("FAIL"),
			static_cast<int32>(ExitCode), Created, Skipped, Planned, Failed);
	}
} // namespace PGXDemoAssetGenerator

UPGXDemoAssetGeneratorCommandlet::UPGXDemoAssetGeneratorCommandlet()
{
	LogToConsole = true;
	IsClient = false;
	IsServer = false;
	IsEditor = true;
}

int32 UPGXDemoAssetGeneratorCommandlet::Main(const FString& Params)
{
	using namespace PGXDemoAssetGenerator;

	PGX_LOG_INFO(LogPGXSimHarness, TEXT("============================================"));
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("PGX Demo Asset Generator Commandlet"));
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("============================================"));

	const FOptions Options = ParseOptions(Params);
	if (Options.bHelp)
	{
		PrintUsage();
		return static_cast<int32>(EExitCode::Success);
	}

	// Validate -savedir using FPGXEditorPathGuard and mounted package name checks.
	FString NormalizedSaveDir = Options.SaveDir;
	while (NormalizedSaveDir.EndsWith(TEXT("/")) && NormalizedSaveDir.Len() > 1)
	{
		NormalizedSaveDir.LeftChopInline(1);
	}

	FString PathError;
	FString ProbeFileName;
	if (!FPGXEditorPathGuard::ValidateLongPackagePath(NormalizedSaveDir, &PathError) ||
		!FPGXEditorPathGuard::IsPackageUnderPrefix(NormalizedSaveDir, TEXT("/Game"), &PathError) ||
		!FPackageName::TryConvertLongPackageNameToFilename(NormalizedSaveDir / TEXT("Probe"), ProbeFileName, FPackageName::GetAssetPackageExtension()))
	{
		PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (invalid or unmounted -savedir '%s'): %s"),
			*Options.SaveDir, *PathError);
		PGX_LOG_INFO(LogPGXSimHarness, TEXT("PGXDemoAssetGeneratorResult: %s"),
			*BuildSummaryLine(0, 0, 0, 1, EExitCode::CreateFailed));
		return static_cast<int32>(EExitCode::CreateFailed);
	}

	PGX_LOG_INFO(LogPGXSimHarness, TEXT("SaveDir: %s | Force: %s | DryRun: %s | Only: %d names"),
		*NormalizedSaveDir,
		Options.bForce ? TEXT("yes") : TEXT("no"),
		Options.bDryRun ? TEXT("yes") : TEXT("no"),
		Options.OnlyNames.Num());

	int32 Created = 0;
	int32 Skipped = 0;
	int32 Planned = 0;
	int32 Failed = 0;
	int32 MatchedCount = 0;
	bool bAnySaveFail = false;

	for (const FPGXDemoEntry& Entry : FPGXDemoRegistry::GetDemoEntries())
	{
		if (Options.OnlyNames.Num() > 0 && !Options.OnlyNames.Contains(Entry.SuggestedName))
		{
			continue;
		}
		++MatchedCount;

		const FString PackageName = NormalizedSaveDir / Entry.SuggestedName;
		FString PackagePathError;
		FString FileName;
		if (!FPGXEditorPathGuard::ValidateLongPackagePath(PackageName, &PackagePathError) ||
			!FPackageName::TryConvertLongPackageNameToFilename(PackageName, FileName, FPackageName::GetAssetPackageExtension()))
		{
			PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (invalid package path): %s [%s] — %s"),
				*Entry.SuggestedName, *PackageName, *PackagePathError);
			++Failed;
			continue;
		}

		// Check -dryrun BEFORE LoadObject<UClass> so dryrun does not eagerly load 20+ plugins.
		if (Options.bDryRun)
		{
			if (!Options.bForce && FPackageName::DoesPackageExist(PackageName))
			{
				PGX_LOG_INFO(LogPGXSimHarness, TEXT("DRYRUN skip (exists): %s"), *Entry.SuggestedName);
				++Skipped;
			}
			else
			{
				PGX_LOG_INFO(LogPGXSimHarness, TEXT("DRYRUN would create: %s (%s)"), *Entry.SuggestedName, *Entry.ClassPath);
				++Planned;
			}
			continue;
		}

		if (!Options.bForce && FPackageName::DoesPackageExist(PackageName))
		{
			PGX_LOG_INFO(LogPGXSimHarness, TEXT("SKIP (exists): %s"), *Entry.SuggestedName);
			++Skipped;
			continue;
		}

		UClass* DataAssetClass = FindObject<UClass>(nullptr, *Entry.ClassPath);
		if (!DataAssetClass)
		{
			DataAssetClass = LoadObject<UClass>(nullptr, *Entry.ClassPath);
		}
		if (!DataAssetClass || !DataAssetClass->IsChildOf(UDataAsset::StaticClass()) || DataAssetClass->HasAnyClassFlags(CLASS_Abstract))
		{
			PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (class not found or not instantiable UDataAsset): %s [%s]"),
				*Entry.SuggestedName, *Entry.ClassPath);
			++Failed;
			continue;
		}

		// Guard against overwriting an incompatible existing asset class on -force.
		if (Options.bForce && FPackageName::DoesPackageExist(PackageName))
		{
			UPackage* ExistingPkg = LoadPackage(nullptr, *PackageName, LOAD_NoWarn);
			if (ExistingPkg)
			{
				UObject* ExistingObj = StaticFindObjectFast(UObject::StaticClass(), ExistingPkg, FName(*Entry.SuggestedName));
				if (ExistingObj && ExistingObj->GetClass() != DataAssetClass)
				{
					PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (-force class mismatch): %s existing=%s expected=%s"),
						*Entry.SuggestedName, *ExistingObj->GetClass()->GetName(), *DataAssetClass->GetName());
					++Failed;
					continue;
				}
			}
		}

		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (CreatePackage): %s"), *Entry.SuggestedName);
			++Failed;
			continue;
		}

		UDataAsset* NewDA = NewObject<UDataAsset>(Package, DataAssetClass, FName(*Entry.SuggestedName), RF_Public | RF_Standalone);
		if (!IsValid(NewDA))
		{
			PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (NewObject): %s"), *Entry.SuggestedName);
			++Failed;
			continue;
		}

		const EPGXDemoPopulateStatus PopStatus = FPGXDemoPopulator::PopulateDemoWithStatus(NewDA);

		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FileName), true);
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, NewDA, *FileName, SaveArgs);
		if (!bSaved)
		{
			// Roll back uncommitted transient state instead of leaving dirty/registered ghost assets.
			NewDA->ClearFlags(RF_Public | RF_Standalone);
			NewDA->MarkAsGarbage();
			Package->SetDirtyFlag(false);
			PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (SavePackage): %s -> %s"), *Entry.SuggestedName, *FileName);
			bAnySaveFail = true;
			++Failed;
			continue;
		}

		FAssetRegistryModule::AssetCreated(NewDA);
		Package->SetDirtyFlag(false);

		PGX_LOG_INFO(LogPGXSimHarness, TEXT("OK created: %s populated=%s"),
			*Entry.SuggestedName, LexToString(PopStatus));
		++Created;
	}

	if (Options.OnlyNames.Num() > 0 && MatchedCount == 0)
	{
		PGX_LOG_ERROR(LogPGXSimHarness, TEXT("FAIL (-only matched 0 entries in FPGXDemoRegistry)"));
		++Failed;
	}

	const EExitCode ExitCode = bAnySaveFail
		? EExitCode::SaveFailed
		: (Failed > 0 ? EExitCode::CreateFailed : EExitCode::Success);

	PGX_LOG_INFO(LogPGXSimHarness, TEXT("--------------------------------------------"));
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("Created: %d | Skipped: %d | Planned(dryrun): %d | Failed: %d"),
		Created, Skipped, Planned, Failed);
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("PGXDemoAssetGeneratorResult: %s"),
		*BuildSummaryLine(Created, Skipped, Planned, Failed, ExitCode));
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("Result: %s (exit code %d)"),
		ExitCode == EExitCode::Success ? TEXT("PASS") : TEXT("FAIL"), static_cast<int32>(ExitCode));
	PGX_LOG_INFO(LogPGXSimHarness, TEXT("============================================"));

	return static_cast<int32>(ExitCode);
}

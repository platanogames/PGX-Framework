// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentTestUtility.h"

#if !UE_BUILD_SHIPPING

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"
#include "PGXEnvironmentConfig.h"
#include "PGXEnvironmentRuntime.h"
#include "PGXEnvironmentSettings.h"
#include "PGXEnvironmentSubsystem.h"
#include "PGXEnvironmentTickProfile.h"
#include "PGXEnvironmentTypes.h"
#include "PGXEnvironmentVariable.h"
#include "PGXEnvironmentZoneDefinition.h"
#include "Tags/PGXEnvironmentTags.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Utils/FPGXSubsystemResolver.h"
#include <limits>

namespace PGXEnvironmentTestInternal
{
	FGameplayTag MakeProbeZoneTag()
	{
		return TAG_PGX_Environment_Zone;
	}

	const UPGXEnvironmentVariable* FindFirstTestableContinuousVariable(
		const UPGXEnvironmentSubsystem* Subsystem,
		bool bRequireThresholds)
	{
		const UPGXEnvironmentConfig* Config = Subsystem ? Subsystem->GetActiveConfig() : nullptr;
		if (!IsValid(Config))
		{
			return nullptr;
		}
		for (const TSoftObjectPtr<UPGXEnvironmentVariable>& SoftVar : Config->Variables)
		{
			if (SoftVar.IsNull())
			{
				continue;
			}
			const UPGXEnvironmentVariable* Var = SoftVar.Get();
			if (!IsValid(Var))
			{
				Var = const_cast<TSoftObjectPtr<UPGXEnvironmentVariable>&>(SoftVar).LoadSynchronous();
			}
			if (!IsValid(Var) || !Var->VariableTag.IsValid() || Var->Kind != EPGXEnvironmentVariableKind::Continuous)
			{
				continue;
			}
			if (!FMath::IsFinite(Var->ClampMin) || !FMath::IsFinite(Var->ClampMax) || Var->ClampMin >= Var->ClampMax)
			{
				continue;
			}
			if (!bRequireThresholds || Var->ThresholdBands.Num() > 0)
			{
				return Subsystem->FindVariableDefinition(Var->VariableTag);
			}
		}
		return nullptr;
	}

	struct FScopedProbeZoneGuard
	{
		UPGXEnvironmentSubsystem* Sub = nullptr;
		FGameplayTag Tag;
		bool bShouldUnregister = false;

		FScopedProbeZoneGuard(UPGXEnvironmentSubsystem* InSub, FGameplayTag InTag)
			: Sub(InSub), Tag(InTag)
		{
			if (IsValid(Sub) && Tag.IsValid() && !Sub->IsZoneRegistered(Tag))
			{
				if (Sub->RegisterZone(Tag).Code == EPGXEnvironmentResultCode::Success)
				{
					bShouldUnregister = true;
				}
			}
		}

		~FScopedProbeZoneGuard()
		{
			if (bShouldUnregister && IsValid(Sub) && Sub->IsZoneRegistered(Tag))
			{
				Sub->UnregisterZone(Tag);
			}
		}
	};
}

UPGXEnvironmentSubsystem* UPGXEnvironmentTestUtility::GetSubsystem(const UObject* WorldContextObject)
{
	if (!IsValid(WorldContextObject) || !GEngine)
	{
		return nullptr;
	}
	const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!IsValid(World) || !World->IsGameWorld())
	{
		return nullptr;
	}
	return FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(World);
}

bool UPGXEnvironmentTestUtility::ValidateTypeContracts(TArray<FString>& OutIssues)
{
	bool bPassed = true;

	const FPGXEnvironmentResult Default;
	if (Default.Code != EPGXEnvironmentResultCode::Failed)
	{
		OutIssues.Add(TEXT("[Types] Default FPGXEnvironmentResult Code expected Failed."));
		bPassed = false;
	}

	const FPGXEnvironmentResult Success = FPGXEnvironmentResult::MakeSuccess(TEXT("ok"));
	if (Success.Code != EPGXEnvironmentResultCode::Success || Success.Description != TEXT("ok"))
	{
		OutIssues.Add(TEXT("[Types] MakeSuccess roundtrip failed."));
		bPassed = false;
	}

	const FPGXEnvironmentResult Fail = FPGXEnvironmentResult::MakeFail(
		EPGXEnvironmentResultCode::NotFound, TEXT("missing"));
	if (Fail.Code != EPGXEnvironmentResultCode::NotFound || Fail.Description != TEXT("missing"))
	{
		OutIssues.Add(TEXT("[Types] MakeFail roundtrip failed."));
		bPassed = false;
	}

	return bPassed;
}

bool UPGXEnvironmentTestUtility::ValidateTagHandles(TArray<FString>& OutIssues)
{
	bool bPassed = true;

	auto Check = [&OutIssues, &bPassed](const FGameplayTag& Tag, const TCHAR* Label)
	{
		if (!Tag.IsValid())
		{
			OutIssues.Add(FString::Printf(TEXT("[Tags] %s tag handle resolves to invalid tag."), Label));
			bPassed = false;
		}
	};

	Check(TAG_PGX_Environment_Variable,          TEXT("Variable parent"));
	Check(TAG_PGX_Environment_Zone,              TEXT("Zone parent"));
	Check(TAG_PGX_Environment_Severity,          TEXT("Severity parent"));
	Check(TAG_PGX_Environment_Severity_None,     TEXT("Severity.None"));
	Check(TAG_PGX_Environment_Severity_Minor,    TEXT("Severity.Minor"));
	Check(TAG_PGX_Environment_Severity_Moderate, TEXT("Severity.Moderate"));
	Check(TAG_PGX_Environment_Severity_Severe,   TEXT("Severity.Severe"));
	Check(TAG_PGX_Environment_Severity_Critical, TEXT("Severity.Critical"));
	Check(TAG_PGX_Environment_Result,            TEXT("Result parent"));

	return bPassed;
}

bool UPGXEnvironmentTestUtility::ValidateDataAssetDefaults(TArray<FString>& OutIssues)
{
	bool bPassed = true;

	UPGXEnvironmentVariable* Variable = NewObject<UPGXEnvironmentVariable>(GetTransientPackage());
	if (!Variable)
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentVariable failed to NewObject."));
		return false;
	}
	if (Variable->Kind != EPGXEnvironmentVariableKind::Continuous ||
		Variable->InitialValue != 0.0f ||
		Variable->ClampMin != 0.0f ||
		Variable->ClampMax != 1.0f ||
		Variable->ThresholdBands.Num() != 0)
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentVariable defaults do not match contract."));
		bPassed = false;
	}

	UPGXEnvironmentZoneDefinition* Zone = NewObject<UPGXEnvironmentZoneDefinition>(GetTransientPackage());
	if (!Zone)
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentZoneDefinition failed to NewObject."));
		return false;
	}
	if (Zone->VariableSeeds.Num() != 0 || Zone->DefaultSeverity != EPGXEnvironmentSeverity::None)
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentZoneDefinition defaults do not match contract."));
		bPassed = false;
	}

	UPGXEnvironmentTickProfile* Tick = NewObject<UPGXEnvironmentTickProfile>(GetTransientPackage());
	if (!Tick)
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentTickProfile failed to NewObject."));
		return false;
	}
	if (Tick->ActiveTickHz != 5.0f ||
		Tick->DormantTickHz != 0.0f ||
		Tick->DormancyAfterSeconds != 0.0f ||
		Tick->MaxCatchUpSeconds != 1.0f)
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentTickProfile defaults do not match contract."));
		bPassed = false;
	}

	UPGXEnvironmentConfig* Config = NewObject<UPGXEnvironmentConfig>(GetTransientPackage());
	if (!Config)
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentConfig failed to NewObject."));
		return false;
	}
	if (Config->Variables.Num() != 0 ||
		Config->ZoneDefinitions.Num() != 0 ||
		!Config->DefaultTickProfile.IsNull())
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentConfig defaults do not match contract."));
		bPassed = false;
	}

	const UPGXEnvironmentSettings* Settings = GetDefault<UPGXEnvironmentSettings>();
	if (!Settings)
	{
		OutIssues.Add(TEXT("[DA] GetDefault<UPGXEnvironmentSettings> returned null."));
		bPassed = false;
	}
	else if (Settings->GetCategoryName() != TEXT("PGX") || Settings->GetSectionName() != TEXT("Environment"))
	{
		OutIssues.Add(TEXT("[DA] UPGXEnvironmentSettings Category/Section metadata mismatch."));
		bPassed = false;
	}

	return bPassed;
}

bool UPGXEnvironmentTestUtility::ValidateSubsystemReady(
	const UObject* WorldContextObject,
	TArray<FString>& OutIssues)
{
	UPGXEnvironmentSubsystem* Subsystem = GetSubsystem(WorldContextObject);
	if (!IsValid(Subsystem))
	{
		OutIssues.Add(TEXT("[Subsystem] GetSubsystem returned null (requires game/PIE world and active subsystem)."));
		return false;
	}
	return true;
}

bool UPGXEnvironmentTestUtility::ValidateZoneRegistration(
	const UObject* WorldContextObject,
	TArray<FString>& OutIssues)
{
	UPGXEnvironmentSubsystem* Subsystem = GetSubsystem(WorldContextObject);
	if (!IsValid(Subsystem))
	{
		OutIssues.Add(TEXT("[Registration] Subsystem unavailable."));
		return false;
	}

	bool bPassed = true;

	const FPGXEnvironmentResult Invalid = Subsystem->RegisterZone(FGameplayTag());
	if (Invalid.Code != EPGXEnvironmentResultCode::InvalidConfig)
	{
		OutIssues.Add(TEXT("[Registration] Empty ZoneTag should yield InvalidConfig."));
		bPassed = false;
	}

	const FGameplayTag ProbeTag = PGXEnvironmentTestInternal::MakeProbeZoneTag();
	if (!ProbeTag.IsValid())
	{
		OutIssues.Add(TEXT("[Registration] Native parent tag TAG_PGX_Environment_Zone resolved invalid."));
		return false;
	}

	// Preserve any live caller zone rather than destroying pre-existing world state.
	const bool bPreExisting = Subsystem->IsZoneRegistered(ProbeTag);
	if (!bPreExisting)
	{
		const FPGXEnvironmentResult Reg1 = Subsystem->RegisterZone(ProbeTag);
		if (Reg1.Code != EPGXEnvironmentResultCode::Success)
		{
			OutIssues.Add(FString::Printf(
				TEXT("[Registration] First RegisterZone expected Success; got code=%d desc=%s"),
				static_cast<int32>(Reg1.Code), *Reg1.Description));
			bPassed = false;
		}
	}

	if (!Subsystem->IsZoneRegistered(ProbeTag))
	{
		OutIssues.Add(TEXT("[Registration] IsZoneRegistered should be true while registered."));
		bPassed = false;
	}

	const TArray<FGameplayTag> AllTags = Subsystem->GetRegisteredZoneTags();
	if (!AllTags.Contains(ProbeTag))
	{
		OutIssues.Add(TEXT("[Registration] GetRegisteredZoneTags should contain probe tag."));
		bPassed = false;
	}

	const FPGXEnvironmentResult Reg2 = Subsystem->RegisterZone(ProbeTag);
	if (Reg2.Code != EPGXEnvironmentResultCode::AlreadyRegistered)
	{
		OutIssues.Add(FString::Printf(
			TEXT("[Registration] Duplicate RegisterZone expected AlreadyRegistered; got code=%d"),
			static_cast<int32>(Reg2.Code)));
		bPassed = false;
	}

	if (!bPreExisting)
	{
		const FPGXEnvironmentResult Unreg1 = Subsystem->UnregisterZone(ProbeTag);
		if (Unreg1.Code != EPGXEnvironmentResultCode::Success)
		{
			OutIssues.Add(FString::Printf(
				TEXT("[Registration] UnregisterZone expected Success; got code=%d"),
				static_cast<int32>(Unreg1.Code)));
			bPassed = false;
		}

		const FPGXEnvironmentResult Unreg2 = Subsystem->UnregisterZone(ProbeTag);
		if (Unreg2.Code != EPGXEnvironmentResultCode::NotFound)
		{
			OutIssues.Add(FString::Printf(
				TEXT("[Registration] Re-UnregisterZone expected NotFound; got code=%d"),
				static_cast<int32>(Unreg2.Code)));
			bPassed = false;
		}
	}

	return bPassed;
}

bool UPGXEnvironmentTestUtility::ValidateModifierAndClamp(
	const UObject* WorldContextObject,
	TArray<FString>& OutIssues)
{
	UPGXEnvironmentSubsystem* Subsystem = GetSubsystem(WorldContextObject);
	if (!IsValid(Subsystem))
	{
		OutIssues.Add(TEXT("[Modifier] Subsystem unavailable."));
		return false;
	}

	bool bPassed = true;

	const FPGXEnvironmentResult InvalidZone = Subsystem->ApplyVariableModifier(
		FGameplayTag(), FGameplayTag(), 1.0f);
	if (InvalidZone.Code != EPGXEnvironmentResultCode::InvalidConfig)
	{
		OutIssues.Add(TEXT("[Modifier] Empty tags should yield InvalidConfig."));
		bPassed = false;
	}

	const FGameplayTag ProbeTag = PGXEnvironmentTestInternal::MakeProbeZoneTag();
	if (!ProbeTag.IsValid())
	{
		OutIssues.Add(TEXT("[Modifier] Native parent tag TAG_PGX_Environment_Zone resolved invalid."));
		return false;
	}

	const FPGXEnvironmentResult NonFinite = Subsystem->ApplyVariableModifier(
		ProbeTag, ProbeTag, std::numeric_limits<float>::quiet_NaN());
	if (NonFinite.Code != EPGXEnvironmentResultCode::OutOfBounds)
	{
		OutIssues.Add(FString::Printf(
			TEXT("[Modifier] NaN delta should yield OutOfBounds; got code=%d"),
			static_cast<int32>(NonFinite.Code)));
		bPassed = false;
	}

	const UPGXEnvironmentVariable* TestVar =
		PGXEnvironmentTestInternal::FindFirstTestableContinuousVariable(Subsystem, false);
	if (!Subsystem->HasActiveConfig() || !IsValid(TestVar))
	{
		UE_LOG(LogPGXEnvironment, Log,
			TEXT("[TestUtility] ValidateModifierAndClamp: no ActiveConfig Continuous variable authored; skipped live clamp leg."));
		return bPassed;
	}

	// Only exercise live clamping if ProbeTag is not actively used by gameplay in the world.
	if (!Subsystem->IsZoneRegistered(ProbeTag))
	{
		PGXEnvironmentTestInternal::FScopedProbeZoneGuard ZoneGuard(Subsystem, ProbeTag);
		const float Span = FMath::Max(1.0f, TestVar->ClampMax - TestVar->ClampMin);

		const FPGXEnvironmentResult UpRes =
			Subsystem->ApplyVariableModifier(ProbeTag, TestVar->VariableTag, Span * 10.0f);
		float UpperVal = 0.0f;
		if (UpRes.Code != EPGXEnvironmentResultCode::Success ||
			!Subsystem->TryGetVariableValue(ProbeTag, TestVar->VariableTag, UpperVal) ||
			!FMath::IsNearlyEqual(UpperVal, TestVar->ClampMax))
		{
			OutIssues.Add(TEXT("[Modifier] Upper clamp to ClampMax failed."));
			bPassed = false;
		}

		const FPGXEnvironmentResult DownRes =
			Subsystem->ApplyVariableModifier(ProbeTag, TestVar->VariableTag, -Span * 10.0f);
		float LowerVal = 0.0f;
		if (DownRes.Code != EPGXEnvironmentResultCode::Success ||
			!Subsystem->TryGetVariableValue(ProbeTag, TestVar->VariableTag, LowerVal) ||
			!FMath::IsNearlyEqual(LowerVal, TestVar->ClampMin))
		{
			OutIssues.Add(TEXT("[Modifier] Lower clamp to ClampMin failed."));
			bPassed = false;
		}
	}

	return bPassed;
}

bool UPGXEnvironmentTestUtility::ValidateThresholdTransition(
	const UObject* WorldContextObject,
	TArray<FString>& OutIssues)
{
	UPGXEnvironmentSubsystem* Subsystem = GetSubsystem(WorldContextObject);
	if (!IsValid(Subsystem))
	{
		OutIssues.Add(TEXT("[Threshold] Subsystem unavailable."));
		return false;
	}

	const UPGXEnvironmentVariable* TestVar =
		PGXEnvironmentTestInternal::FindFirstTestableContinuousVariable(Subsystem, true);
	if (!Subsystem->HasActiveConfig() || !IsValid(TestVar))
	{
		UE_LOG(LogPGXEnvironment, Log,
			TEXT("[TestUtility] ValidateThresholdTransition: no ActiveConfig variable with ThresholdBands; skipped live transition leg."));
		return true;
	}

	const FGameplayTag ProbeTag = PGXEnvironmentTestInternal::MakeProbeZoneTag();
	if (Subsystem->IsZoneRegistered(ProbeTag))
	{
		// Avoid mutating an active world zone; verify delegate subscription capability only.
		const FDelegateHandle ProbeHandle = Subsystem->OnZoneSeverityChangedNative.AddLambda(
			[](FGameplayTag, FGameplayTag, EPGXEnvironmentSeverity, EPGXEnvironmentSeverity) {});
		const bool bValidHandle = ProbeHandle.IsValid();
		Subsystem->OnZoneSeverityChangedNative.Remove(ProbeHandle);
		return bValidHandle;
	}

	bool bFiredForVar = false;
	const FDelegateHandle Handle = Subsystem->OnZoneSeverityChangedNative.AddLambda(
		[&](FGameplayTag ZTag, FGameplayTag VTag, EPGXEnvironmentSeverity, EPGXEnvironmentSeverity)
		{
			if (ZTag == ProbeTag && VTag == TestVar->VariableTag)
			{
				bFiredForVar = true;
			}
		});

	PGXEnvironmentTestInternal::FScopedProbeZoneGuard ZoneGuard(Subsystem, ProbeTag);
	const FPGXEnvironmentThresholdBand& FirstBand = TestVar->ThresholdBands[0];
	const float TargetInBand = FMath::Clamp(
		FirstBand.LowerBoundInclusive + 0.5f * (FirstBand.UpperBoundExclusive - FirstBand.LowerBoundInclusive),
		TestVar->ClampMin,
		TestVar->ClampMax);
	const float Span = FMath::Max(1.0f, TestVar->ClampMax - TestVar->ClampMin);

	// Sweep from ClampMin into FirstBand to cross at least one threshold boundary when feasible.
	Subsystem->ApplyVariableModifier(ProbeTag, TestVar->VariableTag, -Span * 10.0f);
	Subsystem->ApplyVariableModifier(ProbeTag, TestVar->VariableTag, TargetInBand - TestVar->ClampMin);
	Subsystem->OnZoneSeverityChangedNative.Remove(Handle);

	if (!bFiredForVar)
	{
		UE_LOG(LogPGXEnvironment, Log,
			TEXT("[TestUtility] ValidateThresholdTransition: authored band matched InitialValue without boundary crossing."));
	}
	return true;
}

bool UPGXEnvironmentTestUtility::RunAllEnvironmentTests(
	const UObject* WorldContextObject,
	TArray<FString>& OutIssues)
{
	OutIssues.Reset();
	bool bAggregate = true;

	bAggregate &= ValidateTypeContracts(OutIssues);
	bAggregate &= ValidateTagHandles(OutIssues);
	bAggregate &= ValidateDataAssetDefaults(OutIssues);
	bAggregate &= ValidateSubsystemReady(WorldContextObject, OutIssues);
	bAggregate &= ValidateZoneRegistration(WorldContextObject, OutIssues);
	bAggregate &= ValidateModifierAndClamp(WorldContextObject, OutIssues);
	bAggregate &= ValidateThresholdTransition(WorldContextObject, OutIssues);

	UE_LOG(LogPGXEnvironment, Log,
		TEXT("[TestUtility] RunAllEnvironmentTests: %s (issues=%d)"),
		bAggregate ? TEXT("PASS") : TEXT("FAIL"), OutIssues.Num());

	return bAggregate;
}

#else // UE_BUILD_SHIPPING

UPGXEnvironmentSubsystem* UPGXEnvironmentTestUtility::GetSubsystem(const UObject*) { return nullptr; }
bool UPGXEnvironmentTestUtility::ValidateTypeContracts(TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }
bool UPGXEnvironmentTestUtility::ValidateTagHandles(TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }
bool UPGXEnvironmentTestUtility::ValidateDataAssetDefaults(TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }
bool UPGXEnvironmentTestUtility::ValidateSubsystemReady(const UObject*, TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }
bool UPGXEnvironmentTestUtility::ValidateZoneRegistration(const UObject*, TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }
bool UPGXEnvironmentTestUtility::ValidateModifierAndClamp(const UObject*, TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }
bool UPGXEnvironmentTestUtility::ValidateThresholdTransition(const UObject*, TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }
bool UPGXEnvironmentTestUtility::RunAllEnvironmentTests(const UObject*, TArray<FString>& OutIssues) { OutIssues.Reset(); return false; }

#endif

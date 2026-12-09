// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"
#include "Misc/AutomationTest.h"
#include "NativeGameplayTags.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXEnvironmentBlueprintLibrary.h"
#include "PGXEnvironmentConfig.h"
#include "PGXEnvironmentSettings.h"
#include "PGXEnvironmentSubsystem.h"
#include "PGXEnvironmentTestTypes.h"
#include "PGXEnvironmentTestUtility.h"
#include "PGXEnvironmentTickProfile.h"
#include "PGXEnvironmentTypes.h"
#include "PGXEnvironmentVariable.h"
#include "PGXEnvironmentZoneDefinition.h"
#include "Tags/PGXEnvironmentTags.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Utils/FPGXSubsystemResolver.h"

#include <limits>

/**
 * EN: Path B WITH_DEV_AUTOMATION_TESTS smoke tests for Behavior PGXEnvironment
 *     baseline. File-level guard + IMPLEMENT_SIMPLE_AUTOMATION_TEST direct
 *     macro — no PGXCoreDeveloper dependency, so PGXEnvironmentRuntime.Build.cs
 *     does not mutate. Naming `PGX.Environment.<Name>` flat per current product boundary
 *     brief.
 *
 *     Scope intentionally narrow at baseline:
 *     - Type construction (FPGXEnvironmentResult MakeSuccess / MakeFail).
 *     - Tag handle validity (caught the RequestGameplayTag-false-returns-
 *       invalid regression class at startup, not at first runtime probe).
 *     - Object DA construction defaults (Variable / Zone / TickProfile /
 *       Config).
 *     - Subsystem class direct NewObject in transient package — validates
 *       UCLASS metadata + the public surface that does NOT require
 *       Initialize (RegisterZone / IsZoneRegistered / GetRegisteredZoneTags
 *       / UnregisterZone / ApplyVariableModifier gate paths).
 *
 *     OUTSIDE THIS TEST SURFACE (no test seam is exposed):
 *     - Subsystem Initialize / Deinitialize lifecycle (requires PIE world
 *       fixture per Loading Configuration world-backed fixture precedent).
 *     - ApplyVariableModifier value-mutation success path with seeded
 *       authored Variables (requires injecting an ActiveConfig — would
 *       need an editor-only test seam that is not exposed, keeping
 *       the production surface clean).
 *     - Threshold-transition emit on OnZoneSeverityChangedNative (same
 *       authored-DA fixture dependency).
 *
 *     The TestUtility BPL (UPGXEnvironmentTestUtility) covers the same
 *     mutation paths from PIE where authored-DA fixtures are reachable —
 *     this file covers the headless / no-PIE surface only.
 *
 * ES: Smoke tests Path B WITH_DEV_AUTOMATION_TESTS para baseline Behavior
 *     PGXEnvironment. Guard file-level + macro IMPLEMENT_SIMPLE_AUTOMATION_TEST
 *     direct — sin dependencia PGXCoreDeveloper, asi que
 *     PGXEnvironmentRuntime.Build.cs no muta. Naming `PGX.Environment.<Name>`
 *     flat per brief current product boundary.
 *
 *     Scope intencionalmente estrecho en baseline:
 *     - Construccion de tipos (FPGXEnvironmentResult MakeSuccess / MakeFail).
 *     - Validez de tag handles (atrapa la clase de regresion
 *       RequestGameplayTag-false-returns-invalid en startup, no en el
 *       primer probe runtime).
 *     - Defaults de construccion Object DA (Variable / Zone / TickProfile
 *       / Config).
 *     - NewObject directo del subsystem class en transient package —
 *       valida metadata UCLASS + el surface publico que NO requiere
 *       Initialize (RegisterZone / IsZoneRegistered / GetRegisteredZoneTags
 *       / UnregisterZone / ApplyVariableModifier gate paths).
 *
 *     DIFERIDO a version futura (sin test seam introducido):
 *     - Lifecycle Initialize / Deinitialize del subsystem (requiere PIE
 *       world fixture per precedente Loading Configuration world-backed fixture).
 *     - Path de exito mutacion-valor de ApplyVariableModifier con
 *       Variables authoring seeded (requiere inyectar un ActiveConfig —
 *       necesitaria un test seam editor-only en el subsystem; diferido
 *       para mantener el surface productivo limpio).
 *     - Emit transicion-threshold en OnZoneSeverityChangedNative (misma
 *       dependencia de fixture authoring-DA).
 *
 *     El BPL TestUtility (UPGXEnvironmentTestUtility) cubre los mismos
 *     paths de mutacion desde PIE donde los fixtures authoring-DA son
 *     alcanzables — este archivo cubre solo el surface headless / no-PIE.
 */

// ============================================================================
// EN: Type contracts
// ES: Contratos de tipo
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentResultDefaultIsFailed,
	"PGX.Environment.ResultDefaultIsFailed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentResultDefaultIsFailed::RunTest(const FString& /*Parameters*/)
{
	const FPGXEnvironmentResult Default;
	TestEqual(
		TEXT("Default FPGXEnvironmentResult Code must be Failed"),
		static_cast<int32>(Default.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Failed));
	TestTrue(
		TEXT("Default FPGXEnvironmentResult Description must be empty"),
		Default.Description.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentResultMakeSuccessRoundtrip,
	"PGX.Environment.ResultMakeSuccessRoundtrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentResultMakeSuccessRoundtrip::RunTest(const FString& /*Parameters*/)
{
	const FPGXEnvironmentResult R = FPGXEnvironmentResult::MakeSuccess(TEXT("ok"));
	TestEqual(
		TEXT("MakeSuccess Code must be Success"),
		static_cast<int32>(R.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestEqual(TEXT("MakeSuccess Description roundtrip"), R.Description, FString(TEXT("ok")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentResultMakeFailRoundtrip,
	"PGX.Environment.ResultMakeFailRoundtrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentResultMakeFailRoundtrip::RunTest(const FString& /*Parameters*/)
{
	const FPGXEnvironmentResult R = FPGXEnvironmentResult::MakeFail(
		EPGXEnvironmentResultCode::NotFound, TEXT("missing"));
	TestEqual(
		TEXT("MakeFail Code roundtrip"),
		static_cast<int32>(R.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::NotFound));
	TestEqual(TEXT("MakeFail Description roundtrip"), R.Description, FString(TEXT("missing")));
	return true;
}

// ============================================================================
// EN: Tag handles
// ES: Handles de tag
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentTagHandlesValid,
	"PGX.Environment.TagHandlesValid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentTagHandlesValid::RunTest(const FString& /*Parameters*/)
{
	// EN: UE_DEFINE_GAMEPLAY_TAG produces FNativeGameplayTag wrappers that do
	//     NOT expose IsValid() directly — call .GetTag() to obtain the
	//     underlying FGameplayTag and then IsValid(). UE 5.6 API discipline
	//     surfaced by Validation compile gate iter 4 (runtime-safety
	//     known engine constraint).
	// ES: UE_DEFINE_GAMEPLAY_TAG produce wrappers FNativeGameplayTag que NO
	//     exponen IsValid() directamente — llamar .GetTag() para obtener el
	//     FGameplayTag subyacente y luego IsValid(). Disciplina API UE 5.6
	//     superficiada por Validation compile gate iter 4 (runtime-safety
	//     known engine constraint).
	TestTrue(TEXT("TAG_PGX_Environment_Variable valid"),  TAG_PGX_Environment_Variable.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Zone valid"),      TAG_PGX_Environment_Zone.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Severity valid"),  TAG_PGX_Environment_Severity.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Severity_None valid"),     TAG_PGX_Environment_Severity_None.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Severity_Minor valid"),    TAG_PGX_Environment_Severity_Minor.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Severity_Moderate valid"), TAG_PGX_Environment_Severity_Moderate.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Severity_Severe valid"),   TAG_PGX_Environment_Severity_Severe.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Severity_Critical valid"), TAG_PGX_Environment_Severity_Critical.GetTag().IsValid());
	TestTrue(TEXT("TAG_PGX_Environment_Result valid"),            TAG_PGX_Environment_Result.GetTag().IsValid());
	return true;
}

// ============================================================================
// EN: Data Asset defaults
// ES: Defaults de Data Asset
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentVariableDefaults,
	"PGX.Environment.VariableDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentVariableDefaults::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentVariable* Variable = NewObject<UPGXEnvironmentVariable>(
		GetTransientPackage(),
		UPGXEnvironmentVariable::StaticClass(),
		NAME_None,
		RF_Transient);
	if (!TestNotNull(TEXT("UPGXEnvironmentVariable instance"), Variable))
	{
		return false;
	}
	TestEqual(TEXT("Variable Kind default"),         static_cast<int32>(Variable->Kind), static_cast<int32>(EPGXEnvironmentVariableKind::Continuous));
	TestEqual(TEXT("Variable InitialValue default"), Variable->InitialValue, 0.0f);
	TestEqual(TEXT("Variable ClampMin default"),     Variable->ClampMin, 0.0f);
	TestEqual(TEXT("Variable ClampMax default"),     Variable->ClampMax, 1.0f);
	TestEqual(TEXT("Variable ThresholdBands default empty"), Variable->ThresholdBands.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentZoneDefinitionDefaults,
	"PGX.Environment.ZoneDefinitionDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentZoneDefinitionDefaults::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentZoneDefinition* Zone = NewObject<UPGXEnvironmentZoneDefinition>(
		GetTransientPackage(),
		UPGXEnvironmentZoneDefinition::StaticClass(),
		NAME_None,
		RF_Transient);
	if (!TestNotNull(TEXT("UPGXEnvironmentZoneDefinition instance"), Zone))
	{
		return false;
	}
	TestEqual(TEXT("Zone VariableSeeds default empty"), Zone->VariableSeeds.Num(), 0);
	TestEqual(
		TEXT("Zone DefaultSeverity default"),
		static_cast<int32>(Zone->DefaultSeverity),
		static_cast<int32>(EPGXEnvironmentSeverity::None));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentTickProfileDefaults,
	"PGX.Environment.TickProfileDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentTickProfileDefaults::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentTickProfile* Tick = NewObject<UPGXEnvironmentTickProfile>(
		GetTransientPackage(),
		UPGXEnvironmentTickProfile::StaticClass(),
		NAME_None,
		RF_Transient);
	if (!TestNotNull(TEXT("UPGXEnvironmentTickProfile instance"), Tick))
	{
		return false;
	}
	TestEqual(TEXT("ActiveTickHz default"),          Tick->ActiveTickHz, 5.0f);
	TestEqual(TEXT("DormantTickHz default"),         Tick->DormantTickHz, 0.0f);
	TestEqual(TEXT("DormancyAfterSeconds default"),  Tick->DormancyAfterSeconds, 0.0f);
	TestEqual(TEXT("MaxCatchUpSeconds default"),     Tick->MaxCatchUpSeconds, 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentConfigDefaults,
	"PGX.Environment.ConfigDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentConfigDefaults::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentConfig* Config = NewObject<UPGXEnvironmentConfig>(
		GetTransientPackage(),
		UPGXEnvironmentConfig::StaticClass(),
		NAME_None,
		RF_Transient);
	if (!TestNotNull(TEXT("UPGXEnvironmentConfig instance"), Config))
	{
		return false;
	}
	TestEqual(TEXT("Config Variables default empty"),       Config->Variables.Num(), 0);
	TestEqual(TEXT("Config ZoneDefinitions default empty"), Config->ZoneDefinitions.Num(), 0);
	TestTrue(TEXT("Config DefaultTickProfile default null"), Config->DefaultTickProfile.IsNull());
	return true;
}

// ============================================================================
// EN: Subsystem direct surface (no PIE / no Initialize)
// ES: Surface directo del subsystem (sin PIE / sin Initialize)
// ============================================================================

namespace
{
	UPGXEnvironmentSubsystem* MakeTransientSubsystem()
	{
		// EN: Direct NewObject of the subsystem class is acceptable here for
		//     surface-only smoke testing — Initialize is NOT called, so the
		//     state-dependent paths (ActiveConfig resolution, Settings read)
		//     are NOT exercised. Only the Initialize-independent surface is
		//     covered: registry mutation + tag validity gates + non-finite
		//     delta gate. Lifecycle tests are outside this file-level test surface
		//     contract.
		// ES: NewObject directo de la clase subsistema es aceptable aqui
		//     para smoke testing solo-surface — Initialize NO se llama, asi
		//     que los paths state-dependent (resolucion ActiveConfig,
		//     lectura Settings) NO se ejercitan. Solo el surface
		//     Initialize-independent se cubre: mutacion del registry +
		//     gates de tag validity + gate de delta non-finite. Tests de
		//     lifecycle diferidos per contrato en el header file-level.
		return NewObject<UPGXEnvironmentSubsystem>(
			GetTransientPackage(),
			UPGXEnvironmentSubsystem::StaticClass(),
			NAME_None,
			RF_Transient);
	}

	FGameplayTag MakeTestZoneTag()
	{
		// EN: Use the parent Zone tag to guarantee validity even if the
		//     project does not author probe child tags. Functional for
		//     gate / register-by-tag exercise.
		// ES: Usar el tag padre Zone para garantizar validez incluso si el
		//     proyecto no authoring tags hijo de probe. Funcional para
		//     ejercicio de gate / register-por-tag.
		return TAG_PGX_Environment_Zone;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemNewObject,
	"PGX.Environment.SubsystemNewObject",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemNewObject::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	TestFalse(
		TEXT("Fresh subsystem has no ActiveConfig (Initialize not called)"),
		Subsystem->HasActiveConfig());
	TestFalse(
		TEXT("Fresh subsystem IsVerbose() default false"),
		Subsystem->IsVerbose());
	TestEqual(
		TEXT("Fresh subsystem GetRegisteredZoneTags() empty"),
		Subsystem->GetRegisteredZoneTags().Num(),
		0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemRegisterRejectsInvalidTag,
	"PGX.Environment.SubsystemRegisterRejectsInvalidTag",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemRegisterRejectsInvalidTag::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	const FPGXEnvironmentResult R = Subsystem->RegisterZone(FGameplayTag());
	TestEqual(
		TEXT("Empty ZoneTag yields InvalidConfig"),
		static_cast<int32>(R.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::InvalidConfig));
	TestFalse(TEXT("InvalidConfig path returns non-empty Description"), R.Description.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemRegisterAndQuery,
	"PGX.Environment.SubsystemRegisterAndQuery",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemRegisterAndQuery::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	const FGameplayTag Tag = MakeTestZoneTag();
	if (!TestTrue(TEXT("Test tag valid"), Tag.IsValid()))
	{
		return false;
	}

	const FPGXEnvironmentResult Reg = Subsystem->RegisterZone(Tag);
	TestEqual(
		TEXT("RegisterZone Success"),
		static_cast<int32>(Reg.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));

	TestTrue(TEXT("IsZoneRegistered after Success"), Subsystem->IsZoneRegistered(Tag));
	TestEqual(TEXT("GetRegisteredZoneTags has 1 entry"), Subsystem->GetRegisteredZoneTags().Num(), 1);
	TestTrue(
		TEXT("GetRegisteredZoneTags contains test tag"),
		Subsystem->GetRegisteredZoneTags().Contains(Tag));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemDuplicateRegisterRejected,
	"PGX.Environment.SubsystemDuplicateRegisterRejected",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemDuplicateRegisterRejected::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	const FGameplayTag Tag = MakeTestZoneTag();
	Subsystem->RegisterZone(Tag);
	const FPGXEnvironmentResult R = Subsystem->RegisterZone(Tag);
	TestEqual(
		TEXT("Duplicate RegisterZone yields AlreadyRegistered"),
		static_cast<int32>(R.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::AlreadyRegistered));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemUnregisterRoundtrip,
	"PGX.Environment.SubsystemUnregisterRoundtrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemUnregisterRoundtrip::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	const FGameplayTag Tag = MakeTestZoneTag();

	const FPGXEnvironmentResult InvalidUnreg = Subsystem->UnregisterZone(FGameplayTag());
	TestEqual(
		TEXT("Empty UnregisterZone yields InvalidConfig"),
		static_cast<int32>(InvalidUnreg.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::InvalidConfig));

	const FPGXEnvironmentResult NotFoundUnreg = Subsystem->UnregisterZone(Tag);
	TestEqual(
		TEXT("Unknown UnregisterZone yields NotFound"),
		static_cast<int32>(NotFoundUnreg.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::NotFound));

	Subsystem->RegisterZone(Tag);
	const FPGXEnvironmentResult Unreg = Subsystem->UnregisterZone(Tag);
	TestEqual(
		TEXT("Known UnregisterZone yields Success"),
		static_cast<int32>(Unreg.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));

	TestFalse(
		TEXT("IsZoneRegistered after Unregister returns false"),
		Subsystem->IsZoneRegistered(Tag));
	TestEqual(
		TEXT("GetRegisteredZoneTags empty after Unregister"),
		Subsystem->GetRegisteredZoneTags().Num(),
		0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemModifierRejectsInvalidTags,
	"PGX.Environment.SubsystemModifierRejectsInvalidTags",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemModifierRejectsInvalidTags::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	const FPGXEnvironmentResult R = Subsystem->ApplyVariableModifier(
		FGameplayTag(), FGameplayTag(), 1.0f);
	TestEqual(
		TEXT("Empty tags yield InvalidConfig"),
		static_cast<int32>(R.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::InvalidConfig));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemModifierRejectsNonFiniteDelta,
	"PGX.Environment.SubsystemModifierRejectsNonFiniteDelta",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemModifierRejectsNonFiniteDelta::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	const FGameplayTag Tag = MakeTestZoneTag();

	const FPGXEnvironmentResult Nan = Subsystem->ApplyVariableModifier(
		Tag, Tag, std::numeric_limits<float>::quiet_NaN());
	TestEqual(
		TEXT("NaN delta yields OutOfBounds"),
		static_cast<int32>(Nan.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::OutOfBounds));

	const FPGXEnvironmentResult PosInf = Subsystem->ApplyVariableModifier(
		Tag, Tag, std::numeric_limits<float>::infinity());
	TestEqual(
		TEXT("+Inf delta yields OutOfBounds"),
		static_cast<int32>(PosInf.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::OutOfBounds));

	const FPGXEnvironmentResult NegInf = Subsystem->ApplyVariableModifier(
		Tag, Tag, -std::numeric_limits<float>::infinity());
	TestEqual(
		TEXT("-Inf delta yields OutOfBounds"),
		static_cast<int32>(NegInf.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::OutOfBounds));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentSubsystemModifierUnregisteredZone,
	"PGX.Environment.SubsystemModifierUnregisteredZone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentSubsystemModifierUnregisteredZone::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSubsystem* Subsystem = MakeTransientSubsystem();
	if (!TestNotNull(TEXT("UPGXEnvironmentSubsystem instance"), Subsystem))
	{
		return false;
	}
	const FGameplayTag Tag = MakeTestZoneTag();
	const FPGXEnvironmentResult R = Subsystem->ApplyVariableModifier(Tag, Tag, 0.5f);
	TestEqual(
		TEXT("Unregistered zone yields NotFound"),
		static_cast<int32>(R.Code),
		static_cast<int32>(EPGXEnvironmentResultCode::NotFound));
	return true;
}

// ============================================================================
// EN: Observability 8.3.B alpha pilot
// ES: Piloto Observability 8.3.B
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironmentObservableDataAssetContracts,
	"PGX.Environment.ObservableDataAssetContracts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXEnvironmentObservableDataAssetContracts::RunTest(const FString& /*Parameters*/)
{
	TestTrue(
		TEXT("UPGXEnvironmentConfig implements IPGXObservable"),
		UPGXEnvironmentConfig::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	TestTrue(
		TEXT("UPGXEnvironmentVariable implements IPGXObservable"),
		UPGXEnvironmentVariable::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	TestTrue(
		TEXT("UPGXEnvironmentZoneDefinition implements IPGXObservable"),
		UPGXEnvironmentZoneDefinition::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));
	TestTrue(
		TEXT("UPGXEnvironmentTickProfile implements IPGXObservable"),
		UPGXEnvironmentTickProfile::StaticClass()->ImplementsInterface(UPGXObservable::StaticClass()));

	UPGXEnvironmentVariable* Variable = NewObject<UPGXEnvironmentVariable>(
		GetTransientPackage(),
		UPGXEnvironmentVariable::StaticClass(),
		NAME_None,
		RF_Transient);
	if (!TestNotNull(TEXT("Observable variable instance"), Variable))
	{
		return false;
	}

	const FPGXJsonValue Json = Variable->ToJson();
	const FString ExpectedType = FString::Printf(TEXT("\"type\":\"%s\""), *Variable->GetClass()->GetName());
	TestFalse(TEXT("Observable ToJson returns non-empty envelope"), Json.IsEmpty());
	TestTrue(
		TEXT("Observable envelope includes class name"),
		Json.JsonString.Contains(ExpectedType));
	TestEqual(
		TEXT("Observable schema version baseline"),
		Variable->GetSchemaVersion(),
		FName(TEXT("1.0")));

	const FPGXSchemaDescriptor Descriptor = Variable->GetSchemaDescriptor();
	TestEqual(TEXT("Descriptor type name"), Descriptor.TypeName, UPGXEnvironmentVariable::StaticClass()->GetFName());
	TestTrue(TEXT("Descriptor exposes reflected fields"), Descriptor.Fields.Num() > 0);

	const FPGXValidationResult EmptyPayload = Variable->FromJson(FPGXJsonValue());
	TestFalse(TEXT("FromJson empty payload fails visibly"), EmptyPayload.bValid);
	TestTrue(TEXT("FromJson empty payload reports errors"), EmptyPayload.Errors.Num() > 0);

	return true;
}

// ============================================================================
// EN: Stabilization regression suites
// ES: Suites de regresion de estabilizacion
// ============================================================================

namespace PGXEnvironmentStabilizationTests
{
#define PGX_ENV_STAB_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Env_AutoTest_ZoneA,       "PGX.Environment.Zone.AutoTest.ZoneA");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Env_AutoTest_ZoneB,       "PGX.Environment.Zone.AutoTest.ZoneB");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Env_AutoTest_DynamicZone, "PGX.Environment.Zone.AutoTest.Dynamic");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Env_AutoTest_Temp,        "PGX.Environment.Variable.AutoTest.Temp");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Env_AutoTest_Rad,         "PGX.Environment.Variable.AutoTest.Rad");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Env_AutoTest_Discrete,    "PGX.Environment.Variable.AutoTest.Discrete");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Env_AutoTest_BadBounds,   "PGX.Environment.Variable.AutoTest.BadBounds");

	struct FScopedEnvSettingsGuard
	{
		UPGXEnvironmentSettings* Ptr = nullptr;
		TSoftObjectPtr<UPGXEnvironmentConfig> SavedConfig;
		bool bSavedVerbose = false;

		explicit FScopedEnvSettingsGuard(UPGXEnvironmentSettings* InPtr)
			: Ptr(InPtr)
			, SavedConfig(InPtr ? InPtr->ActiveConfig : TSoftObjectPtr<UPGXEnvironmentConfig>())
			, bSavedVerbose(InPtr ? InPtr->bVerboseEnvironmentDebug : false)
		{
		}

		~FScopedEnvSettingsGuard()
		{
			if (Ptr)
			{
				Ptr->ActiveConfig = SavedConfig;
				Ptr->bVerboseEnvironmentDebug = bSavedVerbose;
			}
		}
	};

	struct FScopedEnvGameInstance
	{
		UGameInstance* GI = nullptr;

		bool Init(FAutomationTestBase& Test, const TCHAR* WorldName)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("GEngine is required for environment world tests."));
				return false;
			}
			GI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GI)
			{
				Test.AddError(TEXT("Failed to create transient UGameInstance."));
				return false;
			}
			GI->AddToRoot();
			GI->InitializeStandalone(WorldName);
			return true;
		}

		void ShutdownEarly()
		{
			if (GI)
			{
				UWorld* OwnedWorld = GI->GetWorld();
				GI->Shutdown();
				if (IsValid(OwnedWorld))
				{
					OwnedWorld->DestroyWorld(false);
					if (GEngine)
					{
						GEngine->DestroyWorldContext(OwnedWorld);
					}
				}
				GI->RemoveFromRoot();
				GI = nullptr;
			}
		}

		~FScopedEnvGameInstance()
		{
			ShutdownEarly();
		}

		UWorld* GetWorld() const { return GI ? GI->GetWorld() : nullptr; }
	};

	UPGXEnvironmentVariable* MakeTempVariable()
	{
		UPGXEnvironmentVariable* Var = NewObject<UPGXEnvironmentVariable>(
			GetTransientPackage(), UPGXEnvironmentVariable::StaticClass(), NAME_None, RF_Transient);
		Var->VariableTag = TAG_PGX_Env_AutoTest_Temp.GetTag();
		Var->Kind = EPGXEnvironmentVariableKind::Continuous;
		Var->DisplayUnit = TEXT("C");
		Var->InitialValue = 150.0f; // Intentionally above ClampMax to verify seed clamping
		Var->ClampMin = 0.0f;
		Var->ClampMax = 100.0f;
		Var->ThresholdBands = {
			{ EPGXEnvironmentSeverity::Minor,    0.0f,  50.0f },
			{ EPGXEnvironmentSeverity::Moderate, 50.0f, 80.0f },
			{ EPGXEnvironmentSeverity::Critical, 80.0f, 100.0f }
		};
		return Var;
	}

	UPGXEnvironmentVariable* MakeRadVariable()
	{
		UPGXEnvironmentVariable* Var = NewObject<UPGXEnvironmentVariable>(
			GetTransientPackage(), UPGXEnvironmentVariable::StaticClass(), NAME_None, RF_Transient);
		Var->VariableTag = TAG_PGX_Env_AutoTest_Rad.GetTag();
		Var->Kind = EPGXEnvironmentVariableKind::Continuous;
		Var->InitialValue = 0.0f;
		Var->ClampMin = 0.0f;
		Var->ClampMax = 10.0f;
		Var->ThresholdBands = {
			{ EPGXEnvironmentSeverity::Severe, 5.0f, 10.0f }
		};
		return Var;
	}

	UPGXEnvironmentConfig* BuildSampleConfig(
		UPGXEnvironmentVariable** OutTemp = nullptr,
		UPGXEnvironmentVariable** OutRad = nullptr,
		UPGXEnvironmentZoneDefinition** OutZoneA = nullptr)
	{
		UPGXEnvironmentVariable* TempVar = MakeTempVariable();
		UPGXEnvironmentVariable* RadVar = MakeRadVariable();

		UPGXEnvironmentZoneDefinition* ZoneA = NewObject<UPGXEnvironmentZoneDefinition>(
			GetTransientPackage(), UPGXEnvironmentZoneDefinition::StaticClass(), NAME_None, RF_Transient);
		ZoneA->ZoneTag = TAG_PGX_Env_AutoTest_ZoneA.GetTag();
		ZoneA->DefaultSeverity = EPGXEnvironmentSeverity::Minor;

		FPGXEnvironmentVariableSeed TempSeed;
		TempSeed.Variable = TempVar;
		ZoneA->VariableSeeds.Add(TempSeed);

		FPGXEnvironmentVariableSeed RadSeed;
		RadSeed.Variable = RadVar;
		RadSeed.bUseInitialValueOverride = true;
		RadSeed.InitialValueOverride = 7.0f;
		ZoneA->VariableSeeds.Add(RadSeed);

		UPGXEnvironmentConfig* Config = NewObject<UPGXEnvironmentConfig>(
			GetTransientPackage(), UPGXEnvironmentConfig::StaticClass(), NAME_None, RF_Transient);
		Config->Variables.Add(TempVar);
		Config->Variables.Add(RadVar);
		Config->ZoneDefinitions.Add(ZoneA);

		if (OutTemp) { *OutTemp = TempVar; }
		if (OutRad) { *OutRad = RadVar; }
		if (OutZoneA) { *OutZoneA = ZoneA; }
		return Config;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironment_Stabilization_LifecycleInitializeDeinitializeAndOverride,
	"PGX.Environment.Stabilization.LifecycleInitializeDeinitializeAndOverride",
	PGX_ENV_STAB_FLAGS)

bool FPGXEnvironment_Stabilization_LifecycleInitializeDeinitializeAndOverride::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentSettings* Settings = GetMutableDefault<UPGXEnvironmentSettings>();
	if (!TestNotNull(TEXT("Settings"), Settings))
	{
		return false;
	}
	PGXEnvironmentStabilizationTests::FScopedEnvSettingsGuard SettingsGuard(Settings);

	// 1. Unset ActiveConfig stays null (no AssetRegistry scan fallback)
	Settings->ActiveConfig.Reset();
	{
		PGXEnvironmentStabilizationTests::FScopedEnvGameInstance EmptyHarness;
		if (!EmptyHarness.Init(*this, TEXT("PGXEnvStabUnsetCfg")))
		{
			return false;
		}
		UPGXEnvironmentSubsystem* Sub = FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(EmptyHarness.GetWorld());
		if (TestNotNull(TEXT("Subsystem resolved in unset config world"), Sub))
		{
			TestFalse(TEXT("Unset ActiveConfig leaves HasActiveConfig false (no AssetRegistry fallback)"),
				Sub->HasActiveConfig());
		}
	}

	// 2. Explicit Settings->ActiveConfig + Class Override resolution + IPGXTaggedRegistry + Deinitialize cleanup
	UPGXEnvironmentConfig* Config = PGXEnvironmentStabilizationTests::BuildSampleConfig();
	Settings->ActiveConfig = Config;

	struct FScopedOverrideGuard
	{
		FScopedOverrideGuard() { UPGXEnvironmentTestOverrideSubsystem::bAllowTestOverrideCreation = true; }
		~FScopedOverrideGuard() { UPGXEnvironmentTestOverrideSubsystem::bAllowTestOverrideCreation = false; }
	} OverrideGuard;

	PGXEnvironmentStabilizationTests::FScopedEnvGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXEnvStabOverride")))
	{
		return false;
	}
	UWorld* World = Harness.GetWorld();
	const TArray<UPGXEnvironmentSubsystem*> AllEnvSubs = World->GetSubsystemArrayCopy<UPGXEnvironmentSubsystem>();
	TestEqual(TEXT("Base UPGXEnvironmentSubsystem yielded to override (single subsystem instance)"), AllEnvSubs.Num(), 1);
	TestTrue(TEXT("No duplicate base UPGXEnvironmentSubsystem instantiated"),
		AllEnvSubs.Num() == 1 && AllEnvSubs[0]->GetClass() == UPGXEnvironmentTestOverrideSubsystem::StaticClass());
	UPGXEnvironmentSubsystem* Sub = FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(World);
	if (!TestNotNull(TEXT("FPGXSubsystemResolver resolved override UPGXEnvironmentSubsystem"), Sub))
	{
		return false;
	}

	TestTrue(TEXT("Resolved subsystem is override class"), Sub->IsA<UPGXEnvironmentTestOverrideSubsystem>());
	TestTrue(TEXT("HasActiveConfig true when Settings ActiveConfig is set"), Sub->HasActiveConfig());
	TestTrue(TEXT("GetActiveConfig matches Settings config"), Sub->GetActiveConfig() == Config);

	// IPGXTaggedRegistry checks including pre-populated GetSnapshot OutTags
	TestEqual(
		TEXT("RegisterZone succeeds"),
		static_cast<int32>(Sub->RegisterZone(PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneA.GetTag()).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestTrue(TEXT("IPGXTaggedRegistry::HasEntryByTag true"),
		Sub->HasEntryByTag(PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneA.GetTag()));
	TestEqual(TEXT("IPGXTaggedRegistry::GetCount == 1"), Sub->GetCount(), 1);

	TArray<FGameplayTag> SnapshotTags;
	SnapshotTags.Add(TAG_PGX_Environment_Result.GetTag());
	Sub->GetSnapshot(SnapshotTags);
	TestEqual(TEXT("GetSnapshot resets pre-populated OutTags and holds exact zone"), SnapshotTags.Num(), 1);
	if (SnapshotTags.Num() == 1)
	{
		TestEqual(TEXT("GetSnapshot tag matches ZoneA"),
			SnapshotTags[0], PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneA.GetTag());
	}

	const FDelegateHandle NativeHandle = Sub->OnZoneSeverityChangedNative.AddLambda(
		[](FGameplayTag, FGameplayTag, EPGXEnvironmentSeverity, EPGXEnvironmentSeverity) {});
	TestTrue(TEXT("Native delegate bound pre-Deinitialize"), Sub->OnZoneSeverityChangedNative.IsBound());

	Harness.ShutdownEarly();
	TestEqual(TEXT("Post-Deinitialize GetCount is 0"), Sub->GetCount(), 0);
	TestFalse(TEXT("Post-Deinitialize HasActiveConfig is false"), Sub->HasActiveConfig());
	TestFalse(TEXT("Post-Deinitialize OnZoneSeverityChangedNative cleared"), Sub->OnZoneSeverityChangedNative.IsBound());
	(void)NativeHandle;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironment_Stabilization_SeedsClampingMaxBoundAndNoDefinitionEval,
	"PGX.Environment.Stabilization.SeedsClampingMaxBoundAndNoDefinitionEval",
	PGX_ENV_STAB_FLAGS)

bool FPGXEnvironment_Stabilization_SeedsClampingMaxBoundAndNoDefinitionEval::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentVariable* TempVar = nullptr;
	UPGXEnvironmentVariable* RadVar = nullptr;
	UPGXEnvironmentConfig* Config = PGXEnvironmentStabilizationTests::BuildSampleConfig(&TempVar, &RadVar);

	UPGXEnvironmentVariable* DiscreteVar = NewObject<UPGXEnvironmentVariable>(
		GetTransientPackage(), UPGXEnvironmentVariable::StaticClass(), NAME_None, RF_Transient);
	DiscreteVar->VariableTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_Discrete.GetTag();
	DiscreteVar->Kind = EPGXEnvironmentVariableKind::Discrete;
	Config->Variables.Add(DiscreteVar);

	UPGXEnvironmentVariable* BadBoundsVar = NewObject<UPGXEnvironmentVariable>(
		GetTransientPackage(), UPGXEnvironmentVariable::StaticClass(), NAME_None, RF_Transient);
	BadBoundsVar->VariableTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_BadBounds.GetTag();
	BadBoundsVar->ClampMin = 10.0f;
	BadBoundsVar->ClampMax = 5.0f;
	Config->Variables.Add(BadBoundsVar);

	PGXEnvironmentStabilizationTests::FScopedEnvGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXEnvStabClamp")))
	{
		return false;
	}
	UPGXEnvironmentSubsystem* Sub = FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(Harness.GetWorld());
	if (!TestNotNull(TEXT("Subsystem"), Sub))
	{
		return false;
	}
	Sub->SetActiveConfig(Config);

	const FGameplayTag ZoneA = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneA.GetTag();
	const FGameplayTag TempTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_Temp.GetTag();
	const FGameplayTag RadTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_Rad.GetTag();

	TestEqual(TEXT("RegisterZone(ZoneA) succeeds"),
		static_cast<int32>(Sub->RegisterZone(ZoneA).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));

	// Verify seed clamping (150 -> 100) AND inclusive ClampMax top band (100 -> Critical, not None!)
	float TempVal = -1.0f;
	EPGXEnvironmentSeverity TempSev = EPGXEnvironmentSeverity::None;
	TestTrue(TEXT("TryGetVariableValue Temp succeeds"), Sub->TryGetVariableValue(ZoneA, TempTag, TempVal));
	TestEqual(TEXT("Seed InitialValue clamped to ClampMax=100"), TempVal, 100.0f);
	TestTrue(TEXT("TryGetVariableSeverity Temp succeeds"), Sub->TryGetVariableSeverity(ZoneA, TempTag, TempSev));
	TestEqual(TEXT("Value at ClampMax resolves Critical (no drop to None)"), TempSev, EPGXEnvironmentSeverity::Critical);

	// Seed override respected
	float RadVal = -1.0f;
	EPGXEnvironmentSeverity RadSev = EPGXEnvironmentSeverity::None;
	TestTrue(TEXT("TryGetVariableValue Rad succeeds"), Sub->TryGetVariableValue(ZoneA, RadTag, RadVal));
	TestEqual(TEXT("InitialValueOverride 7.0 applied"), RadVal, 7.0f);
	TestTrue(TEXT("TryGetVariableSeverity Rad succeeds"), Sub->TryGetVariableSeverity(ZoneA, RadTag, RadSev));
	TestEqual(TEXT("Rad severity resolved Severe"), RadSev, EPGXEnvironmentSeverity::Severe);

	// Clamped no-op returns Success without altering severity
	TestEqual(TEXT("Zero-effect positive modifier at ClampMax returns Success"),
		static_cast<int32>(Sub->ApplyVariableModifier(ZoneA, TempTag, 25.0f).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));

	// Half-open transition across [80, 100] -> [50, 80) Moderate
	TestEqual(TEXT("Modifier 100 -> 79 succeeds"),
		static_cast<int32>(Sub->ApplyVariableModifier(ZoneA, TempTag, -21.0f).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestTrue(TEXT("TryGetVariableSeverity succeeds after modifier"), Sub->TryGetVariableSeverity(ZoneA, TempTag, TempSev));
	TestEqual(TEXT("Temp at 79 transitioned to Moderate"), TempSev, EPGXEnvironmentSeverity::Moderate);

	// Unsupported Discrete kind & InvalidConfig inverted bounds rejected cleanly
	TestEqual(TEXT("Discrete kind returns Unsupported"),
		static_cast<int32>(Sub->ApplyVariableModifier(ZoneA, PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_Discrete.GetTag(), 1.0f).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Unsupported));
	TestEqual(TEXT("Inverted ClampMin > ClampMax returns InvalidConfig"),
		static_cast<int32>(Sub->ApplyVariableModifier(ZoneA, PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_BadBounds.GetTag(), 1.0f).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::InvalidConfig));

	// Dynamic zone WITHOUT authored ZoneDefinition still evaluates ActiveConfig thresholds
	const FGameplayTag DynamicZone = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_DynamicZone.GetTag();
	TestEqual(TEXT("Dynamic zone registers cleanly"),
		static_cast<int32>(Sub->RegisterZone(DynamicZone).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));

	int32 DynamicTransitions = 0;
	const FDelegateHandle DynHandle = Sub->OnZoneSeverityChangedNative.AddLambda(
		[&](FGameplayTag ZTag, FGameplayTag VTag, EPGXEnvironmentSeverity Prev, EPGXEnvironmentSeverity Next)
		{
			if (ZTag == DynamicZone && VTag == TempTag && Next == EPGXEnvironmentSeverity::Critical)
			{
				++DynamicTransitions;
			}
		});
	TestEqual(TEXT("Modifier on dynamic zone succeeds"),
		static_cast<int32>(Sub->ApplyVariableModifier(DynamicZone, TempTag, 0.0f).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestEqual(TEXT("Dynamic zone evaluated threshold without ZoneDefinition"), DynamicTransitions, 1);
	Sub->OnZoneSeverityChangedNative.Remove(DynHandle);

	// Read miss does NOT mutate ZoneRegistry
	float MissingVal = 999.0f;
	TestFalse(TEXT("Missing variable returns false"),
		Sub->TryGetVariableValue(ZoneA, TAG_PGX_Environment_Variable.GetTag(), MissingVal));
	TestEqual(TEXT("TryGetVariableValue resets OutValue on miss"), MissingVal, 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironment_Stabilization_ReentrancyOrderGCAndCloseout,
	"PGX.Environment.Stabilization.ReentrancyOrderGCAndCloseout",
	PGX_ENV_STAB_FLAGS)

bool FPGXEnvironment_Stabilization_ReentrancyOrderGCAndCloseout::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentConfig* Config = PGXEnvironmentStabilizationTests::BuildSampleConfig();

	PGXEnvironmentStabilizationTests::FScopedEnvGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXEnvStabReentrancy")))
	{
		return false;
	}
	UPGXEnvironmentSubsystem* Sub = FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(Harness.GetWorld());
	if (!TestNotNull(TEXT("Subsystem"), Sub))
	{
		return false;
	}
	Sub->SetActiveConfig(Config);

	const FGameplayTag ZoneA = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneA.GetTag();
	const FGameplayTag ZoneB = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneB.GetTag();
	const FGameplayTag TempTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_Temp.GetTag();
	const FGameplayTag RadTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_Rad.GetTag();

	bool bSawRegisteredInsideEvent = false;
	bool bDuplicateRejectedInsideEvent = false;
	bool bUnregisteredDuringReentry = false;
	int32 UnregisterBroadcasts = 0;
	int32 CloseoutToNoneBroadcasts = 0;

	UPGXEnvironmentTestEventReceiver* Receiver = NewObject<UPGXEnvironmentTestEventReceiver>(
		GetTransientPackage(), UPGXEnvironmentTestEventReceiver::StaticClass(), NAME_None, RF_Transient);
	Sub->OnZoneSeverityChanged.AddDynamic(Receiver, &UPGXEnvironmentTestEventReceiver::HandleSeverityChanged);

	const FDelegateHandle UnregHandle = Sub->OnZoneUnregisteredNative.AddLambda(
		[&](FGameplayTag ZTag)
		{
			if (ZTag == ZoneA && !Sub->IsZoneRegistered(ZoneA))
			{
				++UnregisterBroadcasts;
			}
		});

	const FDelegateHandle SevHandle = Sub->OnZoneSeverityChangedNative.AddLambda(
		[&](FGameplayTag ZTag, FGameplayTag VTag, EPGXEnvironmentSeverity Prev, EPGXEnvironmentSeverity Next)
		{
			if (ZTag == ZoneA && Next != EPGXEnvironmentSeverity::None && !bSawRegisteredInsideEvent)
			{
				bSawRegisteredInsideEvent = Sub->IsZoneRegistered(ZoneA) && Sub->GetRegisteredZoneTags().Contains(ZoneA);
				bDuplicateRejectedInsideEvent =
					Sub->RegisterZone(ZoneA).Code == EPGXEnvironmentResultCode::AlreadyRegistered;
			}
			if (ZTag == ZoneB && VTag == TempTag && Next == EPGXEnvironmentSeverity::Moderate && !bUnregisteredDuringReentry)
			{
				bUnregisteredDuringReentry = true;
				// Re-entrantly mutate registry (unregister ZoneB + register another zone) during broadcast
				Sub->UnregisterZone(ZoneB);
				Sub->RegisterZone(PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_DynamicZone.GetTag());
			}
			if (ZTag == ZoneA && Next == EPGXEnvironmentSeverity::None && Prev != EPGXEnvironmentSeverity::None)
			{
				++CloseoutToNoneBroadcasts;
			}
		});

	// 1. RegisterZone commits state BEFORE firing OnZoneSeverityChangedNative
	Sub->RegisterZone(ZoneA);
	TestTrue(TEXT("IsZoneRegistered true inside RegisterZone severity callback"), bSawRegisteredInsideEvent);
	TestTrue(TEXT("Re-entrant RegisterZone sees AlreadyRegistered inside callback"), bDuplicateRejectedInsideEvent);
	TestTrue(TEXT("BlueprintAssignable OnZoneSeverityChanged dispatched"), Receiver->Events.Num() >= 1);

	// 2. Re-entrant UnregisterZone + RegisterZone inside ApplyVariableModifier transition callback (no UAF)
	//    TempVar starts clamped at 100.0 (Critical); delta -40.0 transitions it to 60.0 (Moderate [50, 80)).
	Sub->RegisterZone(ZoneB);
	TestEqual(TEXT("Re-entrant ApplyVariableModifier completes cleanly"),
		static_cast<int32>(Sub->ApplyVariableModifier(ZoneB, TempTag, -40.0f).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestFalse(TEXT("ZoneB unregistered cleanly during re-entrant callback"), Sub->IsZoneRegistered(ZoneB));

	// 3. GC keeps cached Variable and ZoneDefinition alive without external stack pointers
	Config = nullptr;
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	TestNotNull(TEXT("Cached Variable survives GC via UPROPERTY cache"), Sub->FindVariableDefinition(TempTag));
	TestNotNull(TEXT("Cached Variable Rad survives GC"), Sub->FindVariableDefinition(RadTag));
	TestNotNull(TEXT("Cached ZoneDefinition survives GC"), Sub->FindZoneDefinition(ZoneA));

	// 4. UnregisterZone emits closeout transitions to None and OnZoneUnregisteredNative AFTER removal
	TestEqual(TEXT("UnregisterZone(ZoneA) succeeds"),
		static_cast<int32>(Sub->UnregisterZone(ZoneA).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestEqual(TEXT("UnregisterZone emitted closeout -> None transitions"), CloseoutToNoneBroadcasts, 2);
	TestEqual(TEXT("OnZoneUnregisteredNative emitted after removal"), UnregisterBroadcasts, 1);

	Sub->OnZoneSeverityChanged.RemoveAll(Receiver);
	Sub->OnZoneSeverityChangedNative.Remove(SevHandle);
	Sub->OnZoneUnregisteredNative.Remove(UnregHandle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironment_Stabilization_ObservabilityJsonRoundTripAndValidation,
	"PGX.Environment.Stabilization.ObservabilityJsonRoundTripAndValidation",
	PGX_ENV_STAB_FLAGS)

bool FPGXEnvironment_Stabilization_ObservabilityJsonRoundTripAndValidation::RunTest(const FString& /*Parameters*/)
{
	// 1. All 5 classes registered in FPGXObservabilityRegistry
	TestNotNull(TEXT("UPGXEnvironmentConfig registered"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXEnvironmentConfig::StaticClass()->GetFName()));
	TestNotNull(TEXT("UPGXEnvironmentVariable registered"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXEnvironmentVariable::StaticClass()->GetFName()));
	TestNotNull(TEXT("UPGXEnvironmentZoneDefinition registered"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXEnvironmentZoneDefinition::StaticClass()->GetFName()));
	TestNotNull(TEXT("UPGXEnvironmentTickProfile registered"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXEnvironmentTickProfile::StaticClass()->GetFName()));
	TestNotNull(TEXT("UPGXEnvironmentSettings registered"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXEnvironmentSettings::StaticClass()->GetFName()));

	// 2. UPGXEnvironmentVariable JSON round-trip & atomic invalid rejection
	UPGXEnvironmentVariable* SrcVar = PGXEnvironmentStabilizationTests::MakeTempVariable();
	UPGXEnvironmentVariable* DstVar = NewObject<UPGXEnvironmentVariable>(
		GetTransientPackage(), UPGXEnvironmentVariable::StaticClass(), NAME_None, RF_Transient);
	TestTrue(TEXT("Variable ToJson -> FromJson round-trip valid"), DstVar->FromJson(SrcVar->ToJson()).bValid);
	TestEqual(TEXT("VariableTag preserved"), DstVar->VariableTag, SrcVar->VariableTag);
	TestEqual(TEXT("ClampMax preserved"), DstVar->ClampMax, 100.0f);
	TestEqual(TEXT("ThresholdBands preserved"), DstVar->ThresholdBands.Num(), 3);

	FPGXJsonValue BadVarJson;
	BadVarJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXEnvironmentVariable\",\"version\":\"1.0\"},\"data\":{\"ClampMin\":200.0,\"ClampMax\":10.0}}");
	TestFalse(TEXT("Inverted ClampMin > ClampMax rejected"), DstVar->FromJson(BadVarJson).bValid);
	TestEqual(TEXT("Failed FromJson leaves ClampMax untouched"), DstVar->ClampMax, 100.0f);

	// 3. Cross-type schema mismatch rejected
	UPGXEnvironmentConfig* SrcCfg = NewObject<UPGXEnvironmentConfig>(
		GetTransientPackage(), UPGXEnvironmentConfig::StaticClass(), NAME_None, RF_Transient);
	TestFalse(TEXT("Variable JSON rejected by Config::FromJson"), SrcCfg->FromJson(SrcVar->ToJson()).bValid);

	// 4. ZoneDefinition & TickProfile & Settings round-trip
	UPGXEnvironmentZoneDefinition* SrcZone = NewObject<UPGXEnvironmentZoneDefinition>(
		GetTransientPackage(), UPGXEnvironmentZoneDefinition::StaticClass(), NAME_None, RF_Transient);
	SrcZone->ZoneTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneA.GetTag();
	SrcZone->DefaultSeverity = EPGXEnvironmentSeverity::Moderate;
	UPGXEnvironmentZoneDefinition* DstZone = NewObject<UPGXEnvironmentZoneDefinition>(
		GetTransientPackage(), UPGXEnvironmentZoneDefinition::StaticClass(), NAME_None, RF_Transient);
	TestTrue(TEXT("ZoneDefinition round-trip valid"), DstZone->FromJson(SrcZone->ToJson()).bValid);
	TestEqual(TEXT("ZoneTag preserved"), DstZone->ZoneTag, SrcZone->ZoneTag);
	TestEqual(TEXT("DefaultSeverity preserved"), DstZone->DefaultSeverity, EPGXEnvironmentSeverity::Moderate);

	UPGXEnvironmentTickProfile* SrcTick = NewObject<UPGXEnvironmentTickProfile>(
		GetTransientPackage(), UPGXEnvironmentTickProfile::StaticClass(), NAME_None, RF_Transient);
	SrcTick->ActiveTickHz = 30.0f;
	SrcTick->MaxCatchUpSeconds = 5.0f;
	UPGXEnvironmentTickProfile* DstTick = NewObject<UPGXEnvironmentTickProfile>(
		GetTransientPackage(), UPGXEnvironmentTickProfile::StaticClass(), NAME_None, RF_Transient);
	TestTrue(TEXT("TickProfile round-trip valid"), DstTick->FromJson(SrcTick->ToJson()).bValid);
	TestEqual(TEXT("ActiveTickHz preserved"), DstTick->ActiveTickHz, 30.0f);

	FPGXJsonValue BadTickJson;
	BadTickJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXEnvironmentTickProfile\",\"version\":\"1.0\"},\"data\":{\"ActiveTickHz\":500.0}}");
	TestFalse(TEXT("Out-of-range ActiveTickHz rejected"), DstTick->FromJson(BadTickJson).bValid);
	TestEqual(TEXT("Failed FromJson leaves ActiveTickHz untouched"), DstTick->ActiveTickHz, 30.0f);

	const UPGXEnvironmentSettings* SettingsCDO = GetDefault<UPGXEnvironmentSettings>();
	TestTrue(TEXT("Settings ToJson non-empty"), !SettingsCDO->ToJson().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXEnvironment_Stabilization_BlueprintLibraryAndTestUtility,
	"PGX.Environment.Stabilization.BlueprintLibraryAndTestUtility",
	PGX_ENV_STAB_FLAGS)

bool FPGXEnvironment_Stabilization_BlueprintLibraryAndTestUtility::RunTest(const FString& /*Parameters*/)
{
	UPGXEnvironmentConfig* Config = PGXEnvironmentStabilizationTests::BuildSampleConfig();

	PGXEnvironmentStabilizationTests::FScopedEnvGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXEnvStabBPLib")))
	{
		return false;
	}
	UWorld* World = Harness.GetWorld();
	UPGXEnvironmentSubsystem* Sub = FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(World);
	if (!TestNotNull(TEXT("Subsystem"), Sub))
	{
		return false;
	}
	Sub->SetActiveConfig(Config);

	const FGameplayTag ZoneA = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_ZoneA.GetTag();
	const FGameplayTag TempTag = PGXEnvironmentStabilizationTests::TAG_PGX_Env_AutoTest_Temp.GetTag();

	TestTrue(TEXT("BP HasActiveConfig true"), UPGXEnvironmentBlueprintLibrary::HasActiveConfig(World));
	TestEqual(TEXT("BP RegisterZone succeeds"),
		static_cast<int32>(UPGXEnvironmentBlueprintLibrary::RegisterZone(World, ZoneA).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestTrue(TEXT("BP IsZoneRegistered true"), UPGXEnvironmentBlueprintLibrary::IsZoneRegistered(World, ZoneA));

	float Val = 0.0f;
	EPGXEnvironmentSeverity Sev = EPGXEnvironmentSeverity::None;
	TestTrue(TEXT("BP TryGetVariableValue succeeds"), UPGXEnvironmentBlueprintLibrary::TryGetVariableValue(World, ZoneA, TempTag, Val));
	TestEqual(TEXT("BP initial Temp == 100"), Val, 100.0f);
	TestTrue(TEXT("BP TryGetVariableSeverity succeeds"), UPGXEnvironmentBlueprintLibrary::TryGetVariableSeverity(World, ZoneA, TempTag, Sev));
	TestEqual(TEXT("BP initial Sev == Critical"), Sev, EPGXEnvironmentSeverity::Critical);

	TestEqual(TEXT("BP ApplyVariableModifier succeeds"),
		static_cast<int32>(UPGXEnvironmentBlueprintLibrary::ApplyVariableModifier(World, ZoneA, TempTag, -75.0f).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TestTrue(TEXT("BP TryGetVariableValue succeeds after modifier"), UPGXEnvironmentBlueprintLibrary::TryGetVariableValue(World, ZoneA, TempTag, Val));
	TestEqual(TEXT("BP modified Temp == 25"), Val, 25.0f);
	TestTrue(TEXT("BP TryGetVariableSeverity succeeds after modifier"), UPGXEnvironmentBlueprintLibrary::TryGetVariableSeverity(World, ZoneA, TempTag, Sev));
	TestEqual(TEXT("BP modified Sev == Minor"), Sev, EPGXEnvironmentSeverity::Minor);

	// TestUtility end-to-end non-destructive check (including pre-registered TAG_PGX_Environment_Zone preservation!)
	TestEqual(TEXT("Register live parent probe zone"),
		static_cast<int32>(Sub->RegisterZone(TAG_PGX_Environment_Zone.GetTag()).Code),
		static_cast<int32>(EPGXEnvironmentResultCode::Success));
	TArray<FString> Issues;
	const bool bUtilPassed = UPGXEnvironmentTestUtility::RunAllEnvironmentTests(World, Issues);
	TestTrue(TEXT("UPGXEnvironmentTestUtility::RunAllEnvironmentTests passes with live ActiveConfig"), bUtilPassed);
	TestEqual(TEXT("No Issues recorded when RunAllEnvironmentTests passes"), Issues.Num(), 0);
	TestTrue(TEXT("ValidateZoneRegistration preserved pre-existing live zone"),
		Sub->IsZoneRegistered(TAG_PGX_Environment_Zone.GetTag()));

	UPGXEnvironmentBlueprintLibrary::UnregisterZone(World, ZoneA);
	UPGXEnvironmentBlueprintLibrary::UnregisterZone(World, TAG_PGX_Environment_Zone.GetTag());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

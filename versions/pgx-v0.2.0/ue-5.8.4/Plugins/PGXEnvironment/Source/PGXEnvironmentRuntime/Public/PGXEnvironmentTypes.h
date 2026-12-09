// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "PGXEnvironmentTypes.generated.h"

// ============================================================================
// EN: Enumerations
// ES: Enumeraciones
// ============================================================================

/**
 * EN: Typed result codes for PGXEnvironment public API. Every error path
 *     returns a typed code and reason string mirrored to log.
 * ES: Codigos de resultado tipados para la API publica de PGXEnvironment.
 *     Cada path de error retorna codigo tipado y descripcion enviada a log.
 */
UENUM(BlueprintType)
enum class EPGXEnvironmentResultCode : uint8
{
	Success,                 // EN: Operation completed successfully
	NotFound,                // EN: Requested zone / variable / band not registered
	InvalidConfig,           // EN: Config DA / DataAsset rejected by validation
	AlreadyRegistered,       // EN: Zone tag already in registry
	OutOfBounds,             // EN: Modifier delta or value outside authored ClampMin/Max range
	Unsupported,             // EN: Feature is declared but not yet implemented (placeholder)
	Failed                   // EN: Generic failure (fallback when no more specific code applies)
};

/**
 * EN: Authored severity bands for environmental thresholds. Severity.None
 *     means "outside any authored band" (neutral). Higher levels indicate
 *     escalating environmental hazard intensity.
 * ES: Bandas de severidad authoring para umbrales ambientales. Severity.None
 *     significa "fuera de cualquier banda authoring" (neutral). Niveles mas
 *     altos indican intensidad escalante de peligro ambiental.
 */
UENUM(BlueprintType)
enum class EPGXEnvironmentSeverity : uint8
{
	None,
	Minor,
	Moderate,
	Severe,
	Critical
};

/**
 * EN: Variable kind — drives interpretation of stored value and threshold
 *     comparison rules (e.g. Continuous vs Discrete band semantics).
 *     Runtime supports Continuous; Discrete and Boolean are reserved values
 *     retained to keep the enum stable.
 * ES: Tipo de variable — guia interpretacion del valor almacenado y reglas
 *     de comparacion de umbral (ej. semantica de banda Continuous vs Discrete).
 *     Runtime soporta Continuous; Discrete y Boolean son valores reservados
 *     para mantener el enum estable.
 */
UENUM(BlueprintType)
enum class EPGXEnvironmentVariableKind : uint8
{
	Continuous,
	Discrete,
	Boolean
};

// ============================================================================
// EN: Structs
// ES: Structs
// ============================================================================

/**
 * EN: Stable identity for an environmental variable using tag-driven keying so
 *     project content can extend the variable taxonomy without source changes.
 * ES: Identidad estable para una variable ambiental con clave por tag para
 *     extender la taxonomia sin modificar codigo fuente.
 */
USTRUCT(BlueprintType)
struct PGXENVIRONMENTRUNTIME_API FPGXEnvironmentVariableKey
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment",
		meta = (Categories = "PGX.Environment.Variable"))
	FGameplayTag VariableTag;
};

/**
 * EN: Authored threshold band for a variable using inclusive lower and exclusive
 *     upper bounds (or inclusive at ClampMax when matching the upper limit).
 * ES: Banda de umbral para una variable con limite inferior inclusivo y
 *     superior exclusivo (o inclusivo en ClampMax al coincidir con el limite superior).
 */
USTRUCT(BlueprintType)
struct PGXENVIRONMENTRUNTIME_API FPGXEnvironmentThresholdBand
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|Threshold")
	EPGXEnvironmentSeverity Severity = EPGXEnvironmentSeverity::None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|Threshold")
	float LowerBoundInclusive = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|Threshold")
	float UpperBoundExclusive = 0.0f;
};

/**
 * EN: Standard return shape for PGXEnvironment public mutations pairing a typed
 *     code with a human-readable description.
 * ES: Estructura de retorno estandar para mutaciones publicas de PGXEnvironment.
 */
USTRUCT(BlueprintType)
struct PGXENVIRONMENTRUNTIME_API FPGXEnvironmentResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Environment")
	EPGXEnvironmentResultCode Code = EPGXEnvironmentResultCode::Failed;

	UPROPERTY(BlueprintReadOnly, Category = "PGX|Environment")
	FString Description;

	static FPGXEnvironmentResult MakeSuccess(const FString& InDescription = FString())
	{
		FPGXEnvironmentResult R;
		R.Code = EPGXEnvironmentResultCode::Success;
		R.Description = InDescription;
		return R;
	}

	static FPGXEnvironmentResult MakeFail(EPGXEnvironmentResultCode InCode, const FString& InDescription)
	{
		FPGXEnvironmentResult R;
		R.Code = InCode;
		R.Description = InDescription;
		return R;
	}
};

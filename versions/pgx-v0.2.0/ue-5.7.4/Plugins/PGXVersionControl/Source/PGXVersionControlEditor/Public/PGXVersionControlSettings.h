// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Observability/PGXObservable.h"
#include "PGXVersionControlTypes.h"
#include "PGXVersionControlSettings.generated.h"

/**
 * EN: Per-user settings for PGX Version Control overlay.
 *     Configurable via Project Settings > PGX > Version Control.
 *     Stored in EditorPerProjectUserSettings (not committed to source control).
 *
 * ES: Configuracion por usuario para el overlay PGX Version Control.
 *     Configurable via Project Settings > PGX > Version Control.
 *     Almacenado en EditorPerProjectUserSettings (no se commitea).
 */
UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "PGX Version Control"))
class PGXVERSIONCONTROLEDITOR_API UPGXVersionControlSettings : public UDeveloperSettings, public IPGXObservable
{
	GENERATED_BODY()

public:
	UPGXVersionControlSettings();

	// EN: UDeveloperSettings interface / ES: Interfaz UDeveloperSettings
	FName GetCategoryName() const override { return FName(TEXT("PGX")); }
	FName GetSectionName() const override { return FName(TEXT("VersionControl")); }
	FText GetSectionText() const override;
	FText GetSectionDescription() const override;

	//~ Begin IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;
	//~ End IPGXObservable

	// ─── Workflow ───

	/** EN: Auto-detect PGX systems from changed file paths and prefix commits [Operational]
	 *  ES: Auto-detectar sistemas PGX de rutas de archivos cambiados y prefijar commits [Operational] */
	UPROPERTY(config, EditAnywhere, Category = "Workflow",
		meta = (DisplayName = "Enable Auto-Tagging"))
	bool bEnableAutoTagging = true;

	/** EN: Commit message template. Supports {PREFIX}, {NAME}, {DESC} [Operational]
	 *  ES: Template de mensaje de commit. Soporta {PREFIX}, {NAME}, {DESC} [Operational] */
	UPROPERTY(config, EditAnywhere, Category = "Workflow",
		meta = (DisplayName = "Commit Message Template", MultiLine = true))
	FString CommitMessageTemplate = TEXT("{PREFIX} {NAME}\n\n{DESC}");

	/** EN: Optional custom path-fragment to tag overrides appended to dynamic plugin discovery
	 *  ES: Mapeos opcionales de fragmento de ruta a tag agregados al descubrimiento dinamico */
	UPROPERTY(config, EditAnywhere, Category = "Workflow",
		meta = (DisplayName = "Additional System Tag Mappings"))
	TMap<FString, FString> AdditionalSystemTagMappings;

	// ─── Validation ───

	/** EN: Run PGX validation rules before commit [Operational]
	 *  ES: Ejecutar reglas de validacion PGX antes del commit [Operational] */
	UPROPERTY(config, EditAnywhere, Category = "Validation",
		meta = (DisplayName = "Enable Pre-Submit Validation"))
	bool bEnablePreSubmitValidation = true;

	/** EN: Check #include directives against declared Build.cs module dependencies [Heuristic]
	 *  ES: Verificar directivas #include contra dependencias declaradas en Build.cs [Heuristic] */
	UPROPERTY(config, EditAnywhere, Category = "Validation",
		meta = (DisplayName = "Validate Build.cs Dependencies",
		EditCondition = "bEnablePreSubmitValidation"))
	bool bValidateBuildCsDeps = true;

	/** EN: Same-file scan checking AddUObject/AddRaw/AddDynamic against Remove/Unbind [Heuristic]
	 *  ES: Scan mismo archivo verificando AddUObject/AddRaw/AddDynamic sin Remove/Unbind [Heuristic] */
	UPROPERTY(config, EditAnywhere, Category = "Validation",
		meta = (DisplayName = "Validate Delegate Symmetry",
		EditCondition = "bEnablePreSubmitValidation"))
	bool bValidateDelegateSymmetry = true;

	/** EN: Check for LogTemp usage in PGX modules [Operational]
	 *  ES: Verificar uso de LogTemp en modulos PGX [Operational] */
	UPROPERTY(config, EditAnywhere, Category = "Validation",
		meta = (DisplayName = "Validate Log Categories",
		EditCondition = "bEnablePreSubmitValidation"))
	bool bValidateLogCategories = true;

	/** EN: Check UCLASS/USTRUCT naming conventions in PGX headers [Heuristic]
	 *  ES: Verificar convenciones de nombres UCLASS/USTRUCT en headers PGX [Heuristic] */
	UPROPERTY(config, EditAnywhere, Category = "Validation",
		meta = (DisplayName = "Validate Naming Conventions",
		EditCondition = "bEnablePreSubmitValidation"))
	bool bValidateNamingConventions = true;

	/** EN: Check object pointer members for UPROPERTY() annotations [Heuristic]
	 *  ES: Verificar miembros puntero a objeto para anotaciones UPROPERTY() [Heuristic] */
	UPROPERTY(config, EditAnywhere, Category = "Validation",
		meta = (DisplayName = "Validate UPROPERTY Pointer Annotations",
		EditCondition = "bEnablePreSubmitValidation"))
	bool bValidateUPropertyAnnotation = true;

	/** EN: How validation results affect the commit workflow
	 *  ES: Como los resultados de validacion afectan el workflow de commit */
	UPROPERTY(config, EditAnywhere, Category = "Validation",
		meta = (DisplayName = "Validation Mode"))
	EPGXValidationMode ValidationMode = EPGXValidationMode::WarningOnly;
};

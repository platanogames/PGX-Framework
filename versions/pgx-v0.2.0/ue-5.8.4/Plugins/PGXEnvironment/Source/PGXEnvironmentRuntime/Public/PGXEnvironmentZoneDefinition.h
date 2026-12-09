// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/PGXObjectDataAsset.h"
#include "GameplayTagContainer.h"
#include "Observability/PGXObservable.h"
#include "PGXEnvironmentTypes.h"
#include "PGXEnvironmentZoneDefinition.generated.h"

class UPGXEnvironmentVariable;

/**
 * EN: Authored seed value for one variable inside a zone definition. Applied and
 *     clamped against the variable's ClampMin / ClampMax when the zone registers.
 * ES: Valor inicial configurado para una variable dentro de una definicion de zona.
 */
USTRUCT(BlueprintType)
struct PGXENVIRONMENTRUNTIME_API FPGXEnvironmentVariableSeed
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|ZoneSeed")
	TSoftObjectPtr<UPGXEnvironmentVariable> Variable;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|ZoneSeed")
	float InitialValueOverride = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|ZoneSeed")
	bool bUseInitialValueOverride = false;
};

/**
 * EN: Object DA defining one zone's authoring profile: identity tag, initial variable
 *     seeds applied at registration time, and default severity baseline.
 * ES: Object DA que define el perfil de una zona: tag de identidad, seeds iniciales
 *     de variables aplicados al registro y severidad base inicial.
 */
UCLASS(BlueprintType)
class PGXENVIRONMENTRUNTIME_API UPGXEnvironmentZoneDefinition : public UPGXObjectDataAsset, public IPGXObservable
{
	GENERATED_BODY()

public:
	//~ Begin IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;
	//~ End IPGXObservable

	/** EN: Stable identity tag for this zone definition. / ES: Tag de identidad estable para esta definicion de zona. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|Zone",
		meta = (Categories = "PGX.Environment.Zone"))
	FGameplayTag ZoneTag;

	/** EN: Authoring seeds applied at zone registration. / ES: Seeds authoring aplicados al registro de zona. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|Zone")
	TArray<FPGXEnvironmentVariableSeed> VariableSeeds;

	/** EN: Default severity before any threshold transition fires. / ES: Severidad default antes de que dispare cualquier transicion de umbral. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PGX|Environment|Zone")
	EPGXEnvironmentSeverity DefaultSeverity = EPGXEnvironmentSeverity::None;

	// EN: A free-form authoring description (FText Description) is inherited
	//     from UPGXObjectDataAsset (PGXCoreRuntime/Public/Data/PGXObjectDataAsset.h:34),
	//     which already declares it as EditDefaultsOnly + BlueprintReadOnly +
	//     Category = "PGX|ObjectData" + meta=(MultiLine = true). UHT rejects
	//     shadowing parent UPROPERTY members (`shadowing is not allowed`),
	//     so this baseline does NOT redeclare it locally — Zone authors edit
	//     the inherited Description field. runtime-safety
	//     (known engine constraint).
	// ES: Una descripcion authoring libre (FText Description) se hereda de
	//     UPGXObjectDataAsset (PGXCoreRuntime/Public/Data/PGXObjectDataAsset.h:34),
	//     que ya la declara como EditDefaultsOnly + BlueprintReadOnly +
	//     Category = "PGX|ObjectData" + meta=(MultiLine = true). UHT rechaza
	//     shadowing de miembros UPROPERTY del padre (`shadowing is not
	//     allowed`), asi que este baseline NO la re-declara localmente —
	//     los autores de Zone editan el campo Description heredado. runtime-safety
	//     (known engine constraint).
};

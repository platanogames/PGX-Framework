// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Base/PGXSettings.h"
#include "Observability/PGXObservable.h"
#include "PGXEnvironmentSettings.generated.h"

class UPGXEnvironmentConfig;

/**
 * EN: Project Settings for the PGX Environment system (Project Settings > PGX > Environment).
 *     ActiveConfig is loaded explicitly once during subsystem initialization; no AssetRegistry
 *     fallback is performed when unset or unloadable.
 * ES: Project Settings para PGX Environment. ActiveConfig se carga explicitamente en
 *     Initialize sin escaneo de AssetRegistry.
 */
UCLASS(config = PGX, defaultconfig, meta = (DisplayName = "PGX Environment System"))
class PGXENVIRONMENTRUNTIME_API UPGXEnvironmentSettings : public UPGXSettings, public IPGXObservable
{
	GENERATED_BODY()

public:
	//~ Begin IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;
	//~ End IPGXObservable

	FName GetSectionName() const override { return TEXT("Environment"); }

	/** Active environment configuration. No Asset Registry fallback is performed. */
	UPROPERTY(config, EditAnywhere, Category = "Environment",
		meta = (DisplayName = "Active Config"))
	TSoftObjectPtr<UPGXEnvironmentConfig> ActiveConfig;

	/**
	 * EN: Enable verbose logging for config resolution, zone lifecycle, and threshold transitions.
	 * ES: Habilitar logging verboso para resolucion de config, zonas y transiciones de umbral.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Environment|Diagnostics",
		meta = (DisplayName = "Verbose Environment Debug"))
	bool bVerboseEnvironmentDebug = false;
};

// Copyright PGX Framework. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PGXAbilitySettings.generated.h"

class UPGXAbilityConfig;

/**
 * EN: Project Settings for the PGX Ability system.
 *     ActiveConfig is loaded explicitly during UPGXAbilitySubsystem::Initialize via LoadSynchronous.
 *     If unset or unloadable, the subsystem uses default UPGXAbilityConfig policies cleanly.
 *     Accessible in Editor: Project Settings > PGX > Ability.
 * ES: Project Settings para el sistema PGX Ability. ActiveConfig se carga explicitamente en Initialize.
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "PGX Ability System"))
class PGXABILITYRUNTIME_API UPGXAbilitySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/**
	 * EN: The active Ability config DA. Consumed by UPGXAbilitySubsystem::Initialize via LoadSynchronous.
	 *     If unset, the subsystem operates using default UPGXAbilityConfig policy values without AssetRegistry scan.
	 * ES: El DA de config Ability activo. Si esta vacio, el subsistema opera con valores default sin escanear AssetRegistry.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Config", meta = (DisplayName = "Active Config"))
	TSoftObjectPtr<UPGXAbilityConfig> ActiveConfig;

	/** EN: Enable verbose logging for config resolution. / ES: Habilitar logging verboso para resolucion de config. */
	UPROPERTY(config, EditAnywhere, Category = "Discovery|Debug", meta = (DisplayName = "Verbose Config Resolution"))
	bool bVerboseConfigResolution = false;

	virtual FName GetCategoryName() const override { return TEXT("PGX"); }
};

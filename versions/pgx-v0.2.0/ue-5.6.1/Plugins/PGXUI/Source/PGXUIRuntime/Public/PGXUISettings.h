// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PGXUISettings.generated.h"

class UPGXUIConfig;

/**
 * EN: Discovery strategy for the active UI Config DA.
 *     Runtime config selection is explicit through ActiveConfig; this legacy mode is retained for compatibility.
 * ES: Estrategia de descubrimiento del Config DA activo de UI.
 */
UENUM(BlueprintType)
enum class EPGXUIDiscoveryMode : uint8
{
	/** EN: Scan AssetRegistry for UPGXUIConfig DAs (legacy setting). */
	AssetRegistryScan UMETA(DisplayName = "Asset Registry Scan"),

	/** EN: Manual mode retained for configuration compatibility. */
	Manual            UMETA(DisplayName = "Manual (Reserved)")
};

/**
 * EN: Project Settings for the PGX UI system.
 *     UPGXUISubsystem resolves ActiveConfig during Initialize and falls back to safe transient defaults
 *     if unset or unloadable.
 *
 * ES: Project Settings del sistema PGXUI. UPGXUISubsystem resuelve ActiveConfig en Initialize y usa
 *     defaults transitorios seguros si no esta asignado o falla la carga.
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "PGX UI System"))
class PGXUIRUNTIME_API UPGXUISettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** EN: Canonical UI config asset resolved by UPGXUISubsystem during Initialize. */
	UPROPERTY(config, EditAnywhere, Category = "Config",
		meta = (DisplayName = "Active Config", ToolTip = "UI config loaded during subsystem initialization; unset or invalid references use safe defaults."))
	TSoftObjectPtr<UPGXUIConfig> ActiveConfig;

	/** EN: Legacy discovery setting retained for config compatibility; runtime resolves ActiveConfig explicitly. */
	UPROPERTY(config, EditAnywhere, Category = "Discovery",
		meta = (ToolTip = "Legacy compatibility setting. Runtime config resolution is explicit through Active Config."))
	EPGXUIDiscoveryMode DiscoveryMode = EPGXUIDiscoveryMode::AssetRegistryScan;

	/** EN: Enable verbose logging for config resolution diagnostics. */
	UPROPERTY(config, EditAnywhere, Category = "Discovery|Debug",
		meta = (DisplayName = "Verbose Config Resolution"))
	bool bVerboseConfigResolution = false;

	virtual FName GetCategoryName() const override { return TEXT("PGX"); }
};

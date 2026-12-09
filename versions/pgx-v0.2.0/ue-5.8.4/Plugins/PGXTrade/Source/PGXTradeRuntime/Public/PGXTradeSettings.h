// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Observability/PGXObservable.h"
#include "PGXTradeSettings.generated.h"

class UPGXTradeConfig;

/** EN: Project Settings surface for PGXTrade baseline policy. */
UCLASS(Config = Game, DefaultConfig, DisplayName = "PGX Trade")
class PGXTRADERUNTIME_API UPGXTradeSettings : public UDeveloperSettings, public IPGXObservable
{
	GENERATED_BODY()

public:
	UPGXTradeSettings();

	UPROPERTY(EditAnywhere, Config, Category = "PGX|Trade")
	TSoftObjectPtr<UPGXTradeConfig> ActiveConfig;

	UPROPERTY(EditAnywhere, Config, Category = "PGX|Trade")
	bool bVerboseLogging = false;

	//~ Begin IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;
	//~ End IPGXObservable
};

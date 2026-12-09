// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXHUDStateSync.generated.h"

/**
 * EN: Reserved view-model synchronization anchor retained for asset compatibility.
 *     Runtime view snapshots flow through UPGXUISubsystem::PublishViewSnapshot.
 *
 * ES: Ancla reservada de sincronizacion de vista conservada por compatibilidad de assets.
 *     Los snapshots en runtime fluyen via UPGXUISubsystem::PublishViewSnapshot.
 */
UCLASS()
class PGXUIRUNTIME_API UPGXHUDStateSync : public UObject
{
	GENERATED_BODY()
};

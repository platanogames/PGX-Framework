// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PGXHUDBase.generated.h"

/**
 * EN: Legacy AHUD base retained for backward asset compatibility.
 *     New projects should use APGXCoreHUD from PGXCoreRuntime directly.
 *
 * ES: Clase HUD base heredada conservada por compatibilidad de assets.
 *     Los proyectos nuevos deben usar APGXCoreHUD de PGXCoreRuntime directamente.
 */
UCLASS()
class PGXUIRUNTIME_API APGXHUDBase : public AHUD
{
	GENERATED_BODY()

public:
	APGXHUDBase();
};

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PGXUITestScene.generated.h"

/**
 * EN: Scene marker actor retained for test scene asset compatibility.
 *     Automated UI runtime tests execute through UPGXUITestUtility and Automation specs.
 *
 * ES: Actor marcador de escena conservado por compatibilidad.
 *     Las pruebas automatizadas de UI se ejecutan via UPGXUITestUtility y specs Automation.
 */
UCLASS()
class PGXUIRUNTIME_API APGXUITestScene : public AActor
{
	GENERATED_BODY()

public:
	APGXUITestScene();
};

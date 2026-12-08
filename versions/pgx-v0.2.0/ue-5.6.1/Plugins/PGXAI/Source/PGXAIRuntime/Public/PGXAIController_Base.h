// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Interfaces/PGXPoolable.h"
#include "PGXAIController_Base.generated.h"

class AActor;
class APawn;

/**
 * EN: Base AI controller with integrated perception, blackboard, pooling cleanup, and debug support.
 * ES: Controller AI base con percepcion integrada, blackboard, limpieza de pool y soporte de depuracion.
 */
UCLASS(Abstract, Blueprintable)
class PGXAIRUNTIME_API APGXAIController_Base : public AAIController, public IPGXPoolable
{
	GENERATED_BODY()

public:
	APGXAIController_Base();

	//~ Begin AActor Interface
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~ End AActor Interface

	//~ Begin AController Interface
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	//~ End AController Interface

	//~ Begin IPGXPoolable Interface
	virtual void ActivateFromPool() override;
	virtual void DeactivateToPool() override;
	virtual void ResetForPool() override;
	//~ End IPGXPoolable Interface

private:
	UFUNCTION()
	void OnTrackedPawnDestroyed(AActor* DestroyedActor);

	void UnbindTrackedPawn();
	void StopActiveAIAndUnregister(const TCHAR* Reason);

	TWeakObjectPtr<APawn> TrackedPawn;
};

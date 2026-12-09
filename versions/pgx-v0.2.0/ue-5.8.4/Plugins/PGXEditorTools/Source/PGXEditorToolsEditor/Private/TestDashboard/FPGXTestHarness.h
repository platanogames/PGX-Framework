// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/WeakObjectPtr.h"

class UWorld;
class UPGXGameModeConstruction;
class UPGXPlayerControllerConstruction;

/**
 * EN: Test harness for injecting transient test data into subsystems.
 *     Creates minimal valid DAs, injects them into 6 subsystem caches
 *     (Audio, PSO, Save, Construction, Message, EventHandler),
 *     and cleans up on teardown without mutating persistent CDOs.
 *     All objects use RF_Transient + GetTransientPackage().
 *     Philosophy: creates a COMPLETE simulated environment — does not validate user config.
 * ES: Harness de test para inyectar datos transient en subsistemas.
 *     Crea DAs validos minimos, los inyecta en 6 caches de subsistemas
 *     (Audio, PSO, Save, Construction, Message, EventHandler),
 *     y limpia en teardown sin mutar CDOs persistentes.
 */
class FPGXTestHarness
{
public:
	/** EN: Create transient test data and inject into all 6 subsystem caches / ES: Crear datos transient e inyectar en los 6 caches */
	void Setup(UWorld* PIEWorld);

	/** EN: Create transient test data for a single system / ES: Crear datos transient para un solo sistema */
	void SetupSystem(UWorld* PIEWorld, const FString& SystemName);

	/** EN: Remove all injected data from subsystem caches and release strong refs / ES: Remover datos inyectados y liberar strong refs */
	void Teardown();

	/** EN: Remove injected data for a single system / ES: Remover datos inyectados de un solo sistema */
	void TeardownSystem(UWorld* PIEWorld, const FString& SystemName);

	/** EN: Whether harness data is currently injected / ES: Si los datos del harness estan actualmente inyectados */
	bool IsActive() const { return bIsActive || ActiveSystems.Num() > 0; }

private:
	void SetupAudio(UWorld* World);
	void SetupPSO(UWorld* World);
	void SetupSave(UWorld* World);
	void SetupConstruction(UWorld* World);
	void SetupMessage(UWorld* World);
	void SetupEventHandler(UWorld* World);

	void TeardownAudio(UWorld* World);
	void TeardownPSO(UWorld* World);
	void TeardownSave(UWorld* World);
	void TeardownConstruction(UWorld* World);
	void TeardownMessage(UWorld* World);
	void TeardownEventHandler(UWorld* World);

	/** EN: Strong refs to keep transient objects alive during test / ES: Refs fuertes para mantener objetos transient vivos durante test */
	TArray<TStrongObjectPtr<UObject>> CreatedObjects;

	/** EN: Saved per-world Construction overrides — restored on teardown (never touches CDO) */
	struct FSavedWorldOverrides
	{
		TWeakObjectPtr<UPGXGameModeConstruction> PrevGameMode;
		TWeakObjectPtr<UPGXPlayerControllerConstruction> PrevPlayerController;
		bool bSaved = false;
	};
	FSavedWorldOverrides SavedOverrides;

	TWeakObjectPtr<UWorld> BoundWorld;
	TSet<FString> ActiveSystems;
	bool bIsActive = false;
};

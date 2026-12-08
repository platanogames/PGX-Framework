// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"

class FPGXScaffoldTemplateRegistry;

/**
 * EN: Registers the 4 built-in scaffold templates into the registry.
 *     Called once during module startup.
 *
 * ES: Registra los 4 templates de scaffold built-in en el registro.
 *     Se llama una vez durante el startup del modulo.
 */
class PGXSCAFFOLDEDITOR_API FPGXBuiltInTemplates
{
public:
	static void RegisterAll(FPGXScaffoldTemplateRegistry& Registry);

	/**
	 * EN: Map a PGX system display/folder token (e.g. "Save", "Audio", "GameFlow") to its
	 *     canonical config UClass path, defaulting to /Script/PGXCoreRuntime.PGXConfigDataAsset.
	 * ES: Mapea un nombre de sistema PGX a su UClass de configuracion canonica.
	 */
	static FName ResolveSystemConfigClass(const FString& SystemName);

	/**
	 * EN: Resolve dynamic item class override (for built-in System Data Setup template).
	 * ES: Resuelve el override dinamico de clase para el template integrado de datos de sistema.
	 */
	static bool ResolveTemplateItemAssetClass(
		FName TemplateId,
		FName ItemId,
		const TMap<FString, FString>& Variables,
		FName& InOutAssetClassName);

private:
	static void RegisterGameQuickstart(FPGXScaffoldTemplateRegistry& Registry);
	static void RegisterSystemDataSetup(FPGXScaffoldTemplateRegistry& Registry);
	static void RegisterBlueprintArchitecture(FPGXScaffoldTemplateRegistry& Registry);
	static void RegisterContentPack(FPGXScaffoldTemplateRegistry& Registry);
};

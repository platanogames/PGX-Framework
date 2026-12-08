// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"

/**
 * [ES] Validador editor-only que parsea Build.cs (sin comentarios) y .uplugin (JSON real)
 *      para verificar que todo modulo usado tiene su plugin declarado y habilitado, y
 *      opcionalmente detectar plugins habilitados sobrantes en .uplugin.
 * [EN] Editor-only validator parsing Build.cs (comments stripped) and .uplugin (JSON)
 *      to ensure used modules have declared+enabled plugin entries and optionally flag
 *      extraneous enabled plugin dependencies.
 */
struct PGXSIMHARNESSEDITOR_API FPGXPluginDescriptorDependencyValidator
{
	struct FDependencyCheck
	{
		FString PluginName;
		FString ModuleName;
	};

	static bool ValidateBuildModulesDeclaredInDescriptor(
		const FString& BuildCsPath,
		const FString& UPluginPath,
		const TArray<FDependencyCheck>& Checks,
		TArray<FString>& OutIssues,
		bool bCheckExtraneousEnabledPlugins = false);
};

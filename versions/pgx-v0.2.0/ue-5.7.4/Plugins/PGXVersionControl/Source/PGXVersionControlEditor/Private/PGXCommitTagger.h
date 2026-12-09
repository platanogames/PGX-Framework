// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"

/**
 * EN: Detects PGX systems dynamically from active plugins/settings and generates commit prefixes/templates.
 *
 * ES: Detecta sistemas PGX dinamicamente desde plugins activos/settings y genera prefijos/templates de commit.
 */
class FPGXCommitTagger
{
public:
	FPGXCommitTagger();

	/** EN: Refresh dynamic plugin tag map from IPluginManager / ES: Refrescar mapa dinamico desde IPluginManager */
	void RefreshSystemMap();

	/** EN: Detect PGX systems touched by the given file paths / ES: Detectar sistemas PGX tocados por las rutas */
	TArray<FString> DetectSystems(const TArray<FString>& InFilePaths) const;

	/** EN: Build commit prefix from tags (e.g. "[Audio][Save]") / ES: Construir prefijo de commit de tags */
	FString BuildCommitPrefix(const TArray<FString>& InTags) const;

	/** EN: Generate full commit template using settings template format / ES: Generar template completo de commit */
	FString GetCommitTemplate(const FString& InChangelistName, const TArray<FString>& InTags, const FString& InDescription = FString()) const;

private:
	/** EN: Directory fragment -> system display name / ES: Fragmento de directorio -> nombre de sistema */
	TMap<FString, FString> SystemMap;

	void InitializeSystemMap();
};

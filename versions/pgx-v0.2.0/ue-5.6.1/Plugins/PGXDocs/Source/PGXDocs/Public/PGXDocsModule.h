// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "Modules/ModuleManager.h"
#include "PGXLogMacros.h"

// EN: Dedicated log category for PGXDocs (S7 compliance)
// ES: Categoria de log dedicada para PGXDocs (cumplimiento S7)
PGX_DECLARE_PLUGIN_LOG_API(PGXDOCS_API, Docs);

/**
 * EN: PGXDocs core editor support module. Provides data types, settings, registry,
 *     search index, validator, and link resolver for in-editor documentation.
 *
 * ES: Modulo de soporte editor de PGXDocs. Proporciona tipos de datos, settings,
 *     registry, indice de busqueda, validador y resolutor de links en editor.
 */
class FPGXDocsModule : public IModuleInterface
{
public:
	void StartupModule() override;
	void ShutdownModule() override;
};

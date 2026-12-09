// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"

class FDocRegistry;
struct FPGXDocsConfigSnapshot;

/**
 * EN: Resolves [[Type:Value]] crossref links in documentation.
 *     Types: Doc (navigate), Class (open C++ source), BP (open Blueprint asset).
 *     When no type prefix, tries Doc first, then Class.
 *
 * ES: Resuelve links crossref [[Tipo:Valor]] en documentacion.
 *     Tipos: Doc (navegar), Class (abrir fuente C++), BP (abrir asset Blueprint).
 *     Sin prefijo de tipo, intenta Doc primero, luego Class.
 */
class PGXDOCS_API FDocLinkResolver
{
public:
	// EN: Result of resolving a link / ES: Resultado de resolver un link
	enum class ELinkType : uint8
	{
		Doc,        // EN: Navigate to another doc / ES: Navegar a otro doc
		Class,      // EN: Open C++ class in IDE / ES: Abrir clase C++ en IDE
		Blueprint,  // EN: Open Blueprint asset / ES: Abrir asset Blueprint
		External,   // EN: External URL / ES: URL externa
		Unknown     // EN: Could not resolve / ES: No se pudo resolver
	};

	struct FResolvedLink
	{
		ELinkType Type = ELinkType::Unknown;
		FString Value;       // EN: DocId, ClassName, AssetPath, or URL / ES: DocId, NombreClase, AssetPath, o URL
		FString DisplayText; // EN: Text to show for the link / ES: Texto a mostrar para el link
	};

	/** EN: Validate whether an external URL uses an allowed http(s) scheme / ES: Validar si una URL externa usa esquema http(s) permitido */
	static bool IsSafeExternalUrl(const FString& Url);

	/** EN: Resolve a C++ UClass by name (supports U/A prefix stripping) / ES: Resolver una UClass C++ por nombre (soporta prefijo U/A) */
	static UClass* FindClassByDocName(const FString& ClassName);

	/**
	 * EN: Parse and resolve a [[...]] crossref string.
	 * ES: Parsear y resolver un string crossref [[...]].
	 */
	FResolvedLink Resolve(const FString& CrossRef, const FDocRegistry& Registry) const;

	/**
	 * EN: Convert all [[...]] patterns in HTML to clickable links (HTML-escaped).
	 * ES: Convertir todos los patrones [[...]] en HTML a links clickeables (con escape HTML).
	 */
	FString ProcessCrossRefsInHtml(const FString& Html, const FDocRegistry& Registry) const;

	/**
	 * EN: Execute a resolved link (navigate, open file, open BP, or launch safe URL)
	 *     enforcing the supplied policy snapshot.
	 * ES: Ejecutar un link resuelto aplicando la politica de configuracion dada.
	 */
	bool ExecuteLink(const FResolvedLink& Link, const FPGXDocsConfigSnapshot* Policy = nullptr) const;
};

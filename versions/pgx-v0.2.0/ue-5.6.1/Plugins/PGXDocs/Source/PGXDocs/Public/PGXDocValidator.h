// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXDocTypes.h"

class FDocRegistry;

/**
 * EN: Validates documentation cross-references, images, and structural integrity.
 *     Produces a validation report with errors and warnings.
 *
 * ES: Valida referencias cruzadas, imagenes e integridad estructural de la documentacion.
 *     Produce un reporte de validacion con errores y warnings.
 */
class PGXDOCS_API FDocValidator
{
public:
	/**
	 * EN: Validate all documents in the registry.
	 * ES: Validar todos los documentos en el registry.
	 */
	FDocValidationReport ValidateAll(const FDocRegistry& Registry, bool bSandboxImagePaths = true) const;

	/**
	 * EN: Validate a single document.
	 * ES: Validar un solo documento.
	 */
	TArray<FDocValidationEntry> ValidateDocument(
		const FString& DocId,
		const FString& Content,
		const FDocRegistry& Registry,
		bool bSandboxImagePaths = true) const;

private:
	// EN: Remove fenced code blocks and inline code spans before scanning markdown syntax
	// ES: Remover bloques e inline code antes de escanear sintaxis markdown
	static FString StripCodeForValidation(const FString& Content);

	// EN: Check [[...]] crossref links resolve / ES: Verificar que links crossref [[...]] resuelven
	TArray<FDocValidationEntry> ValidateCrossRefs(const FString& DocId, const FString& Content, const FDocRegistry& Registry) const;

	// EN: Check image paths exist and respect sandbox boundaries / ES: Verificar que rutas de imagenes existen y respetan sandbox
	TArray<FDocValidationEntry> ValidateImages(const FString& DocId, const FString& Content, const FString& DocPath, const FDocRegistry& Registry, bool bSandboxImagePaths) const;

	// EN: Check standard markdown links / ES: Verificar links markdown estandar
	TArray<FDocValidationEntry> ValidateLinks(const FString& DocId, const FString& Content, const FDocRegistry& Registry) const;
};

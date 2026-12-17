// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"

/**
 * EN: Hard resource ceilings for untrusted documentation content.
 *     These limits are intentionally code-owned so project content cannot raise them.
 *
 * ES: Limites estrictos de recursos para contenido de documentacion no confiable.
 *     Estos limites pertenecen al codigo para que el contenido del proyecto no pueda aumentarlos.
 */
namespace PGXDocs::ResourceLimits
{
	inline constexpr int64 MaxMarkdownFileBytes = 512 * 1024;
	inline constexpr int64 MaxManifestFileBytes = 1024 * 1024;
	inline constexpr int64 MaxSearchCacheFileBytes = 64 * 1024 * 1024;
	inline constexpr int64 MaxRegisteredMarkdownBytes = 32 * 1024 * 1024;
	inline constexpr int64 MaxIndexedTextBytes = 64 * 1024 * 1024;

	inline constexpr int32 MaxDocRoots = 256;
	inline constexpr int32 MaxManifests = 256;
	inline constexpr int32 MaxDocuments = 4096;
	inline constexpr int32 MaxScannedFilesystemEntries = 100000;
	inline constexpr int32 MaxChaptersPerManifest = 2048;
	inline constexpr int32 MaxTagsPerDocument = 64;
	inline constexpr int32 MaxHeadingsPerDocument = 512;
	inline constexpr int32 MaxFrontMatterFields = 128;
	inline constexpr int32 MaxMetadataCharacters = 1024;
	inline constexpr int32 MaxTagCharacters = 128;

	/**
	 * EN: Open and size-check a text file before allocating its bounded contents.
	 *     Returns false when the file is missing, changes during the read, or exceeds MaxBytes.
	 *
	 * ES: Abrir y verificar el tamano de un archivo de texto antes de asignar su contenido limitado.
	 *     Retorna false si falta, cambia durante la lectura o excede MaxBytes.
	 */
	PGXDOCS_API bool TryLoadTextFile(
		const FString& FilePath,
		int64 MaxBytes,
		FString& OutText,
		int64* OutFileSize = nullptr);
}

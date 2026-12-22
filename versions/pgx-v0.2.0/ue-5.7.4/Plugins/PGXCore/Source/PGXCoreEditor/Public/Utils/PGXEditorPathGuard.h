// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"

/**
 * EN: Canonical filesystem and package path guard shared by all PGX editor tools
 *     (Scaffold, Docs, Tutorials, SimHarness, VersionControl, RegistryEditor).
 *     Centralizes traversal rejection, boundary checks, reserved-name filtering,
 *     and UE long package name validation.
 *
 * ES: Guardia canonica de rutas de sistema de archivos y paquetes compartida por
 *     todas las herramientas de editor PGX. Centraliza rechazo de traversal,
 *     limites de raiz, nombres reservados y validacion de paquetes largos UE.
 */
class PGXCOREEDITOR_API FPGXEditorPathGuard
{
public:
	/**
	 * EN: Validate that CandidatePath resolves strictly within AllowedRootDir
	 *     (either equal to AllowedRootDir when bAllowEqualToRoot is true, or
	 *     strictly beneath it on a path-segment boundary). Rejects empty inputs,
	 *     control characters, uncollapsed traversal attempts, Windows reserved
	 *     device names, and mismatched drives/roots.
	 */
	static bool IsPathStrictlyUnderRoot(
		const FString& CandidatePath,
		const FString& AllowedRootDir,
		FString& OutNormalizedPath,
		FString* OutError = nullptr,
		bool bAllowEqualToRoot = false);

	/**
	 * EN: Validate a path for a mutating filesystem operation. Applies the lexical
	 *     checks above, then rejects every existing symlink, junction, or reparse-point
	 *     component beneath the allowed root. Missing regular children remain valid.
	 */
	static bool IsWritePathStrictlyUnderRoot(
		const FString& CandidatePath,
		const FString& AllowedRootDir,
		FString& OutNormalizedPath,
		FString* OutError = nullptr,
		bool bAllowEqualToRoot = false);

	/**
	 * EN: Validate and normalize a relative sub-path (no drive letter, no leading
	 *     slash, no '.' or '..' segments, no forbidden characters or reserved device names).
	 */
	static bool SanitizeRelativeSubPath(
		const FString& RelativePath,
		FString& OutNormalizedRelativePath,
		FString* OutError = nullptr);

	/**
	 * EN: Validate a single filename (no path separators, no '..' or '.', no reserved names).
	 */
	static bool IsSafeFileName(
		const FString& FileName,
		FString* OutError = nullptr);

	/**
	 * EN: Validate a UE long package path (e.g. "/Game/MyFolder/MyAsset"),
	 *     rejecting traversal segments, illegal characters, and invalid mount roots.
	 */
	static bool ValidateLongPackagePath(
		const FString& PackagePath,
		FString* OutError = nullptr);

	/**
	 * EN: Verify that PackagePath is equal to or strictly beneath AllowedPrefix
	 *     on a '/' segment boundary (so "/Game/Tutorial" never matches "/Game/Tutorials").
	 */
	static bool IsPackageUnderPrefix(
		const FString& PackagePath,
		const FString& AllowedPrefix,
		FString* OutError = nullptr);
};

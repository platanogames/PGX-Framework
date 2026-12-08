// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Misc/Paths.h"
#include "Utils/PGXEditorPathGuard.h"

/**
 * EN: Internal path, variable-expansion, and package-conversion helpers for PGXScaffold.
 *     Delegates root-confinement and long-package validation to PGXCoreEditor's FPGXEditorPathGuard.
 *
 * ES: Helpers internos de rutas, expansion de variables y conversion a paquetes para PGXScaffold.
 *     Delega confinamiento a raiz y validacion de paquetes largos a FPGXEditorPathGuard de PGXCoreEditor.
 */
namespace PGX::Scaffold::PathUtils
{
	inline constexpr int32 MaxScaffoldRelativePathLength = 200;

	/**
	 * EN: Single-pass variable substitution. Iterates left-to-right once so substituted
	 *     values containing "{...}" are copied verbatim and never re-expanded.
	 * ES: Sustitucion de variables en una sola pasada. Recorre izquierda a derecha una vez para
	 *     que valores sustituidos que contengan "{...}" se copien literalmente sin re-expansion.
	 */
	inline FString ResolveVariablesSinglePass(const FString& Input, const TMap<FString, FString>& Variables)
	{
		FString Output;
		Output.Reserve(Input.Len());

		int32 Index = 0;
		const int32 Len = Input.Len();
		while (Index < Len)
		{
			if (Input[Index] == TEXT('{'))
			{
				int32 CloseIndex = INDEX_NONE;
				bool bHitNestedOpen = false;
				for (int32 Scan = Index + 1; Scan < Len; ++Scan)
				{
					if (Input[Scan] == TEXT('{'))
					{
						bHitNestedOpen = true;
						break;
					}
					if (Input[Scan] == TEXT('}'))
					{
						CloseIndex = Scan;
						break;
					}
				}

				if (!bHitNestedOpen && CloseIndex != INDEX_NONE && CloseIndex > Index + 1)
				{
					const FString Key = Input.Mid(Index + 1, CloseIndex - Index - 1);
					const FString* ExactMatch = nullptr;
					for (const TPair<FString, FString>& Pair : Variables)
					{
						if (Pair.Key.Equals(Key, ESearchCase::CaseSensitive))
						{
							ExactMatch = &Pair.Value;
							break;
						}
					}

					if (ExactMatch != nullptr)
					{
						Output.Append(*ExactMatch);
					}
					else
					{
						Output.Append(Input.Mid(Index, CloseIndex - Index + 1));
					}

					Index = CloseIndex + 1;
					continue;
				}
			}

			Output.AppendChar(Input[Index]);
			++Index;
		}

		return Output;
	}

	/**
	 * EN: Scan template text for malformed braces (unclosed '{', stray '}', nested '{', empty '{}')
	 *     and collect variable names referenced cleanly.
	 * ES: Escanea texto de plantilla buscando llaves malformadas y recolecta nombres de variables validas.
	 */
	inline bool InspectTemplateVariables(const FString& Input, TArray<FString>& OutVarNames, FString& OutSyntaxError)
	{
		OutSyntaxError.Reset();
		int32 Index = 0;
		const int32 Len = Input.Len();
		while (Index < Len)
		{
			const TCHAR Ch = Input[Index];
			if (Ch == TEXT('}'))
			{
				OutSyntaxError = TEXT("Unmatched closing '}' in template string");
				return false;
			}

			if (Ch == TEXT('{'))
			{
				int32 CloseIndex = INDEX_NONE;
				for (int32 Scan = Index + 1; Scan < Len; ++Scan)
				{
					if (Input[Scan] == TEXT('{'))
					{
						OutSyntaxError = TEXT("Nested '{' inside variable placeholder");
						return false;
					}
					if (Input[Scan] == TEXT('}'))
					{
						CloseIndex = Scan;
						break;
					}
				}

				if (CloseIndex == INDEX_NONE)
				{
					OutSyntaxError = TEXT("Unclosed '{' in template string");
					return false;
				}

				const FString VarName = Input.Mid(Index + 1, CloseIndex - Index - 1);
				if (VarName.TrimStartAndEnd().IsEmpty() || VarName != VarName.TrimStartAndEnd())
				{
					OutSyntaxError = TEXT("Empty or whitespace-padded variable placeholder '{}'");
					return false;
				}

				OutVarNames.AddUnique(VarName);
				Index = CloseIndex + 1;
				continue;
			}

			++Index;
		}

		return true;
	}

	/**
	 * EN: Validate and normalize a resolved relative path under Content/ (no traversal, no spaces/dots,
	 *     no OS-reserved names, no unresolved variable braces).
	 * ES: Valida y normaliza una ruta relativa bajo Content/ (sin traversal, sin espacios/puntos,
	 *     sin nombres reservados del SO, sin llaves de variables sin resolver).
	 */
	inline bool TryValidateAndNormalizeSubPath(
		const FString& ResolvedRelativePath,
		FString& OutNormalizedRelativePath,
		FString* OutError = nullptr)
	{
		OutNormalizedRelativePath.Reset();

		if (ResolvedRelativePath.Contains(TEXT("{")) || ResolvedRelativePath.Contains(TEXT("}")))
		{
			if (OutError)
			{
				*OutError = TEXT("Path contains unresolved or stray variable braces");
			}
			return false;
		}

		FString GuardNormalized;
		if (!FPGXEditorPathGuard::SanitizeRelativeSubPath(ResolvedRelativePath, GuardNormalized, OutError))
		{
			return false;
		}

		while (GuardNormalized.EndsWith(TEXT("/")))
		{
			GuardNormalized.LeftChopInline(1);
		}

		if (GuardNormalized.IsEmpty())
		{
			if (OutError)
			{
				*OutError = TEXT("Normalized relative path is empty");
			}
			return false;
		}

		if (GuardNormalized.Len() > MaxScaffoldRelativePathLength)
		{
			if (OutError)
			{
				*OutError = FString::Printf(TEXT("Relative path exceeds %d characters"), MaxScaffoldRelativePathLength);
			}
			return false;
		}

		for (int32 CharIdx = 0; CharIdx < GuardNormalized.Len(); ++CharIdx)
		{
			const TCHAR Ch = GuardNormalized[CharIdx];
			if (FChar::IsWhitespace(Ch) || Ch == TEXT('.'))
			{
				if (OutError)
				{
					*OutError = FString::Printf(TEXT("Relative path contains forbidden character '%c'"), Ch);
				}
				return false;
			}
		}

		OutNormalizedRelativePath = MoveTemp(GuardNormalized);
		return true;
	}

	/**
	 * EN: Normalize a Content-relative path key (case-preserving forward slashes, trimmed) for
	 *     comparison against ProjectAnalyzer's ExistingAssets set.
	 * ES: Normaliza una clave relativa a Content/ para comparacion contra ExistingAssets.
	 */
	inline FString NormalizeRelativeAssetKey(const FString& InPath)
	{
		FString Normalized = InPath;
		Normalized.ReplaceInline(TEXT("\\"), TEXT("/"));
		Normalized.TrimStartAndEndInline();
		while (Normalized.StartsWith(TEXT("/")))
		{
			Normalized.RightChopInline(1);
		}
		while (Normalized.EndsWith(TEXT("/")))
		{
			Normalized.LeftChopInline(1);
		}
		return Normalized;
	}

	/**
	 * EN: Verify CandidateAbsPath resides strictly under ContentRootDir via FPGXEditorPathGuard
	 *     and decompose it into valid UE long package components (/Game/...).
	 * ES: Verifica que CandidateAbsPath resida estrictamente bajo ContentRootDir mediante FPGXEditorPathGuard
	 *     y lo descompone en componentes validos de paquete largo UE (/Game/...).
	 */
	inline bool TryConvertToSafeContentPackage(
		const FString& CandidateAbsPath,
		const FString& ContentRootDir,
		FString& OutNormalizedAbsPath,
		FString& OutPackageFolder,
		FString& OutAssetName,
		FString& OutLongPackageName,
		FString* OutError = nullptr)
	{
		OutNormalizedAbsPath.Reset();
		OutPackageFolder.Reset();
		OutAssetName.Reset();
		OutLongPackageName.Reset();

		if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(
			CandidateAbsPath,
			ContentRootDir,
			OutNormalizedAbsPath,
			OutError,
			/*bAllowEqualToRoot=*/ false))
		{
			return false;
		}

		FString NormalizedRoot = FPaths::ConvertRelativePathToFull(ContentRootDir);
		FPaths::NormalizeDirectoryName(NormalizedRoot);
		if (NormalizedRoot.EndsWith(TEXT("/")))
		{
			NormalizedRoot.LeftChopInline(1);
		}

		const FString RelPart = OutNormalizedAbsPath.Mid(NormalizedRoot.Len() + 1);
		FString CleanRel;
		if (!TryValidateAndNormalizeSubPath(RelPart, CleanRel, OutError))
		{
			return false;
		}

		int32 LastSlash = INDEX_NONE;
		if (CleanRel.FindLastChar(TEXT('/'), LastSlash))
		{
			OutPackageFolder = FString::Printf(TEXT("/Game/%s"), *CleanRel.Left(LastSlash));
			OutAssetName = CleanRel.Mid(LastSlash + 1);
		}
		else
		{
			OutPackageFolder = TEXT("/Game");
			OutAssetName = CleanRel;
		}

		if (!FPGXEditorPathGuard::IsSafeFileName(OutAssetName, OutError))
		{
			return false;
		}

		OutLongPackageName = FString::Printf(TEXT("%s/%s"), *OutPackageFolder, *OutAssetName);
		if (!FPGXEditorPathGuard::ValidateLongPackagePath(OutLongPackageName, OutError))
		{
			return false;
		}

		return true;
	}
} // namespace PGX::Scaffold::PathUtils

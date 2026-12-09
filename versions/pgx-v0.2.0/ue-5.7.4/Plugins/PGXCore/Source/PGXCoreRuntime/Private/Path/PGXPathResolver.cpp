// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Path/PGXPathResolver.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/FileManager.h"

// ============================================================================
// EN: Static member initialization
// ES: Inicializacion de miembros estaticos
// ============================================================================

TMap<FPGXPathCacheKey, FString> FPGXPathResolver::PathCache;
FCriticalSection FPGXPathResolver::CacheLock;

// ============================================================================
// EN: Core API / ES: API Principal
// ============================================================================

namespace
{
	FString BuildSafeFileName(const FString& BaseName, const FString& FallbackBase, const FString& Extension)
	{
		FString SafeBase = FPGXPathResolver::SanitizePathComponent(BaseName, false);
		if (SafeBase.IsEmpty())
		{
			SafeBase = FallbackBase;
		}

		FString SafeExt = FPGXPathResolver::SanitizePathComponent(Extension, false);
		if (!SafeExt.IsEmpty() && !SafeExt.StartsWith(TEXT(".")))
		{
			SafeExt = TEXT(".") + SafeExt;
		}

		return SafeBase + SafeExt;
	}

	FString EnforceUnderBase(const FString& CandidatePath)
	{
		if (FPGXPathResolver::IsPathUnderPlatformBase(CandidatePath))
		{
			FString Normalized = FPaths::ConvertRelativePathToFull(CandidatePath);
			FPaths::NormalizeFilename(Normalized);
			FPaths::CollapseRelativeDirectories(Normalized);
			return Normalized;
		}

		// EN: Fallback strictly inside GetPlatformBasePath() if an input escaped the root.
		// ES: Respaldo estricto dentro de GetPlatformBasePath() si una entrada escapo de la raiz.
		const FString SafeName = FPGXPathResolver::SanitizePathComponent(FPaths::GetCleanFilename(CandidatePath), false);
		return FPaths::Combine(FPGXPathResolver::GetPlatformBasePath(), SafeName.IsEmpty() ? TEXT("data") : SafeName);
	}
}

FString FPGXPathResolver::ResolvePath(const FPGXPathContext& Context)
{
	FString Resolved;
	switch (Context.Strategy)
	{
	case EPGXPathStrategy::Unique:
		Resolved = FormatUniquePath(Context);
		break;

	case EPGXPathStrategy::Session:
		Resolved = FormatSessionPath(Context);
		break;

	case EPGXPathStrategy::Profile:
		Resolved = FormatProfilePath(Context);
		break;

	case EPGXPathStrategy::NamedSlot:
		Resolved = FormatNamedSlotPath(Context);
		break;

	case EPGXPathStrategy::Custom:
		// EN: Custom strategy — combine sanitized components strictly under platform base path
		// ES: Estrategia Custom — combinar componentes sanitizados estrictamente bajo la raiz de plataforma
		Resolved = FPaths::Combine(
			GetPlatformBasePath(),
			SanitizePathComponent(Context.BaseDirectory, true),
			BuildSafeFileName(Context.Prefix, TEXT("data"), Context.FileExtension));
		break;

	default:
		Resolved = FormatUniquePath(Context);
		break;
	}

	return EnforceUnderBase(Resolved);
}

FString FPGXPathResolver::ResolveAndCache(const FPGXPathContext& Context)
{
	FPGXPathCacheKey Key;
	Key.SystemTag = Context.SystemTag;
	Key.DomainTag = Context.DomainTag;

	// EN: For NamedSlot, include the explicit slot name in the key so different slots cache separately
	// ES: Para NamedSlot, incluir el nombre de slot explicito en la key para que diferentes slots se cacheen por separado
	if (Context.Strategy == EPGXPathStrategy::NamedSlot)
	{
		Key.SlotIdentifier = Context.ExplicitSlotName;
	}

	FScopeLock Lock(&CacheLock);

	// EN: Return cached value if available
	// ES: Retornar valor cacheado si esta disponible
	if (const FString* Cached = PathCache.Find(Key))
	{
		return *Cached;
	}

	// EN: Resolve, cache, and return
	// ES: Resolver, cachear, y retornar
	FString Resolved = ResolvePath(Context);
	PathCache.Add(Key, Resolved);
	return Resolved;
}

const FString* FPGXPathResolver::GetCachedPath(FGameplayTag SystemTag, FGameplayTag DomainTag,
	const FString& SlotIdentifier)
{
	FPGXPathCacheKey Key;
	Key.SystemTag = SystemTag;
	Key.DomainTag = DomainTag;
	Key.SlotIdentifier = SlotIdentifier;

	FScopeLock Lock(&CacheLock);
	return PathCache.Find(Key);
}

bool FPGXPathResolver::TryGetCachedPath(FGameplayTag SystemTag, FGameplayTag DomainTag,
	FString& OutPath, const FString& SlotIdentifier)
{
	FPGXPathCacheKey Key;
	Key.SystemTag = SystemTag;
	Key.DomainTag = DomainTag;
	Key.SlotIdentifier = SlotIdentifier;

	FScopeLock Lock(&CacheLock);
	if (const FString* Found = PathCache.Find(Key))
	{
		OutPath = *Found;
		return true;
	}
	OutPath.Reset();
	return false;
}

bool FPGXPathResolver::IsPathUnderPlatformBase(const FString& Path)
{
	if (Path.IsEmpty())
	{
		return false;
	}

	FString RootFull = FPaths::ConvertRelativePathToFull(GetPlatformBasePath());
	FPaths::NormalizeDirectoryName(RootFull);
	FPaths::CollapseRelativeDirectories(RootFull);
	if (!RootFull.EndsWith(TEXT("/")))
	{
		RootFull += TEXT("/");
	}

	FString CandidateFull = FPaths::ConvertRelativePathToFull(Path);
	FPaths::NormalizeFilename(CandidateFull);
	FPaths::CollapseRelativeDirectories(CandidateFull);

	return CandidateFull.StartsWith(RootFull, ESearchCase::IgnoreCase);
}

FString FPGXPathResolver::SanitizePathComponent(const FString& Component, bool bAllowSubdirectories)
{
	FString Clean = Component;
	Clean.ReplaceInline(TEXT("\\"), TEXT("/"));

	if (!bAllowSubdirectories)
	{
		Clean.ReplaceInline(TEXT("/"), TEXT("_"));
		Clean.ReplaceInline(TEXT(".."), TEXT(""));
		Clean.ReplaceInline(TEXT(":"), TEXT("_"));
		Clean.ReplaceInline(TEXT("*"), TEXT("_"));
		Clean.ReplaceInline(TEXT("?"), TEXT("_"));
		Clean.ReplaceInline(TEXT("\""), TEXT("_"));
		Clean.ReplaceInline(TEXT("<"), TEXT("_"));
		Clean.ReplaceInline(TEXT(">"), TEXT("_"));
		Clean.ReplaceInline(TEXT("|"), TEXT("_"));
		Clean.TrimStartAndEndInline();
		while (Clean.StartsWith(TEXT(".")) && Clean != TEXT(".") && Clean.Len() > 1 && Clean[1] == TEXT('.'))
		{
			Clean.RightChopInline(1);
		}
		if (Clean == TEXT(".") || Clean == TEXT(".."))
		{
			return FString();
		}
		return Clean;
	}

	TArray<FString> Segments;
	Clean.ParseIntoArray(Segments, TEXT("/"), true);
	TArray<FString> SafeSegments;
	for (const FString& Seg : Segments)
	{
		if (Seg.IsEmpty() || Seg == TEXT(".") || Seg == TEXT("..") || Seg.Contains(TEXT(":")))
		{
			continue;
		}
		const FString SafeSeg = SanitizePathComponent(Seg, false);
		if (!SafeSeg.IsEmpty())
		{
			SafeSegments.Add(SafeSeg);
		}
	}
	return FString::Join(SafeSegments, TEXT("/"));
}

void FPGXPathResolver::InvalidateCache(FGameplayTag SystemTag)
{
	FScopeLock Lock(&CacheLock);

	// EN: Remove all entries matching this system tag
	// ES: Remover todas las entradas que coincidan con este tag de sistema
	TArray<FPGXPathCacheKey> KeysToRemove;
	for (const auto& Pair : PathCache)
	{
		if (Pair.Key.SystemTag == SystemTag)
		{
			KeysToRemove.Add(Pair.Key);
		}
	}

	for (const FPGXPathCacheKey& Key : KeysToRemove)
	{
		PathCache.Remove(Key);
	}
}

void FPGXPathResolver::ClearCache()
{
	FScopeLock Lock(&CacheLock);
	PathCache.Empty();
}

// ============================================================================
// EN: Utilities / ES: Utilidades
// ============================================================================

bool FPGXPathResolver::ValidatePath(const FString& Path)
{
	// EN: Read-only validation: check confinement under PlatformBasePath without creating directories on disk.
	// ES: Validacion de solo lectura: comprobar confinamiento bajo PlatformBasePath sin crear directorios en disco.
	if (Path.IsEmpty() || Path.Contains(TEXT("..")))
	{
		return false;
	}

	if (!IsPathUnderPlatformBase(Path))
	{
		return false;
	}

	const FString Directory = FPaths::GetPath(Path);
	if (Directory.IsEmpty())
	{
		return false;
	}

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	if (PlatformFile.DirectoryExists(*Directory))
	{
		return true;
	}

	// EN: Walk up to confirm an existing ancestor directory exists inside or at PlatformBasePath.
	// ES: Subir hasta confirmar que existe un directorio ancestro dentro o en PlatformBasePath.
	FString ProbeDir = Directory;
	while (!ProbeDir.IsEmpty())
	{
		if (PlatformFile.DirectoryExists(*ProbeDir))
		{
			return true;
		}
		const FString Parent = FPaths::GetPath(ProbeDir);
		if (Parent == ProbeDir)
		{
			break;
		}
		ProbeDir = Parent;
	}

	return false;
}

bool FPGXPathResolver::EnsureDirectoryExists(const FString& DirectoryPath)
{
	if (DirectoryPath.IsEmpty())
	{
		return false;
	}

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	if (PlatformFile.DirectoryExists(*DirectoryPath))
	{
		return true;
	}

	return PlatformFile.CreateDirectoryTree(*DirectoryPath);
}

FString FPGXPathResolver::GetPlatformBasePath()
{
	return FPaths::ProjectSavedDir();
}

int32 FPGXPathResolver::GetCacheSize()
{
	FScopeLock Lock(&CacheLock);
	return PathCache.Num();
}

// ============================================================================
// EN: Strategy Implementations / ES: Implementaciones de Estrategia
// ============================================================================

FString FPGXPathResolver::FormatUniquePath(const FPGXPathContext& Context)
{
	const FString SafeBaseDir = SanitizePathComponent(Context.BaseDirectory, true);
	const FString FileName = BuildSafeFileName(Context.Prefix, TEXT("data"), Context.FileExtension);

	return FPaths::Combine(GetPlatformBasePath(), SafeBaseDir, FileName);
}

FString FPGXPathResolver::FormatSessionPath(const FPGXPathContext& Context)
{
	const FDateTime Now = FDateTime::UtcNow();
	const FString Timestamp = Now.ToString(TEXT("%Y-%m-%d_%H%M%S"));

	const FString SafeBaseDir = SanitizePathComponent(Context.BaseDirectory, true);
	const FString SafeSessionFolder = SanitizePathComponent(Context.SessionFolderName, true);
	const FString FileName = BuildSafeFileName(Context.Prefix, TEXT("data"), Context.FileExtension);

	return FPaths::Combine(
		GetPlatformBasePath(),
		SafeBaseDir,
		SafeSessionFolder,
		Timestamp,
		FileName
	);
}

FString FPGXPathResolver::FormatProfilePath(const FPGXPathContext& Context)
{
	const FString SafeBaseDir = SanitizePathComponent(Context.BaseDirectory, true);
	const FString SafeProfileFolder = SanitizePathComponent(Context.ProfileFolderName, true);
	const FString ProfileDir = FPaths::Combine(
		GetPlatformBasePath(),
		SafeBaseDir,
		SafeProfileFolder
	);

	const FString SafePrefix = SanitizePathComponent(Context.Prefix, false);
	const FString Prefix = SafePrefix.IsEmpty() ? TEXT("Save") : SafePrefix;
	const int32 NextId = CountExistingFiles(ProfileDir, Prefix, Context.FileExtension);
	const FString FileName = BuildSafeFileName(FString::Printf(TEXT("%s_%d"), *Prefix, NextId), TEXT("Save_0"), Context.FileExtension);

	const FString FullPath = FPaths::Combine(ProfileDir, FileName);

	return HandleCollision(FullPath, Context);
}

FString FPGXPathResolver::FormatNamedSlotPath(const FPGXPathContext& Context)
{
	const FString SafeBaseDir = SanitizePathComponent(Context.BaseDirectory, true);
	const FString FileName = BuildSafeFileName(Context.ExplicitSlotName, TEXT("Slot_Default"), Context.FileExtension);

	return FPaths::Combine(
		GetPlatformBasePath(),
		SafeBaseDir,
		FileName
	);
}

// ============================================================================
// EN: Collision Handling / ES: Manejo de Colisiones
// ============================================================================

FString FPGXPathResolver::HandleCollision(const FString& BasePath, const FPGXPathContext& /*Context*/)
{
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	if (!PlatformFile.FileExists(*BasePath))
	{
		return BasePath;
	}

	// EN: File exists — auto-increment suffix until we find a free path
	// ES: Archivo existe — auto-incrementar sufijo hasta encontrar un path libre
	const FString Directory = FPaths::GetPath(BasePath);
	const FString BaseFileName = FPaths::GetBaseFilename(BasePath);
	const FString Extension = FPaths::GetExtension(BasePath, true); // includes dot

	for (int32 i = 1; i < 10000; ++i)
	{
		const FString Candidate = FPaths::Combine(
			Directory,
			FString::Printf(TEXT("%s_%d%s"), *BaseFileName, i, *Extension)
		);

		if (!PlatformFile.FileExists(*Candidate))
		{
			return Candidate;
		}
	}

	// EN: Fallback — return base path (overwrite) if somehow 10000 collisions exist
	// ES: Fallback — retornar path base (sobreescribir) si de alguna forma existen 10000 colisiones
	return BasePath;
}

int32 FPGXPathResolver::CountExistingFiles(const FString& Directory, const FString& Prefix,
	const FString& Extension)
{
	IFileManager& FileManager = IFileManager::Get();

	// EN: Find all files matching Prefix_*.Extension in the directory
	// ES: Encontrar todos los archivos que coincidan con Prefix_*.Extension en el directorio
	const FString Pattern = FPaths::Combine(Directory, Prefix + TEXT("_*") + Extension);

	TArray<FString> FoundFiles;
	FileManager.FindFiles(FoundFiles, *Pattern, true, false);

	return FoundFiles.Num();
}

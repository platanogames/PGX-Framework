// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Core/PGXProjectAnalyzer.h"
#include "Core/PGXScaffoldPathUtils.h"
#include "PGXScaffoldEditor.h"
#include "Logging/PGXLogMacros.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"

namespace
{
bool ShouldSkipContentRelativePath(const FString& RelativePath)
{
	TArray<FString> Segments;
	RelativePath.ParseIntoArray(Segments, TEXT("/"), true);
	for (const FString& Segment : Segments)
	{
		if (Segment.Equals(TEXT("__ExternalActors__"), ESearchCase::IgnoreCase) ||
			Segment.Equals(TEXT("__ExternalObjects__"), ESearchCase::IgnoreCase) ||
			Segment.Equals(TEXT("Developers"), ESearchCase::IgnoreCase) ||
			Segment.Equals(TEXT("Collections"), ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	return false;
}

bool TryStripContentPrefix(const FString& FullPath, const FString& NormalizedContentRoot, FString& OutRelPath)
{
	FString NormalizedFull = FullPath;
	FPaths::NormalizeFilename(NormalizedFull);
	const FString RootWithSlash = NormalizedContentRoot.EndsWith(TEXT("/"))
		? NormalizedContentRoot
		: (NormalizedContentRoot + TEXT("/"));

	if (NormalizedFull.StartsWith(RootWithSlash, ESearchCase::IgnoreCase))
	{
		OutRelPath = NormalizedFull.Mid(RootWithSlash.Len());
		return !OutRelPath.IsEmpty();
	}

	FString FallbackRel = NormalizedFull;
	if (FPaths::MakePathRelativeTo(FallbackRel, *RootWithSlash))
	{
		OutRelPath = PGX::Scaffold::PathUtils::NormalizeRelativeAssetKey(FallbackRel);
		return !OutRelPath.IsEmpty() && !OutRelPath.StartsWith(TEXT(".."));
	}

	return false;
}
} // namespace

FPGXScaffoldProjectInfo FPGXProjectAnalyzer::Analyze()
{
	if (bCacheValid)
	{
		return CachedInfo;
	}

	PGX_LOG_INFO(LogPGXScaffold, TEXT("FPGXProjectAnalyzer: Analyzing project..."));

	FPGXScaffoldProjectInfo Info;
	Info.ProjectName = FApp::GetProjectName();
	Info.ContentDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
	FPaths::NormalizeDirectoryName(Info.ContentDir);

	DetectProjectType(Info);
	CollectModules(Info);
	CollectPlugins(Info);
	CollectExistingStructure(Info);

	CachedInfo = Info;
	bCacheValid = true;

	PGX_LOG_INFO(LogPGXScaffold, TEXT("FPGXProjectAnalyzer: Analysis complete — Type=%d, Modules=%d, Plugins=%d, Folders=%d, Assets=%d"),
		static_cast<int32>(Info.ProjectType), Info.Modules.Num(), Info.Plugins.Num(), Info.ExistingFolders.Num(), Info.ExistingAssets.Num());

	return Info;
}

void FPGXProjectAnalyzer::DetectProjectType(FPGXScaffoldProjectInfo& OutInfo)
{
	// EN: Check if Source/ directory exists with .cpp files → C++ project
	// ES: Verificar si existe directorio Source/ con archivos .cpp → proyecto C++
	const FString SourceDir = FPaths::ProjectDir() / TEXT("Source");
	if (IFileManager::Get().DirectoryExists(*SourceDir))
	{
		TArray<FString> CppFiles;
		IFileManager::Get().FindFilesRecursive(CppFiles, *SourceDir, TEXT("*.cpp"), true, false);
		OutInfo.ProjectType = CppFiles.Num() > 0 ? EPGXProjectType::CppProject : EPGXProjectType::BlueprintOnly;
	}
	else
	{
		OutInfo.ProjectType = EPGXProjectType::BlueprintOnly;
	}
}

void FPGXProjectAnalyzer::CollectModules(FPGXScaffoldProjectInfo& OutInfo)
{
	// EN: Scan Source/ for module directories (contain .Build.cs)
	// ES: Escanear Source/ buscando directorios de modulos (contienen .Build.cs)
	const FString SourceDir = FPaths::ProjectDir() / TEXT("Source");
	if (!IFileManager::Get().DirectoryExists(*SourceDir))
	{
		return;
	}

	TArray<FString> BuildFiles;
	IFileManager::Get().FindFilesRecursive(BuildFiles, *SourceDir, TEXT("*.Build.cs"), true, false);
	for (const FString& BuildFile : BuildFiles)
	{
		FString FileName = FPaths::GetCleanFilename(BuildFile);
		if (FileName.EndsWith(TEXT(".Build.cs"), ESearchCase::IgnoreCase))
		{
			FileName.LeftChopInline(9);
			if (!FileName.IsEmpty())
			{
				OutInfo.Modules.AddUnique(FileName);
			}
		}
	}
}

void FPGXProjectAnalyzer::CollectPlugins(FPGXScaffoldProjectInfo& OutInfo)
{
	// EN: List enabled plugins / ES: Listar plugins habilitados
	TArray<TSharedRef<IPlugin>> Plugins = IPluginManager::Get().GetEnabledPlugins();
	for (const TSharedRef<IPlugin>& Plugin : Plugins)
	{
		OutInfo.Plugins.Add(Plugin->GetName());
	}
}

void FPGXProjectAnalyzer::CollectExistingStructure(FPGXScaffoldProjectInfo& OutInfo)
{
	const FString& ContentDir = OutInfo.ContentDir;
	if (!IFileManager::Get().DirectoryExists(*ContentDir))
	{
		return;
	}

	// EN: Recursively collect folders under Content/ while skipping OFPA / user scratch dirs
	// ES: Recolectar carpetas bajo Content/ omitiendo directorios OFPA y de usuario
	TArray<FString> Dirs;
	IFileManager::Get().FindFilesRecursive(Dirs, *ContentDir, TEXT("*"), false, true);

	for (const FString& Dir : Dirs)
	{
		FString RelDir;
		if (!TryStripContentPrefix(Dir, ContentDir, RelDir) || ShouldSkipContentRelativePath(RelDir))
		{
			continue;
		}
		OutInfo.ExistingFolders.AddUnique(RelDir);
	}

	// EN: Collect existing .uasset and .umap relative paths (without extension) for exact duplicate checks
	// ES: Recolectar rutas relativas de .uasset y .umap existentes (sin extension) para deteccion exacta
	auto CollectAssetsByWildcard = [&](const TCHAR* Wildcard, const TCHAR* ExtensionSuffix, const int32 SuffixLen)
	{
		TArray<FString> AssetFiles;
		IFileManager::Get().FindFilesRecursive(AssetFiles, *ContentDir, Wildcard, true, false);
		for (const FString& AssetFile : AssetFiles)
		{
			FString RelPath;
			if (!TryStripContentPrefix(AssetFile, ContentDir, RelPath) || ShouldSkipContentRelativePath(RelPath))
			{
				continue;
			}
			if (RelPath.EndsWith(ExtensionSuffix, ESearchCase::IgnoreCase))
			{
				RelPath.LeftChopInline(SuffixLen);
			}
			if (!RelPath.IsEmpty())
			{
				OutInfo.ExistingAssets.AddUnique(RelPath);
			}
		}
	};

	CollectAssetsByWildcard(TEXT("*.uasset"), TEXT(".uasset"), 7);
	CollectAssetsByWildcard(TEXT("*.umap"), TEXT(".umap"), 5);
}

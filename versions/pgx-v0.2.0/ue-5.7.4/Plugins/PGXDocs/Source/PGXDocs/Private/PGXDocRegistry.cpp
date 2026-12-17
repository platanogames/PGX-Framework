// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocRegistry.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocsModule.h"
#include "PGXDocsConfig.h"
#include "PGXDocsResourceLimits.h"
#include "IPGXDocumentationProvider.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FString NormalizeCanonicalDirectory(const FString& InPath)
	{
		if (InPath.IsEmpty())
		{
			return FString();
		}

		FString Path = InPath;
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		if (FPaths::IsRelative(Path))
		{
			Path = FPaths::Combine(FPaths::ProjectDir(), Path);
		}
		Path = FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Path);
		if (!FPaths::CollapseRelativeDirectories(Path))
		{
			return FString();
		}

		while (Path.Len() > 1 && Path.EndsWith(TEXT("/")))
		{
			if (Path.Len() == 3 && Path[1] == TEXT(':'))
			{
				break;
			}
			Path.LeftChopInline(1);
		}
		return Path;
	}

	FString NormalizeCanonicalFile(const FString& InPath)
	{
		if (InPath.IsEmpty())
		{
			return FString();
		}

		FString Path = InPath;
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		if (FPaths::IsRelative(Path))
		{
			Path = FPaths::Combine(FPaths::ProjectDir(), Path);
		}
		Path = FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Path);
		if (!FPaths::CollapseRelativeDirectories(Path))
		{
			return FString();
		}
		return Path;
	}

	FString PathComparisonKey(const FString& NormalizedPath)
	{
#if PLATFORM_WINDOWS
		return NormalizedPath.ToLower();
#else
		return NormalizedPath;
#endif
	}

	FString BuildCleanTitleFromFilename(const FString& FilePath, int32& OutOrder)
	{
		FString FileName = FPaths::GetBaseFilename(FilePath);
		if (FileName.Len() > 3 && FChar::IsDigit(FileName[0]) && FChar::IsDigit(FileName[1]) && FileName[2] == TEXT('_'))
		{
			OutOrder = FCString::Atoi(*FileName.Left(2));
			FileName = FileName.Mid(3);
		}
		return FileName.Replace(TEXT("_"), TEXT(" "));
	}

	void CollectFilesBounded(
		const FString& RootPath,
		TFunctionRef<bool(const FString&)> ShouldCollect,
		int32 MaxResults,
		int32& InOutVisitedEntryCount,
		TArray<FString>& OutFiles)
	{
		OutFiles.Reset();
		if (MaxResults <= 0 || InOutVisitedEntryCount >= PGXDocs::ResourceLimits::MaxScannedFilesystemEntries)
		{
			return;
		}

		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
		TArray<FString> PendingDirectories;
		PendingDirectories.Add(RootPath);
		bool bStop = false;

		while (!PendingDirectories.IsEmpty() && !bStop)
		{
			const FString Directory = PendingDirectories.Pop(EAllowShrinking::No);
			IPlatformFile::FDirectoryVisitorFunc Visitor(
				[&](const TCHAR* FilenameOrDirectory, bool bIsDirectory)
				{
					if (++InOutVisitedEntryCount > PGXDocs::ResourceLimits::MaxScannedFilesystemEntries)
					{
						bStop = true;
						return false;
					}

					const FString Path(FilenameOrDirectory);
					if (bIsDirectory)
					{
						PendingDirectories.Add(Path);
					}
					else if (ShouldCollect(Path))
					{
						OutFiles.Add(Path);
						if (OutFiles.Num() >= MaxResults)
						{
							bStop = true;
							return false;
						}
					}
					return true;
				});
			PlatformFile.IterateDirectory(*Directory, Visitor);
		}
	}
}

void FDocRegistry::Initialize(const UPGXDocsConfig* Config)
{
	CachedConfig = Config;
	ConfigSnapshot = FPGXDocsConfigSnapshot::FromConfig(Config);
	Rebuild();
}

void FDocRegistry::Initialize(const FPGXDocsConfigSnapshot& InConfigSnapshot)
{
	CachedConfig.Reset();
	ConfigSnapshot = InConfigSnapshot;
	Rebuild();
}

void FDocRegistry::Clear()
{
	DocIdToPath.Empty();
	PathToDocId.Empty();
	DocMetadata.Empty();
	RootNodes.Empty();
	DocRoots.Empty();
	RegisteredMarkdownBytes = 0;
	DiscoveredManifestCount = 0;
	ScannedFilesystemEntryCount = 0;
}

void FDocRegistry::RegisterProvider(UObject* Provider)
{
	if (!IsValid(Provider) || !Provider->GetClass()->ImplementsInterface(UPGXDocumentationProvider::StaticClass()))
	{
		return;
	}

	for (const TWeakObjectPtr<UObject>& Existing : RegisteredProviders)
	{
		if (Existing.Get() == Provider)
		{
			return;
		}
	}
	if (RegisteredProviders.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Documentation provider limit reached; provider was not registered"));
		return;
	}

	RegisteredProviders.Add(Provider);
}

void FDocRegistry::UnregisterProvider(UObject* Provider)
{
	RegisteredProviders.RemoveAll([Provider](const TWeakObjectPtr<UObject>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Provider;
	});
}

void FDocRegistry::AddUniqueDocRoot(FDocRootInfo Candidate, TSet<FString>& SeenPaths, TSet<FString>& SeenModuleIds)
{
	if (DocRoots.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Documentation root limit reached; additional roots are ignored"));
		return;
	}

	const FString CanonicalDir = NormalizeCanonicalDirectory(Candidate.Path);
	if (CanonicalDir.IsEmpty() || !FPaths::DirectoryExists(CanonicalDir))
	{
		return;
	}

	const FString PathKey = PathComparisonKey(CanonicalDir);
	if (SeenPaths.Contains(PathKey))
	{
		return;
	}

	Candidate.Path = CanonicalDir;

	if (Candidate.ModuleId.IsEmpty())
	{
		Candidate.ModuleId = FPaths::GetCleanFilename(CanonicalDir).ToLower();
		if (Candidate.ModuleId.IsEmpty())
		{
			Candidate.ModuleId = TEXT("docs");
		}
	}
	else
	{
		Candidate.ModuleId = Candidate.ModuleId.ToLower();
	}

	if (Candidate.DisplayName.IsEmpty())
	{
		Candidate.DisplayName = FPaths::GetCleanFilename(CanonicalDir);
		if (Candidate.DisplayName.IsEmpty())
		{
			Candidate.DisplayName = Candidate.ModuleId;
		}
	}
	if (Candidate.ModuleId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
		|| Candidate.DisplayName.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected documentation root with oversized metadata: %s"), *CanonicalDir);
		return;
	}

	// EN: Disambiguate colliding ModuleIds (e.g. multiple roots named "Docs")
	// ES: Desambiguar ModuleIds en colision (p. ej. multiples raices llamadas "Docs")
	const FString BaseModuleId = Candidate.ModuleId;
	int32 Suffix = 2;
	while (SeenModuleIds.Contains(Candidate.ModuleId))
	{
		Candidate.ModuleId = FString::Printf(TEXT("%s_%d"), *BaseModuleId, Suffix++);
	}

	SeenPaths.Add(PathKey);
	SeenModuleIds.Add(Candidate.ModuleId);
	DocRoots.Add(MoveTemp(Candidate));
}

void FDocRegistry::DiscoverRootAndSubManifests(
	const FString& BaseDocsDir,
	const FString& BaseModuleId,
	const FString& BaseDisplayName,
	int32 Priority,
	TSet<FString>& SeenPaths,
	TSet<FString>& SeenModuleIds)
{
	if (DocRoots.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
	{
		return;
	}

	const FString CanonicalBase = NormalizeCanonicalDirectory(BaseDocsDir);
	if (CanonicalBase.IsEmpty() || !FPaths::DirectoryExists(CanonicalBase))
	{
		return;
	}

	// EN: Discover any module.manifest.json beneath BaseDocsDir (e.g. Docs/Sample/module.manifest.json)
	// ES: Descubrir cualquier module.manifest.json bajo BaseDocsDir (p. ej. Docs/Sample/module.manifest.json)
	TArray<FString> FoundManifests;
	const int32 RemainingManifestBudget = PGXDocs::ResourceLimits::MaxManifests - DiscoveredManifestCount;
	CollectFilesBounded(
		CanonicalBase,
		[](const FString& Path)
		{
			return FPaths::GetCleanFilename(Path).Equals(TEXT("module.manifest.json"), ESearchCase::IgnoreCase);
		},
		RemainingManifestBudget,
		ScannedFilesystemEntryCount,
		FoundManifests);
	FoundManifests.Sort();

	for (const FString& ManifestFile : FoundManifests)
	{
		if (DiscoveredManifestCount >= PGXDocs::ResourceLimits::MaxManifests
			|| DocRoots.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
		{
			break;
		}
		++DiscoveredManifestCount;

		FString SafeManifestPath;
		if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(ManifestFile, CanonicalBase, SafeManifestPath))
		{
			continue;
		}

		const FString ManifestDir = FPaths::GetPath(SafeManifestPath);
		const FString CanonicalManifestDir = NormalizeCanonicalDirectory(ManifestDir);
		const bool bIsRootDir = PathComparisonKey(CanonicalManifestDir) == PathComparisonKey(CanonicalBase);

		FDocRootInfo ManifestRoot;
		ManifestRoot.Path = CanonicalManifestDir;
		ManifestRoot.ManifestPath = SafeManifestPath;
		ManifestRoot.Priority = Priority;

		if (bIsRootDir)
		{
			ManifestRoot.ModuleId = BaseModuleId;
			ManifestRoot.DisplayName = BaseDisplayName;
		}
		else
		{
			const FString FolderName = FPaths::GetCleanFilename(CanonicalManifestDir);
			ManifestRoot.ModuleId = FString::Printf(TEXT("%s_%s"), *BaseModuleId, *FolderName.ToLower());
			ManifestRoot.DisplayName = FString::Printf(TEXT("%s (%s)"), *BaseDisplayName, *FolderName);
		}

		// EN: Peek module_id/title/order from manifest if valid
		// ES: Leer module_id/title/order del manifest si son validos
		FString JsonStr;
		int64 ManifestSize = INDEX_NONE;
		if (!PGXDocs::ResourceLimits::TryLoadTextFile(
			SafeManifestPath,
			PGXDocs::ResourceLimits::MaxManifestFileBytes,
			JsonStr,
			&ManifestSize))
		{
			if (ManifestSize > PGXDocs::ResourceLimits::MaxManifestFileBytes)
			{
				PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected oversized manifest (%lld bytes): %s"),
					ManifestSize, *SafeManifestPath);
			}
			continue;
		}

		TSharedPtr<FJsonObject> JsonObj;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
		if (FJsonSerializer::Deserialize(Reader, JsonObj) && JsonObj.IsValid())
		{
			FString ManifestModuleId;
			if (JsonObj->TryGetStringField(TEXT("module_id"), ManifestModuleId))
			{
				ManifestModuleId = ManifestModuleId.TrimStartAndEnd().ToLower();
				if (!ManifestModuleId.IsEmpty()
					&& ManifestModuleId.Len() <= PGXDocs::ResourceLimits::MaxMetadataCharacters
					&& FPGXEditorPathGuard::IsSafeFileName(ManifestModuleId))
				{
					ManifestRoot.ModuleId = ManifestModuleId;
				}
			}
			FString ManifestTitle;
			if (JsonObj->TryGetStringField(TEXT("title"), ManifestTitle))
			{
				ManifestTitle = ManifestTitle.TrimStartAndEnd();
				if (!ManifestTitle.IsEmpty() && ManifestTitle.Len() <= PGXDocs::ResourceLimits::MaxMetadataCharacters)
				{
					ManifestRoot.DisplayName = ManifestTitle;
				}
			}
			double OrderVal = 0.0;
			if (JsonObj->TryGetNumberField(TEXT("order"), OrderVal))
			{
				ManifestRoot.Priority = static_cast<int32>(OrderVal);
			}
		}

		AddUniqueDocRoot(MoveTemp(ManifestRoot), SeenPaths, SeenModuleIds);
	}

	// EN: Ensure base root is also registered for non-manifest docs
	// ES: Asegurar que la raiz base tambien se registre para docs sin manifest
	FDocRootInfo BaseRoot;
	BaseRoot.Path = CanonicalBase;
	BaseRoot.ModuleId = BaseModuleId;
	BaseRoot.DisplayName = BaseDisplayName;
	BaseRoot.Priority = Priority + 1;
	AddUniqueDocRoot(MoveTemp(BaseRoot), SeenPaths, SeenModuleIds);
}

void FDocRegistry::Rebuild()
{
	Clear();

	// EN: Refresh snapshot if UPGXDocsConfig is still alive (GC-safe via TWeakObjectPtr)
	// ES: Refrescar snapshot si UPGXDocsConfig sigue vivo (seguro ante GC via TWeakObjectPtr)
	if (CachedConfig.IsValid())
	{
		ConfigSnapshot = FPGXDocsConfigSnapshot::FromConfig(CachedConfig.Get());
	}

	const FString ProjectDir = NormalizeCanonicalDirectory(FPaths::ProjectDir());
	TSet<FString> SeenPaths;
	TSet<FString> SeenModuleIds;

	// 1. Project Docs root
	if (ConfigSnapshot.bIncludeProjectDocs && !ProjectDir.IsEmpty())
	{
		const FString ProjectDocsRoot = FPaths::Combine(ProjectDir, TEXT("Docs"));
		DiscoverRootAndSubManifests(ProjectDocsRoot, TEXT("docs"), TEXT("Docs"), 10, SeenPaths, SeenModuleIds);
	}

	// 2. Enabled plugins only via IPluginManager (strictly excludes disabled/non-enabled plugins)
	if (ConfigSnapshot.bIncludePluginDocs)
	{
		TArray<TSharedRef<IPlugin>> EnabledPlugins = IPluginManager::Get().GetEnabledPlugins();
		EnabledPlugins.Sort([](const TSharedRef<IPlugin>& A, const TSharedRef<IPlugin>& B)
		{
			return A->GetName() < B->GetName();
		});

		for (const TSharedRef<IPlugin>& Plugin : EnabledPlugins)
		{
			if (DocRoots.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
			{
				break;
			}
			if (!Plugin->IsEnabled())
			{
				continue;
			}

			const FString PluginDocsPath = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Docs"));
			DiscoverRootAndSubManifests(
				PluginDocsPath,
				Plugin->GetName().ToLower(),
				Plugin->GetName(),
				50,
				SeenPaths,
				SeenModuleIds);
		}
	}

	// 3. Additional roots from config
	for (const FString& RawRootPath : ConfigSnapshot.AdditionalDocRoots)
	{
		if (DocRoots.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
		{
			break;
		}
		if (RawRootPath.IsEmpty())
		{
			continue;
		}

		// EN: Reject raw traversal tokens before normalizing
		// ES: Rechazar tokens de traversal antes de normalizar
		if (RawRootPath.Contains(TEXT("..")))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected AdditionalDocRoot containing '..': %s"), *RawRootPath);
			continue;
		}

		FString ResolvedRoot = NormalizeCanonicalDirectory(RawRootPath);
		if (ResolvedRoot.IsEmpty() || !FPaths::DirectoryExists(ResolvedRoot))
		{
			continue;
		}

		// EN: If relative in config, enforce strict confinement within ProjectDir
		// ES: Si es relativa en config, exigir contencion estricta dentro de ProjectDir
		if (FPaths::IsRelative(RawRootPath) && !ProjectDir.IsEmpty())
		{
			FString SafeRelativeRoot;
			FString GuardErr;
			if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(RawRootPath, ProjectDir, SafeRelativeRoot, &GuardErr, /*bAllowEqualToRoot=*/false))
			{
				PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected unsafe AdditionalDocRoot '%s': %s"), *RawRootPath, *GuardErr);
				continue;
			}
			ResolvedRoot = SafeRelativeRoot;
		}

		const FString RootName = FPaths::GetCleanFilename(ResolvedRoot);
		DiscoverRootAndSubManifests(
			ResolvedRoot,
			RootName.ToLower(),
			RootName,
			200,
			SeenPaths,
			SeenModuleIds);
	}

	// 4. Registered IPGXDocumentationProvider instances
	RegisteredProviders.RemoveAll([](const TWeakObjectPtr<UObject>& Entry)
	{
		return !Entry.IsValid();
	});

	for (const TWeakObjectPtr<UObject>& ProviderWeak : RegisteredProviders)
	{
		if (DocRoots.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
		{
			break;
		}
		UObject* ProviderObj = ProviderWeak.Get();
		IPGXDocumentationProvider* Provider = Cast<IPGXDocumentationProvider>(ProviderObj);
		if (!Provider)
		{
			continue;
		}

		const FString ModuleName = Provider->GetDocModuleName().TrimStartAndEnd();
		const int32 Priority = Provider->GetDocPriority();
		const FString ExplicitManifest = Provider->GetManifestPath();
		const TArray<FString> ProviderRoots = Provider->GetDocRootPaths();

		for (const FString& RootPath : ProviderRoots)
		{
			if (DocRoots.Num() >= PGXDocs::ResourceLimits::MaxDocRoots)
			{
				break;
			}
			if (RootPath.IsEmpty() || RootPath.Contains(TEXT("..")))
			{
				continue;
			}

			const FString CanonicalRoot = NormalizeCanonicalDirectory(RootPath);
			if (CanonicalRoot.IsEmpty() || !FPaths::DirectoryExists(CanonicalRoot))
			{
				continue;
			}

			FString SafeManifest;
			if (!ExplicitManifest.IsEmpty())
			{
				FString Err;
				if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(ExplicitManifest, CanonicalRoot, SafeManifest, &Err))
				{
					PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Provider manifest escapes root '%s': %s"), *CanonicalRoot, *Err);
					SafeManifest.Reset();
				}
			}

			if (!SafeManifest.IsEmpty()
				&& FPaths::FileExists(SafeManifest)
				&& DiscoveredManifestCount < PGXDocs::ResourceLimits::MaxManifests)
			{
				++DiscoveredManifestCount;
				FDocRootInfo Info;
				Info.Path = CanonicalRoot;
				Info.ModuleId = ModuleName.IsEmpty() ? FPaths::GetCleanFilename(CanonicalRoot).ToLower() : ModuleName.ToLower();
				Info.DisplayName = ModuleName.IsEmpty() ? FPaths::GetCleanFilename(CanonicalRoot) : ModuleName;
				Info.ManifestPath = SafeManifest;
				Info.Priority = Priority;
				AddUniqueDocRoot(MoveTemp(Info), SeenPaths, SeenModuleIds);
			}
			else
			{
				DiscoverRootAndSubManifests(
					CanonicalRoot,
					ModuleName.IsEmpty() ? FPaths::GetCleanFilename(CanonicalRoot).ToLower() : ModuleName.ToLower(),
					ModuleName.IsEmpty() ? FPaths::GetCleanFilename(CanonicalRoot) : ModuleName,
					Priority,
					SeenPaths,
					SeenModuleIds);
			}
		}
	}

	// EN: Scan roots in priority order (manifest roots first so PathToDocId claims manifest chapters before fallback scan)
	// ES: Escanear raices por prioridad (raices con manifest primero para evitar duplicados)
	DocRoots.Sort([](const FDocRootInfo& A, const FDocRootInfo& B)
	{
		const bool bAHasManifest = !A.ManifestPath.IsEmpty();
		const bool bBHasManifest = !B.ManifestPath.IsEmpty();
		if (bAHasManifest != bBHasManifest)
		{
			return bAHasManifest;
		}
		if (A.Priority != B.Priority)
		{
			return A.Priority < B.Priority;
		}
		return A.ModuleId < B.ModuleId;
	});

	for (const FDocRootInfo& RootInfo : DocRoots)
	{
		if (DocIdToPath.Num() >= PGXDocs::ResourceLimits::MaxDocuments
			|| ScannedFilesystemEntryCount >= PGXDocs::ResourceLimits::MaxScannedFilesystemEntries)
		{
			break;
		}
		if (!RootInfo.ManifestPath.IsEmpty() && FPaths::FileExists(RootInfo.ManifestPath))
		{
			ParseManifest(RootInfo.ManifestPath, RootInfo);
		}
		ScanRoot(RootInfo);
	}

	SortTree(RootNodes);
	if (ScannedFilesystemEntryCount >= PGXDocs::ResourceLimits::MaxScannedFilesystemEntries)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Filesystem scan entry limit reached; remaining documentation was not registered"));
	}

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Registry rebuilt — %d documents across %d roots"), DocIdToPath.Num(), DocRoots.Num());
}

TSharedPtr<FDocNode> FDocRegistry::FindOrCreateRootNode(const FDocRootInfo& RootInfo, const FString& OverrideTitle, int32 OverrideOrder)
{
	for (const TSharedPtr<FDocNode>& Existing : RootNodes)
	{
		if (Existing.IsValid() && Existing->Id == RootInfo.ModuleId)
		{
			if (!OverrideTitle.IsEmpty())
			{
				Existing->Title = OverrideTitle;
			}
			if (OverrideOrder != 0)
			{
				Existing->Order = OverrideOrder;
			}
			return Existing;
		}
	}

	TSharedPtr<FDocNode> RootNode = MakeShared<FDocNode>();
	RootNode->Id = RootInfo.ModuleId;
	RootNode->Title = OverrideTitle.IsEmpty() ? RootInfo.DisplayName : OverrideTitle;
	RootNode->Order = OverrideOrder != 0 ? OverrideOrder : RootInfo.Priority;
	RootNode->bIsExpanded = true;
	RootNodes.Add(RootNode);
	return RootNode;
}

bool FDocRegistry::TryRegisterDocument(const FString& DocId, const FString& SafeAbsPath)
{
	if (DocId.IsEmpty() || DocId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters || SafeAbsPath.IsEmpty()
		|| DocIdToPath.Contains(DocId)
		|| PathToDocId.Contains(PathComparisonKey(SafeAbsPath)))
	{
		return false;
	}

	if (DocIdToPath.Num() >= PGXDocs::ResourceLimits::MaxDocuments)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Document limit reached; additional Markdown files are ignored"));
		return false;
	}

	const int64 FileSize = IFileManager::Get().FileSize(*SafeAbsPath);
	if (FileSize < 0 || FileSize > PGXDocs::ResourceLimits::MaxMarkdownFileBytes)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected Markdown outside the per-file byte limit: %s"), *SafeAbsPath);
		return false;
	}
	if (FileSize > PGXDocs::ResourceLimits::MaxRegisteredMarkdownBytes - RegisteredMarkdownBytes)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Aggregate Markdown byte limit reached; document was not registered: %s"), *SafeAbsPath);
		return false;
	}

	DocIdToPath.Add(DocId, SafeAbsPath);
	PathToDocId.Add(PathComparisonKey(SafeAbsPath), DocId);
	RegisteredMarkdownBytes += FileSize;
	return true;
}

void FDocRegistry::ScanRoot(const FDocRootInfo& RootInfo)
{
	const FString& RootPath = RootInfo.Path;
	const FString& ModuleId = RootInfo.ModuleId;

	TArray<FString> FoundFiles;
	int32 OversizedFileCount = 0;
	CollectFilesBounded(
		RootPath,
		[&](const FString& Path)
		{
			if (!Path.EndsWith(TEXT(".md"), ESearchCase::IgnoreCase))
			{
				return false;
			}
			const int64 FileSize = IFileManager::Get().FileSize(*Path);
			if (FileSize < 0 || FileSize > PGXDocs::ResourceLimits::MaxMarkdownFileBytes)
			{
				++OversizedFileCount;
				return false;
			}
			return true;
		},
		PGXDocs::ResourceLimits::MaxDocuments - DocIdToPath.Num(),
		ScannedFilesystemEntryCount,
		FoundFiles);
	FoundFiles.Sort();
	if (OversizedFileCount > 0)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected %d Markdown files outside the per-file byte limit under %s"),
			OversizedFileCount, *RootPath);
	}

	TSharedPtr<FDocNode> RootNode;
	TMap<FString, TSharedPtr<FDocNode>> FolderNodes;

	for (const FString& FilePath : FoundFiles)
	{
		FString SafeAbsPath;
		if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(FilePath, RootPath, SafeAbsPath))
		{
			continue;
		}

		if (ShouldExclude(SafeAbsPath))
		{
			continue;
		}

		const FString PathKey = PathComparisonKey(SafeAbsPath);
		if (PathToDocId.Contains(PathKey))
		{
			// EN: Already registered by a manifest / ES: Ya registrado por un manifest
			continue;
		}

		FString RelativePath = SafeAbsPath;
		const FString RootPrefix = RootPath.EndsWith(TEXT("/")) ? RootPath : (RootPath + TEXT("/"));
		if (RelativePath.StartsWith(RootPrefix))
		{
			RelativePath.RightChopInline(RootPrefix.Len());
		}
		else
		{
			FPaths::MakePathRelativeTo(RelativePath, *RootPrefix);
			RelativePath.ReplaceInline(TEXT("\\"), TEXT("/"));
		}

		FString DocIdPath = RelativePath;
		if (DocIdPath.EndsWith(TEXT(".md"), ESearchCase::IgnoreCase))
		{
			DocIdPath.LeftChopInline(3);
		}
		const FString DocId = FString::Printf(TEXT("%s/%s"), *ModuleId, *DocIdPath);

		if (DocIdToPath.Contains(DocId))
		{
			continue;
		}

		if (!TryRegisterDocument(DocId, SafeAbsPath))
		{
			continue;
		}

		if (!RootNode.IsValid())
		{
			RootNode = FindOrCreateRootNode(RootInfo);
		}

		TArray<FString> PathParts;
		RelativePath.ParseIntoArray(PathParts, TEXT("/"));

		TSharedPtr<FDocNode> ParentNode = RootNode;
		FString CurrentPath = ModuleId;
		for (int32 i = 0; i < PathParts.Num() - 1; ++i)
		{
			CurrentPath = FString::Printf(TEXT("%s/%s"), *CurrentPath, *PathParts[i]);

			if (TSharedPtr<FDocNode>* ExistingFolder = FolderNodes.Find(CurrentPath))
			{
				ParentNode = *ExistingFolder;
			}
			else
			{
				TSharedPtr<FDocNode> FolderNode = MakeShared<FDocNode>();
				FolderNode->Id = CurrentPath;
				FolderNode->Title = PathParts[i];
				ParentNode->Children.Add(FolderNode);
				FolderNodes.Add(CurrentPath, FolderNode);
				ParentNode = FolderNode;
			}
		}

		TSharedPtr<FDocNode> LeafNode = MakeShared<FDocNode>();
		LeafNode->Id = DocId;
		LeafNode->DocId = DocId;
		LeafNode->Title = BuildCleanTitleFromFilename(SafeAbsPath, LeafNode->Order);

		ParentNode->Children.Add(LeafNode);
	}
}

void FDocRegistry::ParseManifest(const FString& ManifestPath, const FDocRootInfo& RootInfo)
{
	FString JsonStr;
	int64 ManifestSize = INDEX_NONE;
	if (!PGXDocs::ResourceLimits::TryLoadTextFile(
		ManifestPath,
		PGXDocs::ResourceLimits::MaxManifestFileBytes,
		JsonStr,
		&ManifestSize))
	{
		if (ManifestSize > PGXDocs::ResourceLimits::MaxManifestFileBytes)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected oversized manifest (%lld bytes): %s"), ManifestSize, *ManifestPath);
		}
		return;
	}

	TSharedPtr<FJsonObject> JsonObj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
	if (!FJsonSerializer::Deserialize(Reader, JsonObj) || !JsonObj.IsValid())
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Failed to parse manifest: %s"), *ManifestPath);
		return;
	}

	FString ManifestModuleId;
	if (!JsonObj->TryGetStringField(TEXT("module_id"), ManifestModuleId))
	{
		ManifestModuleId = RootInfo.ModuleId;
	}
	ManifestModuleId = ManifestModuleId.TrimStartAndEnd().ToLower();

	if (ManifestModuleId.IsEmpty()
		|| ManifestModuleId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
		|| !FPGXEditorPathGuard::IsSafeFileName(ManifestModuleId))
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Manifest '%s' has invalid or empty module_id"), *ManifestPath);
		return;
	}

	FString ManifestTitle;
	JsonObj->TryGetStringField(TEXT("title"), ManifestTitle);
	ManifestTitle = ManifestTitle.TrimStartAndEnd();
	if (ManifestTitle.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Manifest title exceeds the metadata limit: %s"), *ManifestPath);
		return;
	}

	int32 ManifestOrder = RootInfo.Priority;
	double OrderNumber = 0.0;
	if (JsonObj->TryGetNumberField(TEXT("order"), OrderNumber))
	{
		ManifestOrder = static_cast<int32>(OrderNumber);
	}

	TArray<FString> ManifestTags;
	const TArray<TSharedPtr<FJsonValue>>* ManifestTagsArr = nullptr;
	if (JsonObj->TryGetArrayField(TEXT("tags"), ManifestTagsArr) && ManifestTagsArr)
	{
		if (ManifestTagsArr->Num() > PGXDocs::ResourceLimits::MaxTagsPerDocument)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Manifest tag count exceeds the limit: %s"), *ManifestPath);
			return;
		}
		for (const TSharedPtr<FJsonValue>& TagVal : *ManifestTagsArr)
		{
			FString TagStr;
			if (TagVal.IsValid() && TagVal->TryGetString(TagStr))
			{
				TagStr = TagStr.TrimStartAndEnd();
				if (TagStr.Len() > PGXDocs::ResourceLimits::MaxTagCharacters)
				{
					PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Manifest tag exceeds the character limit: %s"), *ManifestPath);
					return;
				}
				if (!TagStr.IsEmpty())
				{
					ManifestTags.AddUnique(TagStr);
				}
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Chapters = nullptr;
	if (!JsonObj->TryGetArrayField(TEXT("chapters"), Chapters) || !Chapters)
	{
		return;
	}
	if (Chapters->Num() > PGXDocs::ResourceLimits::MaxChaptersPerManifest)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Manifest chapter count exceeds the limit: %s"), *ManifestPath);
		return;
	}

	FDocRootInfo EffectiveRootInfo = RootInfo;
	EffectiveRootInfo.ModuleId = ManifestModuleId;
	TSharedPtr<FDocNode> RootNode;
	TMap<FString, TSharedPtr<FDocNode>> FolderNodes;

	int32 ChapterIndex = 0;
	for (const TSharedPtr<FJsonValue>& ChapterVal : *Chapters)
	{
		if (DocIdToPath.Num() >= PGXDocs::ResourceLimits::MaxDocuments)
		{
			break;
		}
		++ChapterIndex;
		if (!ChapterVal.IsValid())
		{
			continue;
		}
		const TSharedPtr<FJsonObject>* ChapterPtr = nullptr;
		if (!ChapterVal->TryGetObject(ChapterPtr) || !ChapterPtr || !(*ChapterPtr).IsValid())
		{
			continue;
		}
		const TSharedPtr<FJsonObject>& Chapter = *ChapterPtr;

		FString ChapterId;
		FString ChapterFile;
		if (!Chapter->TryGetStringField(TEXT("id"), ChapterId) || !Chapter->TryGetStringField(TEXT("file"), ChapterFile))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Skipping manifest chapter with missing id/file in %s"), *ManifestPath);
			continue;
		}

		ChapterId = ChapterId.TrimStartAndEnd();
		ChapterFile = ChapterFile.TrimStartAndEnd();
		if (ChapterId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
			|| ChapterFile.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Skipping manifest chapter with oversized id/file in %s"), *ManifestPath);
			continue;
		}

		FString CleanChapterId;
		FString GuardErr;
		if (!FPGXEditorPathGuard::SanitizeRelativeSubPath(ChapterId, CleanChapterId, &GuardErr))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected unsafe chapter id '%s' in %s: %s"), *ChapterId, *ManifestPath, *GuardErr);
			continue;
		}

		if (!ChapterFile.EndsWith(TEXT(".md"), ESearchCase::IgnoreCase))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected non-markdown chapter file '%s' in %s"), *ChapterFile, *ManifestPath);
			continue;
		}

		// EN: Confine manifest file path strictly inside RootInfo.Path
		// ES: Confinar ruta de archivo del manifest estrictamente dentro de RootInfo.Path
		FString SafeFilePath;
		if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(ChapterFile, RootInfo.Path, SafeFilePath, &GuardErr))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Blocked path traversal in manifest '%s' for file '%s': %s"),
				*ManifestPath, *ChapterFile, *GuardErr);
			continue;
		}

		if (!FPaths::FileExists(SafeFilePath) || ShouldExclude(SafeFilePath))
		{
			continue;
		}

		const FString DocId = FString::Printf(TEXT("%s/%s"), *ManifestModuleId, *CleanChapterId);
		const FString PathKey = PathComparisonKey(SafeFilePath);

		if (DocIdToPath.Contains(DocId) || PathToDocId.Contains(PathKey))
		{
			continue;
		}

		int32 ChapterOrder = ChapterIndex;
		double ChapterOrderNum = 0.0;
		if (Chapter->TryGetNumberField(TEXT("order"), ChapterOrderNum))
		{
			ChapterOrder = static_cast<int32>(ChapterOrderNum);
		}

		FString ChapterTitle;
		if (!Chapter->TryGetStringField(TEXT("title"), ChapterTitle) || ChapterTitle.TrimStartAndEnd().IsEmpty())
		{
			int32 UnusedOrder = ChapterOrder;
			ChapterTitle = BuildCleanTitleFromFilename(SafeFilePath, UnusedOrder);
		}
		else
		{
			ChapterTitle = ChapterTitle.TrimStartAndEnd();
		}
		if (ChapterTitle.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Skipping chapter with oversized title in %s"), *ManifestPath);
			continue;
		}

		FDocEntryMeta Meta;
		Meta.Title = ChapterTitle;
		Meta.Order = ChapterOrder;
		Meta.Tags = ManifestTags;

		const TArray<TSharedPtr<FJsonValue>>* ChapterTagsArr = nullptr;
		if (Chapter->TryGetArrayField(TEXT("tags"), ChapterTagsArr) && ChapterTagsArr)
		{
			if (ChapterTagsArr->Num() > PGXDocs::ResourceLimits::MaxTagsPerDocument)
			{
				PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Skipping chapter with excessive tags in %s"), *ManifestPath);
				continue;
			}
			bool bTagsValid = true;
			for (const TSharedPtr<FJsonValue>& TagVal : *ChapterTagsArr)
			{
				FString TagStr;
				if (TagVal.IsValid() && TagVal->TryGetString(TagStr))
				{
					TagStr = TagStr.TrimStartAndEnd();
					if (TagStr.Len() > PGXDocs::ResourceLimits::MaxTagCharacters)
					{
						bTagsValid = false;
						break;
					}
					if (!TagStr.IsEmpty())
					{
						Meta.Tags.AddUnique(TagStr);
						if (Meta.Tags.Num() > PGXDocs::ResourceLimits::MaxTagsPerDocument)
						{
							bTagsValid = false;
							break;
						}
					}
				}
			}
			if (!bTagsValid)
			{
				PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Skipping chapter with invalid tag metadata in %s"), *ManifestPath);
				continue;
			}
		}

		if (!TryRegisterDocument(DocId, SafeFilePath))
		{
			continue;
		}

		DocMetadata.Add(DocId, Meta);

		if (!RootNode.IsValid())
		{
			RootNode = FindOrCreateRootNode(EffectiveRootInfo, ManifestTitle, ManifestOrder);
			RootNode->Tags = ManifestTags;
		}

		TArray<FString> ChapterIdParts;
		CleanChapterId.ParseIntoArray(ChapterIdParts, TEXT("/"));
		TSharedPtr<FDocNode> ParentNode = RootNode;
		FString CurrentFolderId = ManifestModuleId;

		for (int32 i = 0; i < ChapterIdParts.Num() - 1; ++i)
		{
			CurrentFolderId = FString::Printf(TEXT("%s/%s"), *CurrentFolderId, *ChapterIdParts[i]);
			if (TSharedPtr<FDocNode>* ExistingFolder = FolderNodes.Find(CurrentFolderId))
			{
				ParentNode = *ExistingFolder;
			}
			else
			{
				TSharedPtr<FDocNode> FolderNode = MakeShared<FDocNode>();
				FolderNode->Id = CurrentFolderId;
				FolderNode->Title = ChapterIdParts[i];
				ParentNode->Children.Add(FolderNode);
				FolderNodes.Add(CurrentFolderId, FolderNode);
				ParentNode = FolderNode;
			}
		}

		TSharedPtr<FDocNode> LeafNode = MakeShared<FDocNode>();
		LeafNode->Id = DocId;
		LeafNode->DocId = DocId;
		LeafNode->Title = Meta.Title;
		LeafNode->Order = Meta.Order;
		LeafNode->Tags = Meta.Tags;
		ParentNode->Children.Add(LeafNode);
	}
}

FString FDocRegistry::ResolveDocId(const FString& DocId) const
{
	const FString* Path = DocIdToPath.Find(DocId);
	return Path ? *Path : FString();
}

FString FDocRegistry::GetDocIdForPath(const FString& AbsPath) const
{
	const FString NormalizedPath = NormalizeCanonicalFile(AbsPath);
	if (NormalizedPath.IsEmpty())
	{
		return FString();
	}
	const FString* DocId = PathToDocId.Find(PathComparisonKey(NormalizedPath));
	return DocId ? *DocId : FString();
}

bool FDocRegistry::TryGetDocMetadata(const FString& DocId, FDocEntryMeta& OutMetadata) const
{
	if (const FDocEntryMeta* Found = DocMetadata.Find(DocId))
	{
		OutMetadata = *Found;
		return true;
	}
	return false;
}

bool FDocRegistry::IsPathUnderAnyRoot(const FString& CandidatePath, FString& OutNormalizedPath, FString* OutError) const
{
	for (const FDocRootInfo& Root : DocRoots)
	{
		if (FPGXEditorPathGuard::IsPathStrictlyUnderRoot(CandidatePath, Root.Path, OutNormalizedPath, nullptr))
		{
			return true;
		}
	}

	if (OutError)
	{
		*OutError = FString::Printf(TEXT("Path '%s' is outside all configured documentation roots."), *CandidatePath);
	}
	return false;
}

TArray<FString> FDocRegistry::GetAllDocIds() const
{
	TArray<FString> Result;
	DocIdToPath.GetKeys(Result);
	return Result;
}

void FDocRegistry::ReloadDocument(const FString& AbsPath)
{
	const FString NormalizedPath = NormalizeCanonicalFile(AbsPath);
	const FString PathKey = PathComparisonKey(NormalizedPath);
	if (!PathToDocId.Contains(PathKey) || !FPaths::FileExists(NormalizedPath))
	{
		Rebuild();
	}
}

bool FDocRegistry::ShouldExclude(const FString& FilePath) const
{
	const FString NormalizedFile = NormalizeCanonicalFile(FilePath);
	if (NormalizedFile.IsEmpty())
	{
		return true;
	}

	const FString FileName = FPaths::GetCleanFilename(NormalizedFile);

	// EN: Optional language filtering (only affects explicit .en.md / .es.md suffixes)
	// ES: Filtrado opcional de idioma (solo afecta sufijos explicitos .en.md / .es.md)
	if (ConfigSnapshot.PreferredLanguage == EPGXDocsLanguage::English && FileName.EndsWith(TEXT(".es.md"), ESearchCase::IgnoreCase))
	{
		return true;
	}
	if (ConfigSnapshot.PreferredLanguage == EPGXDocsLanguage::Spanish && FileName.EndsWith(TEXT(".en.md"), ESearchCase::IgnoreCase))
	{
		return true;
	}

	for (const FString& Pattern : ConfigSnapshot.ExcludePatterns)
	{
		if (!Pattern.IsEmpty() && FileName.MatchesWildcard(Pattern))
		{
			return true;
		}
	}

	// EN: Segment-boundary folder exclusion check / ES: Verificacion de exclusion por limite de segmento
	for (const FString& RawExcludedFolder : ConfigSnapshot.ExcludedFolders)
	{
		const FString NormExcluded = NormalizeCanonicalDirectory(RawExcludedFolder);
		if (NormExcluded.IsEmpty())
		{
			continue;
		}

#if PLATFORM_WINDOWS
		const ESearchCase::Type CompareCase = ESearchCase::IgnoreCase;
#else
		const ESearchCase::Type CompareCase = ESearchCase::CaseSensitive;
#endif
		const FString Prefix = NormExcluded.EndsWith(TEXT("/")) ? NormExcluded : (NormExcluded + TEXT("/"));
		if (NormalizedFile.Equals(NormExcluded, CompareCase) || NormalizedFile.StartsWith(Prefix, CompareCase))
		{
			return true;
		}
	}

	return false;
}

void FDocRegistry::SortTree(TArray<TSharedPtr<FDocNode>>& Nodes)
{
	Nodes.Sort([](const TSharedPtr<FDocNode>& A, const TSharedPtr<FDocNode>& B)
	{
		const bool bAIsFolder = A->DocId.IsEmpty();
		const bool bBIsFolder = B->DocId.IsEmpty();
		if (bAIsFolder != bBIsFolder)
		{
			return bAIsFolder;
		}
		if (A->Order != B->Order)
		{
			return A->Order < B->Order;
		}
		return A->Title < B->Title;
	});

	for (TSharedPtr<FDocNode>& Node : Nodes)
	{
		if (Node.IsValid() && Node->Children.Num() > 0)
		{
			SortTree(Node->Children);
		}
	}
}

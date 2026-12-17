// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocRegistry.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocsModule.h"
#include "PGXDocsConfig.h"
#include "IPGXDocumentationProvider.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr int64 MaxManifestBytes = 1024 * 1024;
	constexpr int32 MaxManifestChapters = 1024;
	constexpr int32 MaxChapterIdUtf8Bytes = 1024;
	constexpr int32 MaxChapterIdSegments = 64;

	bool LoadBoundedManifest(const FString& ManifestPath, FString& OutJson, FString& OutError)
	{
		OutJson.Reset();
		OutError.Reset();

		TUniquePtr<FArchive> ManifestReader(IFileManager::Get().CreateFileReader(*ManifestPath));
		if (!ManifestReader)
		{
			OutError = TEXT("Manifest file could not be opened.");
			return false;
		}

		const int64 ManifestBytes = ManifestReader->TotalSize();
		if (ManifestBytes < 0)
		{
			OutError = TEXT("Manifest file size could not be determined.");
			return false;
		}
		if (ManifestBytes > MaxManifestBytes)
		{
			OutError = FString::Printf(
				TEXT("Manifest is %lld bytes; the maximum is %lld bytes."),
				ManifestBytes,
				MaxManifestBytes);
			return false;
		}
		if (!FFileHelper::LoadFileToString(OutJson, *ManifestReader))
		{
			OutError = TEXT("Manifest file could not be read.");
			return false;
		}

		return true;
	}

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
	const FString CanonicalBase = NormalizeCanonicalDirectory(BaseDocsDir);
	if (CanonicalBase.IsEmpty() || !FPaths::DirectoryExists(CanonicalBase))
	{
		return;
	}

	// EN: Discover any module.manifest.json beneath BaseDocsDir (e.g. Docs/Sample/module.manifest.json)
	// ES: Descubrir cualquier module.manifest.json bajo BaseDocsDir (p. ej. Docs/Sample/module.manifest.json)
	TArray<FString> FoundManifests;
	IFileManager::Get().FindFilesRecursive(FoundManifests, *CanonicalBase, TEXT("module.manifest.json"), true, false);
	FoundManifests.Sort();

	for (const FString& ManifestFile : FoundManifests)
	{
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
		FString ManifestLoadError;
		if (LoadBoundedManifest(SafeManifestPath, JsonStr, ManifestLoadError))
		{
			TSharedPtr<FJsonObject> JsonObj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			if (FJsonSerializer::Deserialize(Reader, JsonObj) && JsonObj.IsValid())
			{
				FString ManifestModuleId;
				if (JsonObj->TryGetStringField(TEXT("module_id"), ManifestModuleId))
				{
					ManifestModuleId = ManifestModuleId.TrimStartAndEnd().ToLower();
					if (!ManifestModuleId.IsEmpty() && FPGXEditorPathGuard::IsSafeFileName(ManifestModuleId))
					{
						ManifestRoot.ModuleId = ManifestModuleId;
					}
				}
				FString ManifestTitle;
				if (JsonObj->TryGetStringField(TEXT("title"), ManifestTitle) && !ManifestTitle.TrimStartAndEnd().IsEmpty())
				{
					ManifestRoot.DisplayName = ManifestTitle.TrimStartAndEnd();
				}
				double OrderVal = 0.0;
				if (JsonObj->TryGetNumberField(TEXT("order"), OrderVal))
				{
					ManifestRoot.Priority = static_cast<int32>(OrderVal);
				}
			}
		}
		else
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected manifest '%s': %s"), *SafeManifestPath, *ManifestLoadError);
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

			if (!SafeManifest.IsEmpty() && FPaths::FileExists(SafeManifest))
			{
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
		if (!RootInfo.ManifestPath.IsEmpty() && FPaths::FileExists(RootInfo.ManifestPath))
		{
			ParseManifest(RootInfo.ManifestPath, RootInfo);
		}
		ScanRoot(RootInfo);
	}

	SortTree(RootNodes);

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

void FDocRegistry::ScanRoot(const FDocRootInfo& RootInfo)
{
	const FString& RootPath = RootInfo.Path;
	const FString& ModuleId = RootInfo.ModuleId;

	TArray<FString> FoundFiles;
	IFileManager::Get().FindFilesRecursive(FoundFiles, *RootPath, TEXT("*.md"), true, false);
	FoundFiles.Sort();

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

		DocIdToPath.Add(DocId, SafeAbsPath);
		PathToDocId.Add(PathKey, DocId);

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
	FString ManifestLoadError;
	if (!LoadBoundedManifest(ManifestPath, JsonStr, ManifestLoadError))
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected manifest '%s': %s"), *ManifestPath, *ManifestLoadError);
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

	if (ManifestModuleId.IsEmpty() || !FPGXEditorPathGuard::IsSafeFileName(ManifestModuleId))
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Manifest '%s' has invalid or empty module_id"), *ManifestPath);
		return;
	}

	FString ManifestTitle;
	JsonObj->TryGetStringField(TEXT("title"), ManifestTitle);
	ManifestTitle = ManifestTitle.TrimStartAndEnd();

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
		for (const TSharedPtr<FJsonValue>& TagVal : *ManifestTagsArr)
		{
			FString TagStr;
			if (TagVal.IsValid() && TagVal->TryGetString(TagStr))
			{
				TagStr = TagStr.TrimStartAndEnd();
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
	if (Chapters->Num() > MaxManifestChapters)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Manifest '%s' has %d chapters; the maximum is %d"),
			*ManifestPath, Chapters->Num(), MaxManifestChapters);
		return;
	}

	FDocRootInfo EffectiveRootInfo = RootInfo;
	EffectiveRootInfo.ModuleId = ManifestModuleId;
	TSharedPtr<FDocNode> RootNode;
	TMap<FString, TSharedPtr<FDocNode>> FolderNodes;

	int32 ChapterIndex = 0;
	for (const TSharedPtr<FJsonValue>& ChapterVal : *Chapters)
	{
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
		const FTCHARToUTF8 ChapterIdUtf8(*ChapterId);
		if (ChapterIdUtf8.Length() > MaxChapterIdUtf8Bytes)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected chapter id in %s because it exceeds %d UTF-8 bytes"),
				*ManifestPath, MaxChapterIdUtf8Bytes);
			continue;
		}

		FString CleanChapterId;
		FString GuardErr;
		if (!FPGXEditorPathGuard::SanitizeRelativeSubPath(ChapterId, CleanChapterId, &GuardErr))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected unsafe chapter id '%s' in %s: %s"), *ChapterId, *ManifestPath, *GuardErr);
			continue;
		}

		TArray<FString> ChapterIdParts;
		CleanChapterId.ParseIntoArray(ChapterIdParts, TEXT("/"));
		if (ChapterIdParts.Num() > MaxChapterIdSegments)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected chapter id '%s' in %s because it has %d segments; the maximum is %d"),
				*ChapterId, *ManifestPath, ChapterIdParts.Num(), MaxChapterIdSegments);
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

		DocIdToPath.Add(DocId, SafeFilePath);
		PathToDocId.Add(PathKey, DocId);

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

		FDocEntryMeta Meta;
		Meta.Title = ChapterTitle;
		Meta.Order = ChapterOrder;
		Meta.Tags = ManifestTags;

		const TArray<TSharedPtr<FJsonValue>>* ChapterTagsArr = nullptr;
		if (Chapter->TryGetArrayField(TEXT("tags"), ChapterTagsArr) && ChapterTagsArr)
		{
			for (const TSharedPtr<FJsonValue>& TagVal : *ChapterTagsArr)
			{
				FString TagStr;
				if (TagVal.IsValid() && TagVal->TryGetString(TagStr))
				{
					TagStr = TagStr.TrimStartAndEnd();
					if (!TagStr.IsEmpty())
					{
						Meta.Tags.AddUnique(TagStr);
					}
				}
			}
		}

		DocMetadata.Add(DocId, Meta);

		if (!RootNode.IsValid())
		{
			RootNode = FindOrCreateRootNode(EffectiveRootInfo, ManifestTitle, ManifestOrder);
			RootNode->Tags = ManifestTags;
		}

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
	TArray<TArray<TSharedPtr<FDocNode>>*> PendingNodeArrays;
	PendingNodeArrays.Add(&Nodes);

	while (!PendingNodeArrays.IsEmpty())
	{
		TArray<TSharedPtr<FDocNode>>* CurrentNodes = PendingNodeArrays.Pop(EAllowShrinking::No);
		CurrentNodes->Sort([](const TSharedPtr<FDocNode>& A, const TSharedPtr<FDocNode>& B)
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

		for (TSharedPtr<FDocNode>& Node : *CurrentNodes)
		{
			if (Node.IsValid() && Node->Children.Num() > 0)
			{
				PendingNodeArrays.Add(&Node->Children);
			}
		}
	}
}

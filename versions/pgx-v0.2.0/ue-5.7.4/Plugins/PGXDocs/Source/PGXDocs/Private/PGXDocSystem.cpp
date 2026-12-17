// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocSystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocsModule.h"
#include "PGXDocsConfig.h"
#include "PGXDocsResourceLimits.h"
#include "PGXDocsSettings.h"
#include "Utils/PGXConfigResolution.h"
#include "Utils/PGXEditorPathGuard.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

// EN: md4c C library (extern "C" for C++ linkage) / ES: Libreria C md4c (extern "C" para linkaje C++)
extern "C"
{
#include "md4c.h"
#include "md4c-html.h"
#include "entity.h"
}

namespace
{
	static constexpr int32 MaxMarkdownUtf8Bytes = static_cast<int32>(PGXDocs::ResourceLimits::MaxMarkdownFileBytes);
	static constexpr int32 MaxMarkdownNestingDepth = 64;

	bool ReserveMarkdownReadBudget(const FString& FilePath, int64& InOutUsedBytes)
	{
		const int64 FileSize = IFileManager::Get().FileSize(*FilePath);
		if (FileSize < 0 || FileSize > PGXDocs::ResourceLimits::MaxMarkdownFileBytes)
		{
			return false;
		}
		if (FileSize > PGXDocs::ResourceLimits::MaxRegisteredMarkdownBytes - InOutUsedBytes)
		{
			return false;
		}
		InOutUsedBytes += FileSize;
		return true;
	}

	FString EscapeHtmlString(const FString& Input)
	{
		FString Out;
		Out.Reserve(Input.Len() + 16);
		for (const TCHAR Ch : Input)
		{
			switch (Ch)
			{
			case TEXT('&'):  Out.Append(TEXT("&amp;")); break;
			case TEXT('<'):  Out.Append(TEXT("&lt;")); break;
			case TEXT('>'):  Out.Append(TEXT("&gt;")); break;
			case TEXT('"'):  Out.Append(TEXT("&quot;")); break;
			case TEXT('\''): Out.Append(TEXT("&#39;")); break;
			default:         Out.AppendChar(Ch); break;
			}
		}
		return Out;
	}

	FString TruncateSafeForFallback(const FString& Input, int32 MaxUtf8Bytes)
	{
		if (Input.IsEmpty())
		{
			return Input;
		}

		// EN: Truncate char count conservatively so UTF-8 fits and never split a UTF-16 surrogate pair
		// ES: Truncar de forma segura sin partir nunca un par subrogado UTF-16
		int32 SafeLen = FMath::Min(Input.Len(), MaxUtf8Bytes);
		FString Candidate = Input.Left(SafeLen);
		while (Candidate.Len() > 0)
		{
			if ((static_cast<uint32>(Candidate[Candidate.Len() - 1]) & 0xFC00u) == 0xD800u)
			{
				Candidate.LeftChopInline(1);
			}
			const FTCHARToUTF8 Utf8(*Candidate);
			if (Utf8.Length() <= MaxUtf8Bytes)
			{
				break;
			}
			const int32 Step = FMath::Max(1, Candidate.Len() / 8);
			Candidate.LeftChopInline(FMath::Min(Step, Candidate.Len()));
			if (Candidate.Len() > 0 && (static_cast<uint32>(Candidate[Candidate.Len() - 1]) & 0xFC00u) == 0xD800u)
			{
				Candidate.LeftChopInline(1);
			}
		}
		return Candidate;
	}

	int32 EstimateMaxBlockquoteNesting(const FString& Markdown)
	{
		int32 MaxDepth = 0;
		int32 CurrentDepth = 0;
		bool bAtLineStart = true;

		for (int32 i = 0; i < Markdown.Len(); ++i)
		{
			const TCHAR Ch = Markdown[i];
			if (Ch == TEXT('\n') || Ch == TEXT('\r'))
			{
				MaxDepth = FMath::Max(MaxDepth, CurrentDepth);
				CurrentDepth = 0;
				bAtLineStart = true;
				continue;
			}

			if (bAtLineStart)
			{
				if (Ch == TEXT('>'))
				{
					++CurrentDepth;
				}
				else if (Ch != TEXT(' ') && Ch != TEXT('\t'))
				{
					bAtLineStart = false;
				}
			}
		}
		return FMath::Max(MaxDepth, CurrentDepth);
	}

	void AppendCodepointAsTChar(uint32 Codepoint, FString& Out)
	{
		if (Codepoint == 0 || Codepoint > 0x10FFFF || (Codepoint >= 0xD800 && Codepoint <= 0xDFFF))
		{
			Out.AppendChar(TCHAR(0xFFFD));
			return;
		}

		char Utf8[4];
		int32 Len = 0;
		if (Codepoint <= 0x7F)
		{
			Utf8[0] = static_cast<char>(Codepoint);
			Len = 1;
		}
		else if (Codepoint <= 0x7FF)
		{
			Utf8[0] = static_cast<char>(0xC0 | ((Codepoint >> 6) & 0x1F));
			Utf8[1] = static_cast<char>(0x80 | (Codepoint & 0x3F));
			Len = 2;
		}
		else if (Codepoint <= 0xFFFF)
		{
			Utf8[0] = static_cast<char>(0xE0 | ((Codepoint >> 12) & 0x0F));
			Utf8[1] = static_cast<char>(0x80 | ((Codepoint >> 6) & 0x3F));
			Utf8[2] = static_cast<char>(0x80 | (Codepoint & 0x3F));
			Len = 3;
		}
		else
		{
			Utf8[0] = static_cast<char>(0xF0 | ((Codepoint >> 18) & 0x07));
			Utf8[1] = static_cast<char>(0x80 | ((Codepoint >> 12) & 0x3F));
			Utf8[2] = static_cast<char>(0x80 | ((Codepoint >> 6) & 0x3F));
			Utf8[3] = static_cast<char>(0x80 | (Codepoint & 0x3F));
			Len = 4;
		}

		const FUTF8ToTCHAR Converter(Utf8, Len);
		Out.Append(Converter.Get(), Converter.Length());
	}

	void AppendDecodedEntity(const MD_CHAR* Text, MD_SIZE Size, FString& Out)
	{
		if (!Text || Size == 0)
		{
			return;
		}

		if (Size > 3 && Text[0] == '&' && Text[Size - 1] == ';')
		{
			if (Text[1] == '#')
			{
				uint32 Codepoint = 0;
				bool bValidDigits = false;
				if (Size > 4 && (Text[2] == 'x' || Text[2] == 'X'))
				{
					bValidDigits = true;
					for (MD_SIZE i = 3; i < Size - 1; ++i)
					{
						const char C = Text[i];
						uint32 Digit = 0;
						if (C >= '0' && C <= '9') Digit = static_cast<uint32>(C - '0');
						else if (C >= 'a' && C <= 'f') Digit = static_cast<uint32>(C - 'a' + 10);
						else if (C >= 'A' && C <= 'F') Digit = static_cast<uint32>(C - 'A' + 10);
						else { bValidDigits = false; break; }
						if (Codepoint > 0x10FFFF) { Codepoint = 0xFFFD; break; }
						Codepoint = (Codepoint << 4) | Digit;
					}
				}
				else
				{
					bValidDigits = true;
					for (MD_SIZE i = 2; i < Size - 1; ++i)
					{
						const char C = Text[i];
						if (C < '0' || C > '9') { bValidDigits = false; break; }
						if (Codepoint > 0x10FFFF) { Codepoint = 0xFFFD; break; }
						Codepoint = Codepoint * 10 + static_cast<uint32>(C - '0');
					}
				}

				if (bValidDigits)
				{
					AppendCodepointAsTChar(Codepoint, Out);
					return;
				}
			}
			else
			{
				if (const ENTITY* Ent = entity_lookup(Text, static_cast<size_t>(Size)))
				{
					AppendCodepointAsTChar(Ent->codepoints[0], Out);
					if (Ent->codepoints[1] != 0)
					{
						AppendCodepointAsTChar(Ent->codepoints[1], Out);
					}
					return;
				}
			}
		}

		const FUTF8ToTCHAR Converter(Text, static_cast<int32>(Size));
		Out.Append(Converter.Get(), Converter.Length());
	}

	struct FMd4cContext
	{
		FString* OutputString;
	};

	void Md4cCallback(const MD_CHAR* Text, MD_SIZE Size, void* UserData)
	{
		FMd4cContext* Ctx = static_cast<FMd4cContext*>(UserData);
		if (Ctx && Ctx->OutputString && Size > 0)
		{
			const FUTF8ToTCHAR Converter(Text, static_cast<int32>(Size));
			Ctx->OutputString->Append(Converter.Get(), Converter.Length());
		}
	}

#if PLATFORM_WINDOWS
	int MdHtmlWithStackGuard(const char* Data, MD_SIZE Size, void (*Callback)(const MD_CHAR*, MD_SIZE, void*), void* UserData, unsigned ParseFlags, unsigned RenderFlags)
	{
		int Result = -1;
		__try
		{
			Result = md_html(Data, Size, Callback, UserData, ParseFlags, RenderFlags);
		}
		__except (GetExceptionCode() == EXCEPTION_STACK_OVERFLOW ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
		{
			_resetstkoflw();
			Result = -2;
		}
		return Result;
	}
#endif

	FString MakeHeadingAnchorSlug(const FString& HeadingText)
	{
		FString Slug;
		Slug.Reserve(HeadingText.Len());
		bool bPrevDash = false;
		for (const TCHAR Ch : HeadingText)
		{
			if (FChar::IsAlnum(Ch))
			{
				Slug.AppendChar(FChar::ToLower(Ch));
				bPrevDash = false;
			}
			else if ((FChar::IsWhitespace(Ch) || Ch == TEXT('-') || Ch == TEXT('_')) && !bPrevDash && !Slug.IsEmpty())
			{
				Slug.AppendChar(TEXT('-'));
				bPrevDash = true;
			}
		}
		while (Slug.EndsWith(TEXT("-")))
		{
			Slug.LeftChopInline(1);
		}
		return Slug;
	}
}

FDocSystem& FDocSystem::Get()
{
	static FDocSystem Instance;
	return Instance;
}

const UPGXDocsConfig* FDocSystem::GetActiveConfig() const
{
	return CachedConfig.IsValid() ? CachedConfig.Get() : nullptr;
}

void FDocSystem::RegisterProvider(UObject* Provider)
{
	Registry.RegisterProvider(Provider);
	if (bIsInitialized)
	{
		RebuildRegistry();
	}
}

void FDocSystem::UnregisterProvider(UObject* Provider)
{
	Registry.UnregisterProvider(Provider);
	if (bIsInitialized)
	{
		RebuildRegistry();
	}
}

void FDocSystem::Initialize(const UPGXDocsConfig* Config)
{
	if (bIsInitialized)
	{
		return;
	}

	const UPGXDocsSettings* Settings = UPGXDocsSettings::Get();
	if (!IsValid(Config) && Settings)
	{
		Config = PGX::ResolveSingleConfig<UPGXDocsConfig>(Settings->ActiveConfig, TEXT("Docs"));
	}

	CachedConfig = Config;
	ConfigSnapshot = FPGXDocsConfigSnapshot::FromConfig(Config);

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: System initializing..."));

	// EN: Initialize registry — scans all doc roots / ES: Inicializar registry — escanea todas las raices de docs
	Registry.Initialize(Config);

	// EN: Validate and cache the index path while UObjects are alive
	// ES: Validar y cachear el path del indice mientras los UObjects estan vivos
	CachedIndexCachePath.Reset();
	const FString RelativeCacheSetting = (Settings && !Settings->IndexCachePath.TrimStartAndEnd().IsEmpty())
		? Settings->IndexCachePath.TrimStartAndEnd()
		: TEXT("Saved/PGXDocs/index.json");

	FString SafeCachePath;
	FString CachePathError;
	if (FPGXEditorPathGuard::IsPathStrictlyUnderRoot(RelativeCacheSetting, FPaths::ProjectDir(), SafeCachePath, &CachePathError))
	{
		CachedIndexCachePath = SafeCachePath;
	}
	else
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Unsafe IndexCachePath '%s' (%s) — falling back to default Saved/PGXDocs/index.json"),
			*RelativeCacheSetting, *CachePathError);
		CachedIndexCachePath = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PGXDocs/index.json")));
	}

	if (SearchIndex.LoadCache(CachedIndexCachePath))
	{
		ReconcileSearchCache();
	}
	else
	{
		RebuildSearchIndex();
	}

	bIsInitialized = true;
	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: System initialized — %d docs, %d indexed"), Registry.GetDocCount(), SearchIndex.GetIndexedCount());
}

void FDocSystem::ReconcileSearchCache()
{
	// EN: Remove entries whose DocId no longer exists in Registry
	// ES: Remover entradas cuyo DocId ya no existe en el Registry
	const TArray<FString> CachedIds = SearchIndex.GetIndexedDocIds();
	for (const FString& CachedId : CachedIds)
	{
		if (Registry.ResolveDocId(CachedId).IsEmpty())
		{
			SearchIndex.RemoveDocument(CachedId);
		}
	}

	// EN: Re-index any doc that is missing or modified since cached timestamp/hash
	// ES: Re-indexar cualquier doc faltante o modificado desde el timestamp/hash cacheado
	const TArray<FString> AllDocIds = Registry.GetAllDocIds();
	int64 ReindexedSourceBytes = 0;
	for (const FString& DocId : AllDocIds)
	{
		const FString AbsPath = Registry.ResolveDocId(DocId);
		if (AbsPath.IsEmpty())
		{
			continue;
		}

		const int64 DiskModTime = IFileManager::Get().GetTimeStamp(*AbsPath).ToUnixTimestamp();
		if (SearchIndex.HasFreshEntry(DocId, DiskModTime))
		{
			continue;
		}
		SearchIndex.RemoveDocument(DocId);
		if (!ReserveMarkdownReadBudget(AbsPath, ReindexedSourceBytes))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Reindex byte budget rejected document: %s"), *AbsPath);
			continue;
		}

		TSharedPtr<FDocDocument> Doc = LoadDocument(DocId);
		if (Doc.IsValid())
		{
			SearchIndex.IndexDocument(*Doc);
		}
		DocumentCache.Remove(DocId);
		CacheAccessOrder.Remove(DocId);
	}
	DocumentCache.Empty();
	CacheAccessOrder.Empty();
}

void FDocSystem::Shutdown()
{
	if (!bIsInitialized)
	{
		return;
	}

	if (!CachedIndexCachePath.IsEmpty())
	{
		SearchIndex.SaveCache(CachedIndexCachePath);
	}

	DocumentCache.Empty();
	CacheAccessOrder.Empty();
	SearchIndex.Clear();
	Registry.Clear();
	CachedConfig.Reset();
	ConfigSnapshot = FPGXDocsConfigSnapshot();
	CachedIndexCachePath.Reset();
	bIsInitialized = false;

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: System shut down"));
}

void FDocSystem::RebuildRegistry()
{
	if (CachedConfig.IsValid())
	{
		ConfigSnapshot = FPGXDocsConfigSnapshot::FromConfig(CachedConfig.Get());
	}

	// EN: Clear document cache so modified docs reload fresh from disk
	// ES: Limpiar cache de documentos para recargar desde disco
	DocumentCache.Empty();
	CacheAccessOrder.Empty();

	Registry.Initialize(ConfigSnapshot);
	RebuildSearchIndex();
	OnDocsChanged.Broadcast();
}

void FDocSystem::CacheDocumentLRU(const FString& DocId, const TSharedPtr<FDocDocument>& Doc)
{
	CacheAccessOrder.Remove(DocId);

	while (DocumentCache.Num() >= MaxCacheSize && CacheAccessOrder.Num() > 0)
	{
		const FString EvictId = CacheAccessOrder[0];
		CacheAccessOrder.RemoveAt(0);
		DocumentCache.Remove(EvictId);
	}

	DocumentCache.Add(DocId, Doc);
	CacheAccessOrder.Add(DocId);
}

TSharedPtr<FDocDocument> FDocSystem::LoadDocument(const FString& DocId)
{
	// EN: Check cache and bump LRU recency / ES: Verificar cache y actualizar recencia LRU
	if (TSharedPtr<FDocDocument>* Cached = DocumentCache.Find(DocId))
	{
		if (Cached->IsValid())
		{
			CacheAccessOrder.Remove(DocId);
			CacheAccessOrder.Add(DocId);
			return *Cached;
		}
	}

	const FString AbsPath = Registry.ResolveDocId(DocId);
	if (AbsPath.IsEmpty())
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Cannot resolve DocId: %s"), *DocId);
		return nullptr;
	}

	FString RawContent;
	int64 FileSize = INDEX_NONE;
	if (!PGXDocs::ResourceLimits::TryLoadTextFile(
		AbsPath,
		PGXDocs::ResourceLimits::MaxMarkdownFileBytes,
		RawContent,
		&FileSize))
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected unreadable, changing, or oversized Markdown (%lld bytes): %s"),
			FileSize, *AbsPath);
		return nullptr;
	}

	TSharedPtr<FDocDocument> Doc = MakeShared<FDocDocument>();
	Doc->DocId = DocId;
	Doc->AbsolutePath = AbsPath;
	Doc->RawMarkdown = MoveTemp(RawContent);

	FString ModulePart, ChapterPart;
	if (DocId.Split(TEXT("/"), &ModulePart, &ChapterPart))
	{
		Doc->ModuleId = ModulePart;
		Doc->ChapterId = ChapterPart;
	}

	// EN: Parse frontmatter / ES: Parsear frontmatter
	if (!ParseFrontMatter(*Doc))
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected document with excessive front matter: %s"), *AbsPath);
		return nullptr;
	}

	// EN: Merge manifest metadata (title/tags) when present
	// ES: Combinar metadata del manifest (titulo/tags) cuando exista
	FDocEntryMeta ManifestMeta;
	const bool bHasManifestMeta = Registry.TryGetDocMetadata(DocId, ManifestMeta);
	if (bHasManifestMeta)
	{
		for (const FString& Tag : ManifestMeta.Tags)
		{
			if (Tag.Len() > PGXDocs::ResourceLimits::MaxTagCharacters
				|| (!Doc->Tags.Contains(Tag) && Doc->Tags.Num() >= PGXDocs::ResourceLimits::MaxTagsPerDocument))
			{
				PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected document with excessive tag metadata: %s"), *AbsPath);
				return nullptr;
			}
			Doc->Tags.AddUnique(Tag);
		}
	}

	// EN: Title priority: FrontMatter["title"] -> H1 -> Manifest title -> filename
	// ES: Prioridad de titulo: FrontMatter["title"] -> H1 -> Titulo de manifest -> nombre archivo
	for (const auto& FM : Doc->FrontMatter)
	{
		if (FM.Key.Equals(TEXT("title"), ESearchCase::IgnoreCase) && !FM.Value.IsEmpty())
		{
			Doc->Title = FM.Value;
			break;
		}
	}
	if (Doc->Title.IsEmpty())
	{
		Doc->Title = ExtractTitle(Doc->RawMarkdown);
	}
	if (Doc->Title.IsEmpty() && bHasManifestMeta && !ManifestMeta.Title.IsEmpty())
	{
		Doc->Title = ManifestMeta.Title;
	}
	if (Doc->Title.IsEmpty())
	{
		Doc->Title = FPaths::GetBaseFilename(AbsPath).Replace(TEXT("_"), TEXT(" "));
	}
	if (Doc->Title.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected document with oversized title: %s"), *AbsPath);
		return nullptr;
	}

	// EN: Populate full document fields (PlainText, Headings, ContentHash, Html)
	// ES: Poblar todos los campos del documento (PlainText, Headings, ContentHash, Html)
	bool bHeadingLimitExceeded = false;
	const TArray<FString> ExtractedHeadings = FDocSearchIndex::ExtractHeadings(Doc->RawMarkdown, &bHeadingLimitExceeded);
	if (bHeadingLimitExceeded)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected document with excessive heading metadata: %s"), *AbsPath);
		return nullptr;
	}
	Doc->PlainText = FDocSearchIndex::StripMarkdown(Doc->RawMarkdown);
	Doc->Headings.Reserve(ExtractedHeadings.Num());
	for (const FString& HeadingText : ExtractedHeadings)
	{
		Doc->Headings.Emplace(HeadingText, MakeHeadingAnchorSlug(HeadingText));
	}
	Doc->ContentHash = FDocSearchIndex::ComputeHash(Doc->RawMarkdown);
	Doc->Html = RenderMarkdownToHtml(Doc->RawMarkdown);
	Doc->ModifiedTimeUtc = IFileManager::Get().GetTimeStamp(*AbsPath).ToUnixTimestamp();

	CacheDocumentLRU(DocId, Doc);
	return Doc;
}

TArray<FDocSearchResult> FDocSystem::Search(const FString& Query, const FDocSearchFilters& Filters) const
{
	return SearchIndex.Search(Query, Filters, ConfigSnapshot.MaxSearchResults);
}

void FDocSystem::RebuildSearchIndex()
{
	SearchIndex.Clear();

	TArray<FString> AllDocIds = Registry.GetAllDocIds();
	int64 IndexedSourceBytes = 0;
	for (const FString& DocId : AllDocIds)
	{
		const FString AbsPath = Registry.ResolveDocId(DocId);
		if (AbsPath.IsEmpty() || !ReserveMarkdownReadBudget(AbsPath, IndexedSourceBytes))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Index byte budget rejected document: %s"), *AbsPath);
			continue;
		}
		TSharedPtr<FDocDocument> Doc = LoadDocument(DocId);
		if (Doc.IsValid())
		{
			SearchIndex.IndexDocument(*Doc);
		}
		DocumentCache.Remove(DocId);
		CacheAccessOrder.Remove(DocId);
	}

	// EN: The persistent search index owns its bounded plain text; release full startup documents.
	// ES: El indice persistente conserva texto limitado; liberar documentos completos del inicio.
	DocumentCache.Empty();
	CacheAccessOrder.Empty();

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Search index rebuilt — %d documents indexed"), SearchIndex.GetIndexedCount());
}

FDocValidationReport FDocSystem::ValidateAll() const
{
	return Validator.ValidateAll(Registry, ConfigSnapshot.bSandboxImagePaths);
}

void FDocSystem::OnFilesChanged(const TArray<FString>& ChangedPaths)
{
	if (CachedConfig.IsValid())
	{
		ConfigSnapshot = FPGXDocsConfigSnapshot::FromConfig(CachedConfig.Get());
	}

	bool bNeedsRebuild = false;
	int64 ChangedSourceBytes = 0;

	for (const FString& Path : ChangedPaths)
	{
		const FString CleanName = FPaths::GetCleanFilename(Path);
		if (CleanName.Equals(TEXT("module.manifest.json"), ESearchCase::IgnoreCase))
		{
			bNeedsRebuild = true;
			continue;
		}

		if (!Path.EndsWith(TEXT(".md"), ESearchCase::IgnoreCase))
		{
			continue;
		}

		FString NormPath = Path;
		NormPath.ReplaceInline(TEXT("\\"), TEXT("/"));
		NormPath = FPaths::ConvertRelativePathToFull(NormPath);
		FPaths::NormalizeFilename(NormPath);

		const FString DocId = Registry.GetDocIdForPath(NormPath);
		if (DocId.IsEmpty())
		{
			// EN: New file — need full rebuild / ES: Archivo nuevo — necesita rebuild completo
			bNeedsRebuild = true;
			continue;
		}

		// EN: Invalidate cache / ES: Invalidar cache
		DocumentCache.Remove(DocId);
		CacheAccessOrder.Remove(DocId);

		// EN: Handle file deletion on disk — remove ghost entry from index and rebuild registry tree
		// ES: Manejar eliminacion en disco — eliminar entrada fantasma y reconstruir arbol
		if (!FPaths::FileExists(NormPath))
		{
			SearchIndex.RemoveDocument(DocId);
			bNeedsRebuild = true;
			continue;
		}

		if (ConfigSnapshot.bAutoRebuildIndex)
		{
			SearchIndex.RemoveDocument(DocId);
			if (!ReserveMarkdownReadBudget(NormPath, ChangedSourceBytes))
			{
				PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Live-reload byte budget rejected document: %s"), *NormPath);
				continue;
			}
			TSharedPtr<FDocDocument> Doc = LoadDocument(DocId);
			if (Doc.IsValid())
			{
				SearchIndex.IndexDocument(*Doc);
			}
		}
	}

	if (bNeedsRebuild)
	{
		if (ConfigSnapshot.bAutoRebuildIndex)
		{
			RebuildRegistry();
		}
		else
		{
			DocumentCache.Empty();
			CacheAccessOrder.Empty();
			Registry.Initialize(ConfigSnapshot);
			OnDocsChanged.Broadcast();
		}
	}
	else
	{
		OnDocsChanged.Broadcast();
	}
}

bool FDocSystem::ParseFrontMatter(FDocDocument& Document) const
{
	const FString& Content = Document.RawMarkdown;

	TArray<FString> Lines;
	Content.ParseIntoArrayLines(Lines, /*bCullEmpty=*/false);
	if (Lines.Num() < 2)
	{
		return true;
	}

	// EN: Opening delimiter must strictly be "---" on line 0
	// ES: El delimitador de apertura debe ser estrictamente "---" en la linea 0
	const FString FirstLine = Lines[0].TrimEnd();
	if (FirstLine != TEXT("---"))
	{
		return true;
	}

	int32 ClosingLineIndex = INDEX_NONE;
	for (int32 LineIdx = 1; LineIdx < Lines.Num(); ++LineIdx)
	{
		if (Lines[LineIdx].TrimEnd() == TEXT("---"))
		{
			ClosingLineIndex = LineIdx;
			break;
		}
	}

	if (ClosingLineIndex == INDEX_NONE)
	{
		return true;
	}

	int32 ParsedFieldCount = 0;
	for (int32 LineIdx = 1; LineIdx < ClosingLineIndex; ++LineIdx)
	{
		const FString& Line = Lines[LineIdx];
		FString Key, Value;
		if (Line.Split(TEXT(":"), &Key, &Value))
		{
			Key = Key.TrimStartAndEnd();
			Value = Value.TrimStartAndEnd();

			if (Value.Len() >= 2
				&& ((Value.StartsWith(TEXT("\"")) && Value.EndsWith(TEXT("\"")))
					|| (Value.StartsWith(TEXT("'")) && Value.EndsWith(TEXT("'")))))
			{
				Value = Value.Mid(1, Value.Len() - 2);
			}

			if (!Key.IsEmpty())
			{
				if (++ParsedFieldCount > PGXDocs::ResourceLimits::MaxFrontMatterFields
					|| Key.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
					|| Value.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
				{
					return false;
				}
				Document.FrontMatter.Add(Key, Value);
			}

			if (Key.Equals(TEXT("tags"), ESearchCase::IgnoreCase))
			{
				Value.ReplaceInline(TEXT("["), TEXT(""));
				Value.ReplaceInline(TEXT("]"), TEXT(""));
				int32 TagCount = Value.IsEmpty() ? 0 : 1;
				for (const TCHAR Ch : Value)
				{
					if (Ch == TEXT(','))
					{
						++TagCount;
					}
				}
				if (TagCount > PGXDocs::ResourceLimits::MaxTagsPerDocument)
				{
					return false;
				}
				TArray<FString> TagParts;
				Value.ParseIntoArray(TagParts, TEXT(","));
				for (FString& Tag : TagParts)
				{
					Tag = Tag.TrimStartAndEnd();
					if (Tag.Len() > PGXDocs::ResourceLimits::MaxTagCharacters)
					{
						return false;
					}
					if (!Tag.IsEmpty())
					{
						Document.Tags.AddUnique(Tag);
						if (Document.Tags.Num() > PGXDocs::ResourceLimits::MaxTagsPerDocument)
						{
							return false;
						}
					}
				}
			}
		}
	}

	// EN: Rebuild body excluding the frontmatter lines / ES: Reconstruir cuerpo excluyendo las lineas de frontmatter
	TArray<FString> BodyLines;
	BodyLines.Reserve(Lines.Num() - ClosingLineIndex - 1);
	for (int32 LineIdx = ClosingLineIndex + 1; LineIdx < Lines.Num(); ++LineIdx)
	{
		BodyLines.Add(Lines[LineIdx]);
	}
	Document.RawMarkdown = FString::Join(BodyLines, TEXT("\n")).TrimStart();
	return true;
}

FString FDocSystem::ExtractTitle(const FString& Markdown) const
{
	TArray<FString> Lines;
	Markdown.ParseIntoArrayLines(Lines, /*bCullEmpty=*/false);

	bool bInFence = false;
	for (const FString& Line : Lines)
	{
		const FString Trimmed = Line.TrimStart();
		if (Trimmed.StartsWith(TEXT("```")) || Trimmed.StartsWith(TEXT("~~~")))
		{
			bInFence = !bInFence;
			continue;
		}
		if (bInFence)
		{
			continue;
		}
		if (Trimmed.StartsWith(TEXT("# ")) && !Trimmed.StartsWith(TEXT("## ")))
		{
			return Trimmed.Mid(2).TrimStartAndEnd();
		}
	}

	return FString();
}

// ============================================================================
// EN: ParseMarkdownToTree — md_parse() callback API → FDocElement tree
// ES: ParseMarkdownToTree — API de callbacks md_parse() → arbol FDocElement
// ============================================================================

namespace
{
	// EN: Decode MD_ATTRIBUTE including embedded HTML entities and nullchars
	// ES: Decodificar MD_ATTRIBUTE incluyendo entidades HTML embebidas y nullchars
	FString Md4cAttrToString(const MD_ATTRIBUTE& Attr)
	{
		if (!Attr.text || Attr.size == 0)
		{
			return FString();
		}

		if (!Attr.substr_types || !Attr.substr_offsets)
		{
			const FUTF8ToTCHAR Converter(Attr.text, static_cast<int32>(Attr.size));
			return FString(Converter.Length(), Converter.Get());
		}

		FString Out;
		Out.Reserve(static_cast<int32>(Attr.size));

		for (int32 i = 0; Attr.substr_offsets[i] < Attr.size; ++i)
		{
			const MD_TEXTTYPE Type = Attr.substr_types[i];
			const MD_OFFSET Off = Attr.substr_offsets[i];
			const MD_SIZE SegSize = Attr.substr_offsets[i + 1] - Off;
			const MD_CHAR* SegText = Attr.text + Off;

			switch (Type)
			{
			case MD_TEXT_NULLCHAR:
				Out.AppendChar(TCHAR(0xFFFD));
				break;
			case MD_TEXT_ENTITY:
				AppendDecodedEntity(SegText, SegSize, Out);
				break;
			default:
				if (SegSize > 0)
				{
					const FUTF8ToTCHAR Converter(SegText, static_cast<int32>(SegSize));
					Out.Append(Converter.Get(), Converter.Length());
				}
				break;
			}
		}

		return Out;
	}

	struct FMd4cTreeContext
	{
		TArray<FDocElement> RootElements;
		TArray<FDocElement*> BlockStack;
		TArray<EDocTextStyle> SpanStyleStack;
		FString CurrentLinkUrl;
		FString CurrentImageSrc;
		FString CurrentImageAlt;
		int32 ImageNestingDepth = 0;
		bool bInCodeSpan = false;
		bool bInWikiLink = false;
		FString CurrentWikiDisplayText;
		int32 WikiStartRunCount = 0;
		const FDocRegistry* Registry = nullptr;
		FDocLinkResolver LinkResolver;

		EDocTextStyle GetCurrentStyle() const
		{
			if (bInCodeSpan)
			{
				return EDocTextStyle::Code;
			}

			bool bBold = false;
			bool bItalic = false;
			bool bStrike = false;
			bool bUnderline = false;

			for (EDocTextStyle S : SpanStyleStack)
			{
				switch (S)
				{
				case EDocTextStyle::Bold: bBold = true; break;
				case EDocTextStyle::Italic: bItalic = true; break;
				case EDocTextStyle::Strikethrough: bStrike = true; break;
				case EDocTextStyle::Underline: bUnderline = true; break;
				default: break;
				}
			}

			if (bBold && bItalic) return EDocTextStyle::BoldItalic;
			if (bBold) return EDocTextStyle::Bold;
			if (bItalic) return EDocTextStyle::Italic;
			if (bStrike) return EDocTextStyle::Strikethrough;
			if (bUnderline) return EDocTextStyle::Underline;
			return EDocTextStyle::Normal;
		}

		FDocElement* CurrentBlock()
		{
			return BlockStack.Num() > 0 ? BlockStack.Last() : nullptr;
		}

		FDocElement* PushElement(EDocElementType Type)
		{
			FDocElement NewElem;
			NewElem.Type = Type;

			if (BlockStack.Num() > 0)
			{
				FDocElement* Parent = BlockStack.Last();
				Parent->Children.Add(MoveTemp(NewElem));
				FDocElement* Ptr = &Parent->Children.Last();
				BlockStack.Push(Ptr);
				return Ptr;
			}

			RootElements.Add(MoveTemp(NewElem));
			FDocElement* Ptr2 = &RootElements.Last();
			BlockStack.Push(Ptr2);
			return Ptr2;
		}

		void PopBlock()
		{
			if (BlockStack.Num() > 0)
			{
				BlockStack.Pop();
			}
		}
	};

	int TreeEnterBlock(MD_BLOCKTYPE Type, void* Detail, void* UserData)
	{
		FMd4cTreeContext* Ctx = static_cast<FMd4cTreeContext*>(UserData);

		if (Ctx->BlockStack.Num() >= MaxMarkdownNestingDepth)
		{
			return -1;
		}

		switch (Type)
		{
		case MD_BLOCK_DOC:
			break;

		case MD_BLOCK_P:
			Ctx->PushElement(EDocElementType::Paragraph);
			break;

		case MD_BLOCK_H:
		{
			FDocElement* Elem = Ctx->PushElement(EDocElementType::Heading);
			if (Detail)
			{
				const MD_BLOCK_H_DETAIL* HD = static_cast<const MD_BLOCK_H_DETAIL*>(Detail);
				Elem->HeadingLevel = static_cast<int32>(HD->level);
			}
			break;
		}

		case MD_BLOCK_CODE:
		{
			FDocElement* Elem = Ctx->PushElement(EDocElementType::CodeBlock);
			if (Detail)
			{
				const MD_BLOCK_CODE_DETAIL* CD = static_cast<const MD_BLOCK_CODE_DETAIL*>(Detail);
				Elem->CodeLanguage = Md4cAttrToString(CD->lang);
			}
			break;
		}

		case MD_BLOCK_QUOTE:
			Ctx->PushElement(EDocElementType::Blockquote);
			break;

		case MD_BLOCK_HR:
			Ctx->PushElement(EDocElementType::HorizontalRule);
			break;

		case MD_BLOCK_UL:
			Ctx->PushElement(EDocElementType::UnorderedList);
			break;

		case MD_BLOCK_OL:
		{
			FDocElement* Elem = Ctx->PushElement(EDocElementType::OrderedList);
			if (Detail)
			{
				const MD_BLOCK_OL_DETAIL* OD = static_cast<const MD_BLOCK_OL_DETAIL*>(Detail);
				Elem->ListStart = static_cast<int32>(OD->start);
			}
			break;
		}

		case MD_BLOCK_LI:
		{
			FDocElement* Elem = Ctx->PushElement(EDocElementType::ListItem);
			if (Detail)
			{
				const MD_BLOCK_LI_DETAIL* LD = static_cast<const MD_BLOCK_LI_DETAIL*>(Detail);
				Elem->bIsTaskItem = (LD->is_task != 0);
				Elem->bIsTaskChecked = (LD->is_task != 0 && (LD->task_mark == 'x' || LD->task_mark == 'X'));
			}
			break;
		}

		case MD_BLOCK_TABLE:
			Ctx->PushElement(EDocElementType::Table);
			break;

		case MD_BLOCK_THEAD:
		case MD_BLOCK_TBODY:
			break;

		case MD_BLOCK_TR:
			Ctx->PushElement(EDocElementType::TableRow);
			break;

		case MD_BLOCK_TH:
		{
			FDocElement* Elem = Ctx->PushElement(EDocElementType::TableCell);
			Elem->bIsTableHeader = true;
			if (Detail)
			{
				const MD_BLOCK_TD_DETAIL* TD = static_cast<const MD_BLOCK_TD_DETAIL*>(Detail);
				switch (TD->align)
				{
				case MD_ALIGN_CENTER: Elem->CellAlign = EDocAlign::Center; break;
				case MD_ALIGN_RIGHT: Elem->CellAlign = EDocAlign::Right; break;
				default: Elem->CellAlign = EDocAlign::Left; break;
				}
			}
			break;
		}

		case MD_BLOCK_TD:
		{
			FDocElement* Elem = Ctx->PushElement(EDocElementType::TableCell);
			Elem->bIsTableHeader = false;
			if (Detail)
			{
				const MD_BLOCK_TD_DETAIL* TD = static_cast<const MD_BLOCK_TD_DETAIL*>(Detail);
				switch (TD->align)
				{
				case MD_ALIGN_CENTER: Elem->CellAlign = EDocAlign::Center; break;
				case MD_ALIGN_RIGHT: Elem->CellAlign = EDocAlign::Right; break;
				default: Elem->CellAlign = EDocAlign::Left; break;
				}
			}
			break;
		}

		case MD_BLOCK_HTML:
			Ctx->PushElement(EDocElementType::Paragraph);
			break;

		default:
			break;
		}

		return 0;
	}

	int TreeLeaveBlock(MD_BLOCKTYPE Type, void* /*Detail*/, void* UserData)
	{
		FMd4cTreeContext* Ctx = static_cast<FMd4cTreeContext*>(UserData);

		switch (Type)
		{
		case MD_BLOCK_DOC:
		case MD_BLOCK_THEAD:
		case MD_BLOCK_TBODY:
			break;

		default:
			Ctx->PopBlock();
			break;
		}

		return 0;
	}

	int TreeEnterSpan(MD_SPANTYPE Type, void* Detail, void* UserData)
	{
		FMd4cTreeContext* Ctx = static_cast<FMd4cTreeContext*>(UserData);

		switch (Type)
		{
		case MD_SPAN_STRONG:
			Ctx->SpanStyleStack.Push(EDocTextStyle::Bold);
			break;

		case MD_SPAN_EM:
			Ctx->SpanStyleStack.Push(EDocTextStyle::Italic);
			break;

		case MD_SPAN_CODE:
			Ctx->bInCodeSpan = true;
			break;

		case MD_SPAN_DEL:
			Ctx->SpanStyleStack.Push(EDocTextStyle::Strikethrough);
			break;

		case MD_SPAN_U:
			Ctx->SpanStyleStack.Push(EDocTextStyle::Underline);
			break;

		case MD_SPAN_A:
			if (Detail)
			{
				const MD_SPAN_A_DETAIL* AD = static_cast<const MD_SPAN_A_DETAIL*>(Detail);
				Ctx->CurrentLinkUrl = Md4cAttrToString(AD->href);
			}
			break;

		case MD_SPAN_WIKILINK:
			if (Detail)
			{
				const MD_SPAN_WIKILINK_DETAIL* WD = static_cast<const MD_SPAN_WIKILINK_DETAIL*>(Detail);
				const FString Target = Md4cAttrToString(WD->target);

				FDocRegistry EmptyRegistry;
				const FDocRegistry& EffectiveRegistry = Ctx->Registry ? *Ctx->Registry : EmptyRegistry;
				const FDocLinkResolver::FResolvedLink Resolved = Ctx->LinkResolver.Resolve(Target, EffectiveRegistry);

				switch (Resolved.Type)
				{
				case FDocLinkResolver::ELinkType::Doc:
					Ctx->CurrentLinkUrl = FString::Printf(TEXT("pgxdoc://%s"), *Resolved.Value);
					break;
				case FDocLinkResolver::ELinkType::Class:
					Ctx->CurrentLinkUrl = FString::Printf(TEXT("pgxclass://%s"), *Resolved.Value);
					break;
				case FDocLinkResolver::ELinkType::Blueprint:
					Ctx->CurrentLinkUrl = FString::Printf(TEXT("pgxbp://%s"), *Resolved.Value);
					break;
				case FDocLinkResolver::ELinkType::External:
					Ctx->CurrentLinkUrl = Resolved.Value;
					break;
				default:
					Ctx->CurrentLinkUrl.Reset();
					break;
				}

				Ctx->bInWikiLink = true;
				Ctx->CurrentWikiDisplayText = Resolved.DisplayText;
				if (FDocElement* Block = Ctx->CurrentBlock())
				{
					Ctx->WikiStartRunCount = Block->Runs.Num();
				}
			}
			break;

		case MD_SPAN_IMG:
			if (Detail)
			{
				const MD_SPAN_IMG_DETAIL* ID = static_cast<const MD_SPAN_IMG_DETAIL*>(Detail);
				++Ctx->ImageNestingDepth;
				if (Ctx->ImageNestingDepth == 1)
				{
					Ctx->CurrentImageSrc = Md4cAttrToString(ID->src);
					Ctx->CurrentImageAlt.Reset();
				}
			}
			break;

		default:
			break;
		}

		return 0;
	}

	int TreeLeaveSpan(MD_SPANTYPE Type, void* /*Detail*/, void* UserData)
	{
		FMd4cTreeContext* Ctx = static_cast<FMd4cTreeContext*>(UserData);

		switch (Type)
		{
		case MD_SPAN_STRONG:
		case MD_SPAN_EM:
		case MD_SPAN_DEL:
		case MD_SPAN_U:
			if (Ctx->SpanStyleStack.Num() > 0)
			{
				Ctx->SpanStyleStack.Pop();
			}
			break;

		case MD_SPAN_CODE:
			Ctx->bInCodeSpan = false;
			break;

		case MD_SPAN_A:
			Ctx->CurrentLinkUrl.Empty();
			break;

		case MD_SPAN_WIKILINK:
			if (Ctx->bInWikiLink)
			{
				if (FDocElement* Block = Ctx->CurrentBlock())
				{
					if (Block->Runs.Num() == Ctx->WikiStartRunCount && !Ctx->CurrentWikiDisplayText.IsEmpty())
					{
						FDocTextRun Run;
						Run.Text = Ctx->CurrentWikiDisplayText;
						Run.Style = Ctx->GetCurrentStyle();
						Run.LinkUrl = Ctx->CurrentLinkUrl;
						Block->Runs.Add(MoveTemp(Run));
					}
				}
				Ctx->bInWikiLink = false;
				Ctx->CurrentWikiDisplayText.Reset();
				Ctx->CurrentLinkUrl.Empty();
			}
			break;

		case MD_SPAN_IMG:
		{
			if (Ctx->ImageNestingDepth > 0)
			{
				--Ctx->ImageNestingDepth;
			}

			if (Ctx->ImageNestingDepth == 0)
			{
				FDocElement* Block = Ctx->CurrentBlock();
				if (Block)
				{
					if (!Ctx->CurrentImageSrc.IsEmpty())
					{
						FDocTextRun ImgRun;
						ImgRun.Text = Ctx->CurrentImageAlt;
						ImgRun.Style = EDocTextStyle::Normal;
						ImgRun.ImageSrc = Ctx->CurrentImageSrc;
						ImgRun.LinkUrl = Ctx->CurrentLinkUrl;
						Block->Runs.Add(MoveTemp(ImgRun));
					}
					else if (!Ctx->CurrentImageAlt.IsEmpty())
					{
						// EN: Empty src image preserves alt text fallback / ES: Src vacio preserva fallback alt text
						FDocTextRun AltRun;
						AltRun.Text = Ctx->CurrentImageAlt;
						AltRun.Style = Ctx->GetCurrentStyle();
						AltRun.LinkUrl = Ctx->CurrentLinkUrl;
						Block->Runs.Add(MoveTemp(AltRun));
					}
				}
				Ctx->CurrentImageSrc.Empty();
				Ctx->CurrentImageAlt.Empty();
			}
			break;
		}

		default:
			break;
		}

		return 0;
	}

	int TreeText(MD_TEXTTYPE Type, const MD_CHAR* Text, MD_SIZE Size, void* UserData)
	{
		FMd4cTreeContext* Ctx = static_cast<FMd4cTreeContext*>(UserData);
		FDocElement* Block = Ctx->CurrentBlock();
		if (!Block)
		{
			return 0;
		}

		// EN: Inside image spans, accumulate decoded alt text cleanly
		// ES: Dentro de spans de imagen, acumular alt text decodificado limpiamente
		if (Ctx->ImageNestingDepth > 0)
		{
			switch (Type)
			{
			case MD_TEXT_ENTITY:
				AppendDecodedEntity(Text, Size, Ctx->CurrentImageAlt);
				break;
			case MD_TEXT_NULLCHAR:
				Ctx->CurrentImageAlt.AppendChar(TCHAR(0xFFFD));
				break;
			case MD_TEXT_BR:
			case MD_TEXT_SOFTBR:
				Ctx->CurrentImageAlt.AppendChar(TEXT(' '));
				break;
			default:
				if (Size > 0)
				{
					const FUTF8ToTCHAR Converter(Text, static_cast<int32>(Size));
					Ctx->CurrentImageAlt.Append(Converter.Get(), Converter.Length());
				}
				break;
			}
			return 0;
		}

		switch (Type)
		{
		case MD_TEXT_NORMAL:
		case MD_TEXT_ENTITY:
		case MD_TEXT_CODE:
		case MD_TEXT_NULLCHAR:
		{
			FString TextStr;
			if (Type == MD_TEXT_NULLCHAR)
			{
				TextStr = TEXT("\uFFFD");
			}
			else if (Type == MD_TEXT_ENTITY)
			{
				AppendDecodedEntity(Text, Size, TextStr);
			}
			else if (Size > 0)
			{
				const FUTF8ToTCHAR Converter(Text, static_cast<int32>(Size));
				TextStr = FString(Converter.Length(), Converter.Get());
			}

			if (Block->Type == EDocElementType::CodeBlock)
			{
				Block->CodeText.Append(TextStr);
				return 0;
			}

			const EDocTextStyle CurrentStyle = Ctx->GetCurrentStyle();
			if (Block->Runs.Num() > 0)
			{
				FDocTextRun& LastRun = Block->Runs.Last();
				if (LastRun.Style == CurrentStyle && LastRun.LinkUrl == Ctx->CurrentLinkUrl
					&& LastRun.ImageSrc.IsEmpty())
				{
					LastRun.Text.Append(TextStr);
					return 0;
				}
			}

			FDocTextRun Run;
			Run.Text = MoveTemp(TextStr);
			Run.Style = CurrentStyle;
			Run.LinkUrl = Ctx->CurrentLinkUrl;
			Block->Runs.Add(MoveTemp(Run));
			break;
		}

		case MD_TEXT_BR:
		{
			FDocTextRun Run;
			Run.Text = TEXT("\n");
			Run.Style = Ctx->GetCurrentStyle();
			Run.LinkUrl = Ctx->CurrentLinkUrl;
			Block->Runs.Add(MoveTemp(Run));
			break;
		}

		case MD_TEXT_SOFTBR:
		{
			FDocTextRun Run;
			Run.Text = TEXT(" ");
			Run.Style = Ctx->GetCurrentStyle();
			Run.LinkUrl = Ctx->CurrentLinkUrl;
			Block->Runs.Add(MoveTemp(Run));
			break;
		}

		case MD_TEXT_HTML:
		{
			if (Size > 0)
			{
				const FUTF8ToTCHAR Converter(Text, static_cast<int32>(Size));
				FDocTextRun Run;
				Run.Text = FString(Converter.Length(), Converter.Get());
				Run.Style = Ctx->GetCurrentStyle();
				Run.LinkUrl = Ctx->CurrentLinkUrl;
				Block->Runs.Add(MoveTemp(Run));
			}
			break;
		}

		default:
			break;
		}

		return 0;
	}

#if PLATFORM_WINDOWS
	int MdParseWithStackGuard(const char* Data, MD_SIZE Size, const MD_PARSER* Parser, void* UserData)
	{
		int Result = -1;
		__try
		{
			Result = md_parse(Data, Size, Parser, UserData);
		}
		__except (GetExceptionCode() == EXCEPTION_STACK_OVERFLOW ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
		{
			_resetstkoflw();
			Result = -2;
		}
		return Result;
	}
#endif
}

TArray<FDocElement> FDocSystem::ParseMarkdownToTree(const FString& Markdown, const FDocRegistry* Registry)
{
	if (Markdown.Len() > MaxMarkdownUtf8Bytes)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Document exceeds the pre-conversion parser bound — using fallback"));
		FDocElement FallbackElem;
		FallbackElem.Type = EDocElementType::CodeBlock;
		FallbackElem.CodeText = TruncateSafeForFallback(Markdown, MaxMarkdownUtf8Bytes);
		TArray<FDocElement> Result;
		Result.Add(MoveTemp(FallbackElem));
		return Result;
	}

	// EN: Convert to UTF-8 first so size guard enforces actual md4c byte budget
	// ES: Convertir a UTF-8 primero para verificar el presupuesto real de bytes en md4c
	const FTCHARToUTF8 Utf8Converter(*Markdown);
	const MD_SIZE Utf8Size = static_cast<MD_SIZE>(Utf8Converter.Length());

	if (Utf8Converter.Length() > MaxMarkdownUtf8Bytes || EstimateMaxBlockquoteNesting(Markdown) > MaxMarkdownNestingDepth)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Document exceeds parser safety bounds (%d UTF-8 bytes) — using fallback"), Utf8Converter.Length());
		FDocElement FallbackElem;
		FallbackElem.Type = EDocElementType::CodeBlock;
		FallbackElem.CodeText = TruncateSafeForFallback(Markdown, MaxMarkdownUtf8Bytes);
		TArray<FDocElement> Result;
		Result.Add(MoveTemp(FallbackElem));
		return Result;
	}

	const char* Utf8Data = Utf8Converter.Get();

	MD_PARSER Parser;
	FMemory::Memzero(&Parser, sizeof(Parser));
	Parser.abi_version = 0;
	Parser.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_WIKILINKS;
	Parser.enter_block = TreeEnterBlock;
	Parser.leave_block = TreeLeaveBlock;
	Parser.enter_span = TreeEnterSpan;
	Parser.leave_span = TreeLeaveSpan;
	Parser.text = TreeText;
	Parser.debug_log = nullptr;
	Parser.syntax = nullptr;

	FMd4cTreeContext Ctx;
	Ctx.Registry = Registry;

#if PLATFORM_WINDOWS
	const int Result = MdParseWithStackGuard(Utf8Data, Utf8Size, &Parser, &Ctx);
#else
	const int Result = md_parse(Utf8Data, Utf8Size, &Parser, &Ctx);
#endif

	if (Result != 0)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: ParseMarkdownToTree failed (code %d) — returning clean fallback"), Result);
		FDocElement FallbackElem;
		FallbackElem.Type = EDocElementType::CodeBlock;
		FallbackElem.CodeText = TruncateSafeForFallback(Markdown, MaxMarkdownUtf8Bytes);
		TArray<FDocElement> FallbackResult;
		FallbackResult.Add(MoveTemp(FallbackElem));
		return FallbackResult;
	}

	return MoveTemp(Ctx.RootElements);
}

FString FDocSystem::RenderMarkdownToHtml(const FString& Markdown)
{
	if (Markdown.Len() > MaxMarkdownUtf8Bytes)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Document exceeds the pre-conversion render bound — using escaped fallback"));
		const FString Escaped = EscapeHtmlString(TruncateSafeForFallback(Markdown, MaxMarkdownUtf8Bytes));
		return FString::Printf(TEXT("<pre>%s</pre>"), *Escaped);
	}

	const FTCHARToUTF8 Utf8Converter(*Markdown);
	const MD_SIZE Utf8Size = static_cast<MD_SIZE>(Utf8Converter.Length());

	if (Utf8Converter.Length() > MaxMarkdownUtf8Bytes || EstimateMaxBlockquoteNesting(Markdown) > MaxMarkdownNestingDepth)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Document exceeds HTML render safety bounds (%d UTF-8 bytes) — using escaped fallback"), Utf8Converter.Length());
		const FString Escaped = EscapeHtmlString(TruncateSafeForFallback(Markdown, MaxMarkdownUtf8Bytes));
		return FString::Printf(TEXT("<pre>%s</pre>"), *Escaped);
	}

	const char* Utf8Data = Utf8Converter.Get();

	FString HtmlOutput;
	HtmlOutput.Reserve(Markdown.Len() * 3 / 2);

	FMd4cContext OutputCtx;
	OutputCtx.OutputString = &HtmlOutput;

	// EN: Disable raw HTML blocks/spans (MD_FLAG_NOHTML) to prevent raw HTML/XSS injection
	// ES: Deshabilitar HTML crudo (MD_FLAG_NOHTML) para prevenir inyeccion HTML/XSS
	const unsigned ParseFlags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_NOHTML;
	const unsigned RenderFlags = 0;

#if PLATFORM_WINDOWS
	const int Result = MdHtmlWithStackGuard(Utf8Data, Utf8Size, Md4cCallback, &OutputCtx, ParseFlags, RenderFlags);
#else
	const int Result = md_html(Utf8Data, Utf8Size, Md4cCallback, &OutputCtx, ParseFlags, RenderFlags);
#endif

	if (Result != 0)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: md4c HTML render failed (code %d) — using escaped fallback"), Result);
		const FString Escaped = EscapeHtmlString(TruncateSafeForFallback(Markdown, MaxMarkdownUtf8Bytes));
		return FString::Printf(TEXT("<pre>%s</pre>"), *Escaped);
	}

	return HtmlOutput;
}

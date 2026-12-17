// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocSearchIndex.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocsModule.h"
#include "PGXDocsResourceLimits.h"
#include "HAL/FileManager.h"
#include "Hash/CityHash.h"
#include "Internationalization/Regex.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString ReplaceRegexSinglePass(const FString& Input, const FRegexPattern& Pattern, TFunctionRef<FString(FRegexMatcher&)> ReplacementFn)
	{
		FRegexMatcher Matcher(Pattern, Input);
		if (!Matcher.FindNext())
		{
			return Input;
		}

		FString Output;
		Output.Reserve(Input.Len());
		int32 LastEnd = 0;

		do
		{
			const int32 MatchBegin = Matcher.GetMatchBeginning();
			const int32 MatchEnd = Matcher.GetMatchEnding();
			if (MatchBegin > LastEnd)
			{
				Output.Append(Input.Mid(LastEnd, MatchBegin - LastEnd));
			}
			Output.Append(ReplacementFn(Matcher));
			LastEnd = MatchEnd;
		}
		while (Matcher.FindNext());

		if (LastEnd < Input.Len())
		{
			Output.Append(Input.Mid(LastEnd));
		}

		return Output;
	}

	bool IsHtmlTagCandidate(const FString& Text, int32 OpenIdx, int32 CloseIdx)
	{
		if (OpenIdx < 0 || CloseIdx <= OpenIdx + 1)
		{
			return false;
		}

		// EN: Preserve C++ template angle brackets such as TArray<T> or TMap<K, V>
		// ES: Preservar corchetes angulares de templates C++ como TArray<T> o TMap<K, V>
		if (OpenIdx > 0)
		{
			const TCHAR PrevChar = Text[OpenIdx - 1];
			if (FChar::IsAlnum(PrevChar) || PrevChar == TEXT('_') || PrevChar == TEXT(':'))
			{
				return false;
			}
		}

		int32 NameStart = OpenIdx + 1;
		if (Text[NameStart] == TEXT('/'))
		{
			++NameStart;
		}
		if (NameStart >= CloseIdx || !FChar::IsAlpha(Text[NameStart]))
		{
			return false;
		}

		// EN: Tag name must end with whitespace, '/', or '>' (rules out comparison operators like "< b >")
		// ES: El nombre de tag debe terminar con espacio, '/', o '>'
		int32 Pos = NameStart;
		while (Pos < CloseIdx && (FChar::IsAlnum(Text[Pos]) || Text[Pos] == TEXT('-')))
		{
			++Pos;
		}
		return Pos == CloseIdx || FChar::IsWhitespace(Text[Pos]) || Text[Pos] == TEXT('/');
	}

	FString StripHtmlTagsOnly(const FString& Input)
	{
		FString Output;
		Output.Reserve(Input.Len());

		int32 Cursor = 0;
		while (Cursor < Input.Len())
		{
			const int32 OpenIdx = Input.Find(TEXT("<"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Cursor);
			if (OpenIdx == INDEX_NONE)
			{
				Output.Append(Input.Mid(Cursor));
				break;
			}

			const int32 CloseIdx = Input.Find(TEXT(">"), ESearchCase::CaseSensitive, ESearchDir::FromStart, OpenIdx + 1);
			if (CloseIdx == INDEX_NONE)
			{
				Output.Append(Input.Mid(Cursor));
				break;
			}

			const int32 NextOpen = Input.Find(TEXT("<"), ESearchCase::CaseSensitive, ESearchDir::FromStart, OpenIdx + 1);
			if (NextOpen != INDEX_NONE && NextOpen < CloseIdx)
			{
				Output.Append(Input.Mid(Cursor, NextOpen - Cursor));
				Cursor = NextOpen;
				continue;
			}

			if (IsHtmlTagCandidate(Input, OpenIdx, CloseIdx))
			{
				if (OpenIdx > Cursor)
				{
					Output.Append(Input.Mid(Cursor, OpenIdx - Cursor));
				}
				Cursor = CloseIdx + 1;
			}
			else
			{
				Output.Append(Input.Mid(Cursor, OpenIdx + 1 - Cursor));
				Cursor = OpenIdx + 1;
			}
		}

		return Output;
	}
}

int64 FDocSearchIndex::CalculateEntryTextBytes(const FIndexEntry& Entry)
{
	int64 CharacterCount = Entry.DocId.Len() + Entry.Title.Len() + Entry.ModuleId.Len() + Entry.PlainText.Len();
	for (const FString& Heading : Entry.Headings)
	{
		CharacterCount += Heading.Len();
	}
	for (const FString& Tag : Entry.Tags)
	{
		CharacterCount += Tag.Len();
	}
	return CharacterCount * static_cast<int64>(sizeof(TCHAR));
}

void FDocSearchIndex::IndexDocument(const FDocDocument& Document)
{
	const FString& SourceContent = !Document.RawMarkdown.IsEmpty() ? Document.RawMarkdown : Document.PlainText;
	if (Document.DocId.IsEmpty()
		|| (!IndexEntries.Contains(Document.DocId) && IndexEntries.Num() >= PGXDocs::ResourceLimits::MaxDocuments)
		|| Document.DocId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
		|| Document.Title.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
		|| Document.ModuleId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
		|| SourceContent.Len() > PGXDocs::ResourceLimits::MaxMarkdownFileBytes
		|| Document.PlainText.Len() > PGXDocs::ResourceLimits::MaxMarkdownFileBytes
		|| Document.Tags.Num() > PGXDocs::ResourceLimits::MaxTagsPerDocument
		|| Document.Headings.Num() > PGXDocs::ResourceLimits::MaxHeadingsPerDocument)
	{
		RemoveDocument(Document.DocId);
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search index rejected document metadata outside resource limits: %s"), *Document.DocId);
		return;
	}
	for (const FString& Tag : Document.Tags)
	{
		if (Tag.Len() > PGXDocs::ResourceLimits::MaxTagCharacters)
		{
			RemoveDocument(Document.DocId);
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search index rejected oversized tag metadata: %s"), *Document.DocId);
			return;
		}
	}

	FIndexEntry Entry;
	Entry.DocId = Document.DocId;
	Entry.Title = Document.Title;
	Entry.ModuleId = Document.ModuleId;
	Entry.Tags = Document.Tags;
	Entry.ModifiedTimeUtc = Document.ModifiedTimeUtc;

	// EN: Reuse bounded fields populated by FDocSystem, with fallbacks for direct API callers.
	// ES: Reutilizar campos limitados de FDocSystem, con respaldo para llamadas directas a la API.
	Entry.PlainText = !Document.PlainText.IsEmpty() ? Document.PlainText : StripMarkdown(SourceContent);
	if (!Document.Headings.IsEmpty())
	{
		Entry.Headings.Reserve(Document.Headings.Num());
		for (const TPair<FString, FString>& Heading : Document.Headings)
		{
			if (Heading.Key.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
			{
				RemoveDocument(Document.DocId);
				PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search index rejected oversized heading metadata: %s"), *Document.DocId);
				return;
			}
			Entry.Headings.Add(Heading.Key);
		}
	}
	else
	{
		bool bHeadingLimitExceeded = false;
		Entry.Headings = ExtractHeadings(SourceContent, &bHeadingLimitExceeded);
		if (bHeadingLimitExceeded)
		{
			RemoveDocument(Document.DocId);
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search index rejected excessive heading metadata: %s"), *Document.DocId);
			return;
		}
	}
	Entry.ContentHash = Document.ContentHash != 0 ? Document.ContentHash : ComputeHash(SourceContent);

	const int64 ExistingBytes = IndexEntries.Contains(Document.DocId)
		? CalculateEntryTextBytes(IndexEntries.FindChecked(Document.DocId))
		: 0;
	const int64 EntryBytes = CalculateEntryTextBytes(Entry);
	if (EntryBytes > PGXDocs::ResourceLimits::MaxIndexedTextBytes - (IndexedTextBytes - ExistingBytes))
	{
		RemoveDocument(Document.DocId);
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Aggregate search-index byte limit rejected document: %s"), *Document.DocId);
		return;
	}
	IndexedTextBytes = IndexedTextBytes - ExistingBytes + EntryBytes;
	IndexEntries.Add(Document.DocId, MoveTemp(Entry));
}

void FDocSearchIndex::RemoveDocument(const FString& DocId)
{
	if (const FIndexEntry* Existing = IndexEntries.Find(DocId))
	{
		IndexedTextBytes = FMath::Max<int64>(0, IndexedTextBytes - CalculateEntryTextBytes(*Existing));
	}
	IndexEntries.Remove(DocId);
}

void FDocSearchIndex::Clear()
{
	IndexEntries.Empty();
	IndexedTextBytes = 0;
}

TArray<FString> FDocSearchIndex::GetIndexedDocIds() const
{
	TArray<FString> Keys;
	IndexEntries.GetKeys(Keys);
	return Keys;
}

bool FDocSearchIndex::HasFreshEntry(const FString& DocId, int64 ModifiedTimeUtc, uint64 OptionalContentHash) const
{
	const FIndexEntry* Entry = IndexEntries.Find(DocId);
	if (!Entry)
	{
		return false;
	}
	if (Entry->ModifiedTimeUtc != ModifiedTimeUtc)
	{
		return false;
	}
	if (OptionalContentHash != 0 && Entry->ContentHash != OptionalContentHash)
	{
		return false;
	}
	return true;
}

uint64 FDocSearchIndex::GetEntryContentHash(const FString& DocId) const
{
	const FIndexEntry* Entry = IndexEntries.Find(DocId);
	return Entry ? Entry->ContentHash : 0;
}

TArray<FDocSearchResult> FDocSearchIndex::Search(const FString& Query, const FDocSearchFilters& Filters, int32 MaxResults) const
{
	TArray<FDocSearchResult> Results;

	if (Query.IsEmpty() || MaxResults <= 0)
	{
		return Results;
	}

	TArray<FString> QueryTerms;
	Query.TrimStartAndEnd().ParseIntoArrayWS(QueryTerms);
	if (QueryTerms.IsEmpty())
	{
		return Results;
	}

	for (const auto& Pair : IndexEntries)
	{
		const FIndexEntry& Entry = Pair.Value;

		if (!Filters.ModuleFilter.IsEmpty() && !Entry.ModuleId.Equals(Filters.ModuleFilter, ESearchCase::IgnoreCase))
		{
			continue;
		}

		if (Filters.TagFilters.Num() > 0)
		{
			bool bHasTag = false;
			for (const FString& TagFilter : Filters.TagFilters)
			{
				if (Entry.Tags.Contains(TagFilter))
				{
					bHasTag = true;
					break;
				}
			}
			if (!bHasTag)
			{
				continue;
			}
		}

		int32 Score = 0;
		FString MatchContext;

		for (const FString& Term : QueryTerms)
		{
			if (Term.IsEmpty())
			{
				continue;
			}

			// EN: Title match (highest weight) / ES: Match en titulo (peso mas alto)
			if (Entry.Title.Contains(Term, ESearchCase::IgnoreCase))
			{
				Score += 100;
			}

			// EN: Heading match / ES: Match en heading
			for (const FString& Heading : Entry.Headings)
			{
				if (Heading.Contains(Term, ESearchCase::IgnoreCase))
				{
					Score += 50;
					break;
				}
			}

			// EN: Body match directly on Entry.PlainText (avoids Unicode ToLower index drift)
			// ES: Match en body directamente sobre Entry.PlainText (evita desfase Unicode de ToLower)
			const int32 BodyPos = Entry.PlainText.Find(Term, ESearchCase::IgnoreCase);
			if (BodyPos != INDEX_NONE)
			{
				Score += 10;

				if (MatchContext.IsEmpty())
				{
					const int32 SnippetStart = FMath::Max(0, BodyPos - 40);
					const int32 SnippetLen = FMath::Clamp(120, 0, Entry.PlainText.Len() - SnippetStart);
					MatchContext = Entry.PlainText.Mid(SnippetStart, SnippetLen);
					if (SnippetStart > 0)
					{
						MatchContext = TEXT("...") + MatchContext;
					}
					if (SnippetStart + SnippetLen < Entry.PlainText.Len())
					{
						MatchContext += TEXT("...");
					}
				}
			}
		}

		if (Score > 0)
		{
			FDocSearchResult Result;
			Result.DocId = Entry.DocId;
			Result.Title = Entry.Title;
			Result.ModuleId = Entry.ModuleId;
			Result.MatchContext = MatchContext;
			Result.Score = Score;
			Results.Add(MoveTemp(Result));
		}
	}

	Results.Sort([](const FDocSearchResult& A, const FDocSearchResult& B)
	{
		if (A.Score != B.Score)
		{
			return A.Score > B.Score;
		}
		return A.DocId < B.DocId;
	});

	if (Results.Num() > MaxResults)
	{
		Results.SetNum(MaxResults);
	}

	return Results;
}

FString FDocSearchIndex::StripMarkdown(const FString& Markdown)
{
	// EN: Filter out fenced code blocks line-by-line (handles both ``` and ~~~ fences)
	// ES: Filtrar bloques de codigo fenced linea por linea (maneja ``` y ~~~)
	TArray<FString> Lines;
	Markdown.ParseIntoArrayLines(Lines, /*bCullEmpty=*/false);

	FString Result;
	Result.Reserve(Markdown.Len());

	bool bInFence = false;
	TCHAR FenceChar = TEXT('\0');
	int32 FenceLen = 0;

	for (const FString& Line : Lines)
	{
		const FString Trimmed = Line.TrimStart();
		if (Trimmed.StartsWith(TEXT("```")) || Trimmed.StartsWith(TEXT("~~~")))
		{
			const TCHAR CurrentChar = Trimmed[0];
			int32 RunLen = 0;
			while (RunLen < Trimmed.Len() && Trimmed[RunLen] == CurrentChar)
			{
				++RunLen;
			}

			if (!bInFence)
			{
				bInFence = true;
				FenceChar = CurrentChar;
				FenceLen = RunLen;
				Result.AppendChar(TEXT(' '));
				continue;
			}
			else if (CurrentChar == FenceChar && RunLen >= FenceLen)
			{
				bInFence = false;
				FenceChar = TEXT('\0');
				FenceLen = 0;
				Result.AppendChar(TEXT(' '));
				continue;
			}
		}

		if (!bInFence)
		{
			Result.Append(Line);
			Result.AppendChar(TEXT(' '));
		}
	}

	// EN: Strip images BEFORE links so ![alt](url) does not leave stray '!'
	// ES: Quitar imagenes ANTES de links para no dejar '!' suelto
	static const FRegexPattern ImgPattern(TEXT("!\\[([^\\]]*)\\]\\([^)]+\\)"));
	Result = ReplaceRegexSinglePass(Result, ImgPattern, [](FRegexMatcher& M)
	{
		return M.GetCaptureGroup(1);
	});

	static const FRegexPattern LinkPattern(TEXT("\\[([^\\]]+)\\]\\([^)]+\\)"));
	Result = ReplaceRegexSinglePass(Result, LinkPattern, [](FRegexMatcher& M)
	{
		return M.GetCaptureGroup(1);
	});

	// EN: Strip inline code & emphasis markers without altering '_' in C++ identifiers
	// ES: Quitar marcadores inline sin alterar '_' en identificadores C++
	Result.ReplaceInline(TEXT("`"), TEXT(""));
	Result.ReplaceInline(TEXT("**"), TEXT(""));
	Result.ReplaceInline(TEXT("__"), TEXT(""));
	Result.ReplaceInline(TEXT("~~"), TEXT(""));
	Result.ReplaceInline(TEXT("*"), TEXT(""));

	// EN: Strip ATX heading prefixes without touching code/hashtags
	// ES: Quitar prefijos ATX de headings
	Result.ReplaceInline(TEXT("###### "), TEXT(""));
	Result.ReplaceInline(TEXT("##### "), TEXT(""));
	Result.ReplaceInline(TEXT("#### "), TEXT(""));
	Result.ReplaceInline(TEXT("### "), TEXT(""));
	Result.ReplaceInline(TEXT("## "), TEXT(""));
	Result.ReplaceInline(TEXT("# "), TEXT(""));

	// EN: Strip HTML tags while preserving C++ generic angle brackets like TArray<T>
	// ES: Quitar tags HTML preservando genericos C++ como TArray<T>
	Result = StripHtmlTagsOnly(Result);

	Result.ReplaceInline(TEXT("|"), TEXT(" "));
	Result.ReplaceInline(TEXT("---"), TEXT(""));

	// EN: Collapse multiple spaces in a single linear pass
	// ES: Colapsar espacios multiples en un solo pase lineal
	FString Collapsed;
	Collapsed.Reserve(Result.Len());
	bool bPrevSpace = true;
	for (const TCHAR Ch : Result)
	{
		if (FChar::IsWhitespace(Ch))
		{
			if (!bPrevSpace)
			{
				Collapsed.AppendChar(TEXT(' '));
				bPrevSpace = true;
			}
		}
		else
		{
			Collapsed.AppendChar(Ch);
			bPrevSpace = false;
		}
	}

	return Collapsed.TrimStartAndEnd();
}

TArray<FString> FDocSearchIndex::ExtractHeadings(const FString& Markdown, bool* bOutLimitExceeded)
{
	TArray<FString> Headings;
	if (bOutLimitExceeded)
	{
		*bOutLimitExceeded = false;
	}

	TArray<FString> Lines;
	Markdown.ParseIntoArrayLines(Lines, /*bCullEmpty=*/false);

	bool bInFence = false;
	TCHAR FenceChar = TEXT('\0');
	int32 FenceLen = 0;

	for (const FString& Line : Lines)
	{
		const FString Trimmed = Line.TrimStart();
		if (Trimmed.StartsWith(TEXT("```")) || Trimmed.StartsWith(TEXT("~~~")))
		{
			const TCHAR CurrentChar = Trimmed[0];
			int32 RunLen = 0;
			while (RunLen < Trimmed.Len() && Trimmed[RunLen] == CurrentChar)
			{
				++RunLen;
			}

			if (!bInFence)
			{
				bInFence = true;
				FenceChar = CurrentChar;
				FenceLen = RunLen;
				continue;
			}
			else if (CurrentChar == FenceChar && RunLen >= FenceLen)
			{
				bInFence = false;
				FenceChar = TEXT('\0');
				FenceLen = 0;
				continue;
			}
		}

		if (bInFence)
		{
			continue;
		}

		if (Trimmed.StartsWith(TEXT("#")))
		{
			int32 HashCount = 0;
			while (HashCount < Trimmed.Len() && Trimmed[HashCount] == TEXT('#'))
			{
				HashCount++;
			}

			// EN: ATX headings require 1-6 '#' followed by whitespace (excludes #include / #pragma)
			// ES: Headings ATX requieren 1-6 '#' seguidos de espacio (excluye #include / #pragma)
			if (HashCount >= 1 && HashCount <= 6 && HashCount < Trimmed.Len() && FChar::IsWhitespace(Trimmed[HashCount]))
			{
				const FString HeadingText = Trimmed.Mid(HashCount).TrimStartAndEnd();
				if (!HeadingText.IsEmpty())
				{
					if (HeadingText.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
						|| Headings.Num() >= PGXDocs::ResourceLimits::MaxHeadingsPerDocument)
					{
						if (bOutLimitExceeded)
						{
							*bOutLimitExceeded = true;
						}
						PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Markdown heading metadata exceeded resource limits"));
						break;
					}
					Headings.Add(HeadingText);
				}
			}
		}
	}

	return Headings;
}

uint64 FDocSearchIndex::ComputeHash(const FString& Content)
{
	const FTCHARToUTF8 Utf8(*Content);
	return CityHash64(Utf8.Get(), static_cast<uint32>(Utf8.Length()));
}

bool FDocSearchIndex::SaveCache(const FString& CachePath) const
{
	if (CachePath.IsEmpty() || IndexEntries.Num() > PGXDocs::ResourceLimits::MaxDocuments)
	{
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(CachePath), true);

	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	RootObj->SetNumberField(TEXT("cacheVersion"), CacheFormatVersion);

	TArray<TSharedPtr<FJsonValue>> EntriesArray;
	EntriesArray.Reserve(IndexEntries.Num());

	for (const auto& Pair : IndexEntries)
	{
		const FIndexEntry& Entry = Pair.Value;
		TSharedPtr<FJsonObject> EntryObj = MakeShared<FJsonObject>();
		EntryObj->SetStringField(TEXT("docId"), Entry.DocId);
		EntryObj->SetStringField(TEXT("title"), Entry.Title);
		EntryObj->SetStringField(TEXT("moduleId"), Entry.ModuleId);
		// EN: Serialize 64-bit values as exact strings to prevent JSON double precision loss
		// ES: Serializar valores de 64 bits como strings exactos para evitar perdida de precision double
		EntryObj->SetStringField(TEXT("contentHash"), FString::Printf(TEXT("%016llX"), Entry.ContentHash));
		EntryObj->SetStringField(TEXT("modifiedTime"), FString::Printf(TEXT("%lld"), Entry.ModifiedTimeUtc));
		EntryObj->SetStringField(TEXT("plainText"), Entry.PlainText);

		TArray<TSharedPtr<FJsonValue>> HeadingsArr;
		for (const FString& H : Entry.Headings)
		{
			HeadingsArr.Add(MakeShared<FJsonValueString>(H));
		}
		EntryObj->SetArrayField(TEXT("headings"), HeadingsArr);

		TArray<TSharedPtr<FJsonValue>> TagsArr;
		for (const FString& T : Entry.Tags)
		{
			TagsArr.Add(MakeShared<FJsonValueString>(T));
		}
		EntryObj->SetArrayField(TEXT("tags"), TagsArr);

		EntriesArray.Add(MakeShared<FJsonValueObject>(EntryObj));
	}

	RootObj->SetArrayField(TEXT("entries"), EntriesArray);

	FString OutputString;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputString);
	if (!FJsonSerializer::Serialize(RootObj, Writer))
	{
		return false;
	}
	if (OutputString.Len() > PGXDocs::ResourceLimits::MaxSearchCacheFileBytes / 4)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search cache output exceeds the character budget"));
		return false;
	}
	const FTCHARToUTF8 Utf8Output(*OutputString);
	if (Utf8Output.Length() > PGXDocs::ResourceLimits::MaxSearchCacheFileBytes)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search cache output exceeds the byte budget"));
		return false;
	}

	return FFileHelper::SaveStringToFile(OutputString, *CachePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FDocSearchIndex::LoadCache(const FString& CachePath)
{
	FString JsonStr;
	int64 CacheSize = INDEX_NONE;
	if (!PGXDocs::ResourceLimits::TryLoadTextFile(
		CachePath,
		PGXDocs::ResourceLimits::MaxSearchCacheFileBytes,
		JsonStr,
		&CacheSize))
	{
		if (CacheSize > PGXDocs::ResourceLimits::MaxSearchCacheFileBytes)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected oversized search cache (%lld bytes): %s"), CacheSize, *CachePath);
		}
		return false;
	}

	TSharedPtr<FJsonObject> RootObj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return false;
	}

	int32 LoadedVersion = 0;
	if (!RootObj->TryGetNumberField(TEXT("cacheVersion"), LoadedVersion) || LoadedVersion != CacheFormatVersion)
	{
		PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Search cache version mismatch or legacy format — full reindex required"));
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* EntriesArray = nullptr;
	if (!RootObj->TryGetArrayField(TEXT("entries"), EntriesArray) || !EntriesArray)
	{
		return false;
	}
	if (EntriesArray->Num() > PGXDocs::ResourceLimits::MaxDocuments)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search cache entry count exceeds the limit"));
		return false;
	}

	TMap<FString, FIndexEntry> LoadedEntries;
	int64 LoadedTextBytes = 0;
	for (const TSharedPtr<FJsonValue>& EntryVal : *EntriesArray)
	{
		if (!EntryVal.IsValid())
		{
			continue;
		}
		const TSharedPtr<FJsonObject>* EntryObjPtr = nullptr;
		if (!EntryVal->TryGetObject(EntryObjPtr) || !EntryObjPtr || !(*EntryObjPtr).IsValid())
		{
			continue;
		}
		const TSharedPtr<FJsonObject>& EntryObj = *EntryObjPtr;

		FIndexEntry Entry;
		if (!EntryObj->TryGetStringField(TEXT("docId"), Entry.DocId)
			|| Entry.DocId.IsEmpty()
			|| Entry.DocId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
			|| LoadedEntries.Contains(Entry.DocId))
		{
			return false;
		}
		EntryObj->TryGetStringField(TEXT("title"), Entry.Title);
		EntryObj->TryGetStringField(TEXT("moduleId"), Entry.ModuleId);
		EntryObj->TryGetStringField(TEXT("plainText"), Entry.PlainText);
		if (Entry.Title.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
			|| Entry.ModuleId.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters
			|| Entry.PlainText.Len() > PGXDocs::ResourceLimits::MaxMarkdownFileBytes)
		{
			return false;
		}

		FString HashStr;
		if (EntryObj->TryGetStringField(TEXT("contentHash"), HashStr))
		{
			if (HashStr.Len() > 16)
			{
				return false;
			}
			Entry.ContentHash = FCString::Strtoui64(*HashStr, nullptr, 16);
		}
		FString TimeStr;
		if (EntryObj->TryGetStringField(TEXT("modifiedTime"), TimeStr))
		{
			if (TimeStr.Len() > 20)
			{
				return false;
			}
			Entry.ModifiedTimeUtc = FCString::Atoi64(*TimeStr);
		}

		const TArray<TSharedPtr<FJsonValue>>* HeadingsArr = nullptr;
		if (EntryObj->TryGetArrayField(TEXT("headings"), HeadingsArr) && HeadingsArr)
		{
			if (HeadingsArr->Num() > PGXDocs::ResourceLimits::MaxHeadingsPerDocument)
			{
				return false;
			}
			for (const auto& H : *HeadingsArr)
			{
				FString HeadingStr;
				if (H.IsValid() && H->TryGetString(HeadingStr))
				{
					if (HeadingStr.Len() > PGXDocs::ResourceLimits::MaxMetadataCharacters)
					{
						return false;
					}
					Entry.Headings.Add(MoveTemp(HeadingStr));
				}
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* TagsArr = nullptr;
		if (EntryObj->TryGetArrayField(TEXT("tags"), TagsArr) && TagsArr)
		{
			if (TagsArr->Num() > PGXDocs::ResourceLimits::MaxTagsPerDocument)
			{
				return false;
			}
			for (const auto& T : *TagsArr)
			{
				FString TagStr;
				if (T.IsValid() && T->TryGetString(TagStr))
				{
					if (TagStr.Len() > PGXDocs::ResourceLimits::MaxTagCharacters)
					{
						return false;
					}
					Entry.Tags.Add(MoveTemp(TagStr));
				}
			}
		}

		const int64 EntryBytes = CalculateEntryTextBytes(Entry);
		if (EntryBytes > PGXDocs::ResourceLimits::MaxIndexedTextBytes - LoadedTextBytes)
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Search cache aggregate text exceeds the byte limit"));
			return false;
		}
		LoadedTextBytes += EntryBytes;
		LoadedEntries.Add(Entry.DocId, MoveTemp(Entry));
	}

	IndexEntries = MoveTemp(LoadedEntries);
	IndexedTextBytes = LoadedTextBytes;
	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Loaded search index cache with %d entries"), IndexEntries.Num());
	return true;
}

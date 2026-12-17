// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocValidator.h"
#include "PGXDocRegistry.h"
#include "PGXDocLinkResolver.h"
#include "PGXDocsResourceLimits.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Internationalization/Regex.h"
#include "Misc/Paths.h"

namespace
{
	FString ExtractMarkdownTargetUrl(const FString& RawTarget)
	{
		FString Trimmed = RawTarget.TrimStartAndEnd();
		if (Trimmed.IsEmpty())
		{
			return FString();
		}

		// EN: Handle <url> angle-bracket syntax / ES: Manejar sintaxis <url>
		if (Trimmed.StartsWith(TEXT("<")))
		{
			const int32 CloseIdx = Trimmed.Find(TEXT(">"));
			if (CloseIdx != INDEX_NONE)
			{
				return Trimmed.Mid(1, CloseIdx - 1).TrimStartAndEnd();
			}
		}

		// EN: Strip optional trailing title ("title" or 'title')
		// ES: Quitar titulo opcional al final ("titulo" o 'titulo')
		for (int32 i = 0; i < Trimmed.Len(); ++i)
		{
			if (FChar::IsWhitespace(Trimmed[i]))
			{
				return Trimmed.Left(i).TrimStartAndEnd();
			}
		}

		return Trimmed;
	}

	bool HasUrlScheme(const FString& Target)
	{
		const int32 ColonIdx = Target.Find(TEXT(":"));
		if (ColonIdx <= 1)
		{
			// Single-letter Windows drive like C:\ is not an external URL scheme
			return false;
		}
		for (int32 i = 0; i < ColonIdx; ++i)
		{
			const TCHAR Ch = Target[i];
			if (!FChar::IsAlnum(Ch) && Ch != TEXT('+') && Ch != TEXT('-') && Ch != TEXT('.'))
			{
				return false;
			}
		}
		return true;
	}
}

FString FDocValidator::StripCodeForValidation(const FString& Content)
{
	TArray<FString> Lines;
	Content.ParseIntoArrayLines(Lines, /*bCullEmpty=*/false);

	FString WithoutFences;
	WithoutFences.Reserve(Content.Len());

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
				WithoutFences.AppendChar(TEXT('\n'));
				continue;
			}
			else if (CurrentChar == FenceChar && RunLen >= FenceLen)
			{
				bInFence = false;
				FenceChar = TEXT('\0');
				FenceLen = 0;
				WithoutFences.AppendChar(TEXT('\n'));
				continue;
			}
		}

		if (!bInFence)
		{
			WithoutFences.Append(Line);
		}
		WithoutFences.AppendChar(TEXT('\n'));
	}

	// EN: Strip inline code spans (`...`) / ES: Quitar spans de codigo inline (`...`)
	FString Output;
	Output.Reserve(WithoutFences.Len());
	int32 Index = 0;
	while (Index < WithoutFences.Len())
	{
		if (WithoutFences[Index] == TEXT('`'))
		{
			int32 TickCount = 0;
			while (Index + TickCount < WithoutFences.Len() && WithoutFences[Index + TickCount] == TEXT('`'))
			{
				++TickCount;
			}

			const FString ClosingTicks = FString::ChrN(TickCount, TEXT('`'));
			const int32 ClosePos = WithoutFences.Find(ClosingTicks, ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + TickCount);
			if (ClosePos != INDEX_NONE)
			{
				// Make sure we don't match a longer tick sequence inside
				Output.AppendChar(TEXT(' '));
				Index = ClosePos + TickCount;
				continue;
			}
		}

		Output.AppendChar(WithoutFences[Index]);
		++Index;
	}

	return Output;
}

FDocValidationReport FDocValidator::ValidateAll(const FDocRegistry& Registry, bool bSandboxImagePaths) const
{
	FDocValidationReport Report;

	TArray<FString> AllDocIds = Registry.GetAllDocIds();
	Report.TotalDocs = AllDocIds.Num();
	int64 ValidatedSourceBytes = 0;

	for (const FString& DocId : AllDocIds)
	{
		const FString AbsPath = Registry.ResolveDocId(DocId);
		if (AbsPath.IsEmpty())
		{
			continue;
		}

		FString Content;
		int64 FileSize = INDEX_NONE;
		const int64 RemainingBytes = PGXDocs::ResourceLimits::MaxRegisteredMarkdownBytes - ValidatedSourceBytes;
		if (RemainingBytes <= 0
			|| !PGXDocs::ResourceLimits::TryLoadTextFile(
				AbsPath,
				FMath::Min(PGXDocs::ResourceLimits::MaxMarkdownFileBytes, RemainingBytes),
				Content,
				&FileSize))
		{
			FDocValidationEntry Entry;
			Entry.DocId = DocId;
			Entry.Message = FString::Printf(TEXT("File is unreadable or exceeds validation resource limits: %s"), *AbsPath);
			Entry.Type = TEXT("ResourceLimitError");
			Report.Errors.Add(Entry);
			Report.DocsWithErrors++;
			continue;
		}
		ValidatedSourceBytes += FileSize;

		TArray<FDocValidationEntry> DocEntries = ValidateDocument(DocId, Content, Registry, bSandboxImagePaths);

		bool bHasErrors = false;
		for (const FDocValidationEntry& Entry : DocEntries)
		{
			if (Entry.Type.Contains(TEXT("Error"))
				|| Entry.Type == TEXT("BrokenLink")
				|| Entry.Type == TEXT("MissingImage")
				|| Entry.Type == TEXT("UnsafeImagePath")
				|| Entry.Type == TEXT("UnsafeLinkPath"))
			{
				Report.Errors.Add(Entry);
				bHasErrors = true;
			}
			else
			{
				Report.Warnings.Add(Entry);
			}
		}

		if (bHasErrors)
		{
			Report.DocsWithErrors++;
		}
	}

	return Report;
}

TArray<FDocValidationEntry> FDocValidator::ValidateDocument(
	const FString& DocId,
	const FString& Content,
	const FDocRegistry& Registry,
	bool bSandboxImagePaths) const
{
	TArray<FDocValidationEntry> Results;

	const FString DocPath = Registry.ResolveDocId(DocId);
	const FString ScannableContent = StripCodeForValidation(Content);

	Results.Append(ValidateCrossRefs(DocId, ScannableContent, Registry));
	Results.Append(ValidateImages(DocId, ScannableContent, DocPath, Registry, bSandboxImagePaths));
	Results.Append(ValidateLinks(DocId, ScannableContent, Registry));

	return Results;
}

TArray<FDocValidationEntry> FDocValidator::ValidateCrossRefs(const FString& DocId, const FString& Content, const FDocRegistry& Registry) const
{
	TArray<FDocValidationEntry> Results;

	static const FRegexPattern Pattern(TEXT("\\[\\[([^\\]]+)\\]\\]"));
	FRegexMatcher Matcher(Pattern, Content);

	while (Matcher.FindNext())
	{
		FString CrossRef = Matcher.GetCaptureGroup(1);
		// EN: Strip optional [[target|label]] display label / ES: Quitar etiqueta opcional [[target|label]]
		int32 PipeIdx = INDEX_NONE;
		if (CrossRef.FindChar(TEXT('|'), PipeIdx))
		{
			CrossRef = CrossRef.Left(PipeIdx);
		}
		CrossRef = CrossRef.TrimStartAndEnd();
		if (CrossRef.IsEmpty())
		{
			continue;
		}

		FString RefType, RefValue;
		if (CrossRef.Split(TEXT(":"), &RefType, &RefValue))
		{
			RefType = RefType.TrimStartAndEnd();
			RefValue = RefValue.TrimStartAndEnd();

			if (RefType.Equals(TEXT("Doc"), ESearchCase::IgnoreCase))
			{
				const FString TargetPath = Registry.ResolveDocId(RefValue);
				if (TargetPath.IsEmpty())
				{
					FDocValidationEntry Entry;
					Entry.DocId = DocId;
					Entry.Message = FString::Printf(TEXT("Broken doc crossref: [[Doc:%s]]"), *RefValue);
					Entry.Type = TEXT("BrokenLink");
					Results.Add(Entry);
				}
			}
		}
		else
		{
			const FString TargetPath = Registry.ResolveDocId(CrossRef);
			if (TargetPath.IsEmpty() && !FDocLinkResolver::FindClassByDocName(CrossRef))
			{
				FDocValidationEntry Entry;
				Entry.DocId = DocId;
				Entry.Message = FString::Printf(TEXT("Unresolved crossref: [[%s]]"), *CrossRef);
				Entry.Type = TEXT("UnresolvedRef");
				Results.Add(Entry);
			}
		}
	}

	return Results;
}

TArray<FDocValidationEntry> FDocValidator::ValidateImages(
	const FString& DocId,
	const FString& Content,
	const FString& DocPath,
	const FDocRegistry& Registry,
	bool bSandboxImagePaths) const
{
	TArray<FDocValidationEntry> Results;

	if (DocPath.IsEmpty())
	{
		return Results;
	}

	const FString DocDir = FPaths::GetPath(DocPath);

	static const FRegexPattern Pattern(TEXT("!\\[[^\\]]*\\]\\(([^)]+)\\)"));
	FRegexMatcher Matcher(Pattern, Content);

	while (Matcher.FindNext())
	{
		const FString RawTarget = Matcher.GetCaptureGroup(1);
		const FString ImagePath = ExtractMarkdownTargetUrl(RawTarget);
		if (ImagePath.IsEmpty())
		{
			continue;
		}

		if (ImagePath.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase)
			|| ImagePath.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase))
		{
			continue;
		}

		if (HasUrlScheme(ImagePath))
		{
			FDocValidationEntry Entry;
			Entry.DocId = DocId;
			Entry.Message = FString::Printf(TEXT("Blocked unsafe image URL scheme: %s"), *ImagePath);
			Entry.Type = TEXT("UnsafeImagePath");
			Results.Add(Entry);
			continue;
		}

		FString ResolvedImagePath;
		if (bSandboxImagePaths)
		{
			// EN: Confine relative image path strictly within configured doc roots (or doc directory)
			// ES: Confinar ruta de imagen relativa estrictamente bajo las raices de docs configuradas
			FString SafeCandidate = FPaths::IsRelative(ImagePath) ? FPaths::Combine(DocDir, ImagePath) : ImagePath;
			FString GuardErr;
			const bool bAllowed = Registry.GetDocRootPaths().Num() > 0
				? Registry.IsPathUnderAnyRoot(SafeCandidate, ResolvedImagePath, &GuardErr)
				: FPGXEditorPathGuard::IsPathStrictlyUnderRoot(ImagePath, DocDir, ResolvedImagePath, &GuardErr);

			if (!bAllowed)
			{
				FDocValidationEntry Entry;
				Entry.DocId = DocId;
				Entry.Message = FString::Printf(TEXT("Image path escapes documentation sandbox '%s': %s"), *ImagePath, *GuardErr);
				Entry.Type = TEXT("UnsafeImagePath");
				Results.Add(Entry);
				continue;
			}
		}
		else
		{
			ResolvedImagePath = FPaths::ConvertRelativePathToFull(FPaths::IsRelative(ImagePath) ? FPaths::Combine(DocDir, ImagePath) : ImagePath);
		}

		if (!FPaths::FileExists(ResolvedImagePath))
		{
			FDocValidationEntry Entry;
			Entry.DocId = DocId;
			Entry.Message = FString::Printf(TEXT("Missing image: %s"), *ImagePath);
			Entry.Type = TEXT("MissingImage");
			Results.Add(Entry);
		}
	}

	return Results;
}

TArray<FDocValidationEntry> FDocValidator::ValidateLinks(const FString& DocId, const FString& Content, const FDocRegistry& Registry) const
{
	TArray<FDocValidationEntry> Results;

	static const FRegexPattern Pattern(TEXT("(?<!!)\\[([^\\]]+)\\]\\(([^)]+)\\)"));
	FRegexMatcher Matcher(Pattern, Content);

	const FString DocPath = Registry.ResolveDocId(DocId);
	const FString DocDir = !DocPath.IsEmpty() ? FPaths::GetPath(DocPath) : FString();

	while (Matcher.FindNext())
	{
		const FString LinkText = Matcher.GetCaptureGroup(1);
		const FString RawTarget = Matcher.GetCaptureGroup(2);
		const FString TargetUrl = ExtractMarkdownTargetUrl(RawTarget);
		if (TargetUrl.IsEmpty())
		{
			continue;
		}

		// EN: Skip safe external URLs; flag unsafe external schemes
		// ES: Saltar URLs externas seguras; marcar esquemas externos inseguros
		if (TargetUrl.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase)
			|| TargetUrl.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase))
		{
			continue;
		}

		if (HasUrlScheme(TargetUrl))
		{
			FDocValidationEntry Entry;
			Entry.DocId = DocId;
			Entry.Message = FString::Printf(TEXT("Unsafe link scheme in [%s](%s)"), *LinkText, *TargetUrl);
			Entry.Type = TEXT("UnsafeLinkPath");
			Results.Add(Entry);
			continue;
		}

		// EN: Strip #anchor fragment before checking markdown file existence
		// ES: Quitar fragmento #anchor antes de verificar existencia del archivo markdown
		FString FilePart = TargetUrl;
		int32 HashIdx = INDEX_NONE;
		if (FilePart.FindChar(TEXT('#'), HashIdx))
		{
			FilePart = FilePart.Left(HashIdx);
		}

		if (FilePart.IsEmpty() || !FilePart.EndsWith(TEXT(".md"), ESearchCase::IgnoreCase))
		{
			continue;
		}

		if (DocDir.IsEmpty())
		{
			continue;
		}

		FString ResolvedLinkPath;
		FString GuardErr;
		const FString Candidate = FPaths::IsRelative(FilePart) ? FPaths::Combine(DocDir, FilePart) : FilePart;
		const bool bAllowed = Registry.GetDocRootPaths().Num() > 0
			? Registry.IsPathUnderAnyRoot(Candidate, ResolvedLinkPath, &GuardErr)
			: FPGXEditorPathGuard::IsPathStrictlyUnderRoot(FilePart, DocDir, ResolvedLinkPath, &GuardErr);

		if (!bAllowed)
		{
			FDocValidationEntry Entry;
			Entry.DocId = DocId;
			Entry.Message = FString::Printf(TEXT("Markdown link escapes allowed documentation roots: [%s](%s)"), *LinkText, *TargetUrl);
			Entry.Type = TEXT("UnsafeLinkPath");
			Results.Add(Entry);
			continue;
		}

		if (!FPaths::FileExists(ResolvedLinkPath))
		{
			FDocValidationEntry Entry;
			Entry.DocId = DocId;
			Entry.Message = FString::Printf(TEXT("Broken markdown link: [%s](%s)"), *LinkText, *TargetUrl);
			Entry.Type = TEXT("BrokenLink");
			Results.Add(Entry);
		}
	}

	return Results;
}

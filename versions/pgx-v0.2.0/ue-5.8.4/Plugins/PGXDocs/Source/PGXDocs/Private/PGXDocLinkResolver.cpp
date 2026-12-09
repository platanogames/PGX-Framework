// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocLinkResolver.h"
#include "PGXDocRegistry.h"
#include "PGXDocSystem.h"
#include "PGXDocsConfig.h"
#include "PGXDocsModule.h"
#include "Logging/PGXLogMacros.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Internationalization/Regex.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"

#if WITH_EDITOR
#include "Editor.h"
#include "SourceCodeNavigation.h"
#include "Subsystems/AssetEditorSubsystem.h"
#endif

namespace
{
	FString EscapeHtmlAttrAndText(const FString& Input)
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
}

bool FDocLinkResolver::IsSafeExternalUrl(const FString& Url)
{
	const FString Trimmed = Url.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return false;
	}

	// EN: Reject whitespace, quotes, angle brackets, and control characters
	// ES: Rechazar espacios, comillas, corchetes angulares y caracteres de control
	for (const TCHAR Ch : Trimmed)
	{
		if (Ch < 33 || Ch == 127 || Ch == TEXT('"') || Ch == TEXT('\'') || Ch == TEXT('<') || Ch == TEXT('>'))
		{
			return false;
		}
	}

	FString Remainder;
	if (Trimmed.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase))
	{
		Remainder = Trimmed.Mid(8);
	}
	else if (Trimmed.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase))
	{
		Remainder = Trimmed.Mid(7);
	}
	else
	{
		return false;
	}

	if (Remainder.IsEmpty() || Remainder.StartsWith(TEXT("/")))
	{
		return false;
	}

	// EN: Host part must be non-empty before first '/' or '?' or '#'
	// ES: La parte del host debe ser no-vacia antes del primer '/', '?' o '#'
	int32 HostEnd = Remainder.Len();
	for (int32 i = 0; i < Remainder.Len(); ++i)
	{
		const TCHAR Ch = Remainder[i];
		if (Ch == TEXT('/') || Ch == TEXT('?') || Ch == TEXT('#'))
		{
			HostEnd = i;
			break;
		}
	}

	return HostEnd > 0;
}

UClass* FDocLinkResolver::FindClassByDocName(const FString& ClassName)
{
	const FString CleanName = ClassName.TrimStartAndEnd();
	if (CleanName.IsEmpty())
	{
		return nullptr;
	}

	// EN: Unreal UClass object names strip leading 'U' or 'A' (e.g. UPGXSaveSubsystem -> PGXSaveSubsystem)
	// ES: Los nombres de UClass en Unreal omiten la 'U' o 'A' inicial
	FString StrippedName = CleanName;
	if (CleanName.Len() > 1
		&& (CleanName[0] == TEXT('U') || CleanName[0] == TEXT('A'))
		&& FChar::IsUpper(CleanName[1]))
	{
		StrippedName = CleanName.Mid(1);
	}

	if (UClass* Direct = FindFirstObject<UClass>(*CleanName, EFindFirstObjectOptions::NativeFirst))
	{
		return Direct;
	}

	if (StrippedName != CleanName)
	{
		if (UClass* Stripped = FindFirstObject<UClass>(*StrippedName, EFindFirstObjectOptions::NativeFirst))
		{
			return Stripped;
		}
	}

	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Candidate = *It;
		if (!IsValid(Candidate))
		{
			continue;
		}
		const FString CandidateName = Candidate->GetName();
		if (CandidateName.Equals(CleanName, ESearchCase::IgnoreCase)
			|| CandidateName.Equals(StrippedName, ESearchCase::IgnoreCase))
		{
			return Candidate;
		}
	}

	return nullptr;
}

FDocLinkResolver::FResolvedLink FDocLinkResolver::Resolve(const FString& CrossRef, const FDocRegistry& Registry) const
{
	FResolvedLink Result;

	FString TargetSpec = CrossRef;
	FString ExplicitLabel;
	int32 PipeIdx = INDEX_NONE;
	if (CrossRef.FindChar(TEXT('|'), PipeIdx))
	{
		TargetSpec = CrossRef.Left(PipeIdx).TrimStartAndEnd();
		ExplicitLabel = CrossRef.Mid(PipeIdx + 1).TrimStartAndEnd();
	}
	else
	{
		TargetSpec = TargetSpec.TrimStartAndEnd();
	}

	Result.DisplayText = ExplicitLabel.IsEmpty() ? TargetSpec : ExplicitLabel;

	FString RefType, RefValue;
	if (TargetSpec.Split(TEXT(":"), &RefType, &RefValue))
	{
		RefType = RefType.TrimStartAndEnd();
		RefValue = RefValue.TrimStartAndEnd();

		if (RefType.Equals(TEXT("Doc"), ESearchCase::IgnoreCase))
		{
			Result.Type = ELinkType::Doc;
			Result.Value = RefValue;
			if (ExplicitLabel.IsEmpty())
			{
				Result.DisplayText = RefValue;
			}
		}
		else if (RefType.Equals(TEXT("Class"), ESearchCase::IgnoreCase))
		{
			Result.Type = ELinkType::Class;
			Result.Value = RefValue;
			if (ExplicitLabel.IsEmpty())
			{
				Result.DisplayText = RefValue;
			}
		}
		else if (RefType.Equals(TEXT("BP"), ESearchCase::IgnoreCase))
		{
			Result.Type = ELinkType::Blueprint;
			Result.Value = RefValue;
			if (ExplicitLabel.IsEmpty())
			{
				Result.DisplayText = RefValue;
			}
		}
		else if (IsSafeExternalUrl(TargetSpec))
		{
			Result.Type = ELinkType::External;
			Result.Value = TargetSpec;
		}
		else
		{
			Result.Type = ELinkType::Doc;
			Result.Value = TargetSpec;
		}
	}
	else
	{
		// EN: No prefix — try Doc first, then Class / ES: Sin prefijo — intentar Doc primero, luego Class
		const FString DocPath = Registry.ResolveDocId(TargetSpec);
		if (!DocPath.IsEmpty())
		{
			Result.Type = ELinkType::Doc;
			Result.Value = TargetSpec;
		}
		else
		{
			Result.Type = ELinkType::Class;
			Result.Value = TargetSpec;
		}
	}

	return Result;
}

FString FDocLinkResolver::ProcessCrossRefsInHtml(const FString& Html, const FDocRegistry& Registry) const
{
	static const FRegexPattern Pattern(TEXT("\\[\\[([^\\]]+)\\]\\]"));
	FRegexMatcher Matcher(Pattern, Html);

	if (!Matcher.FindNext())
	{
		return Html;
	}

	FString Output;
	Output.Reserve(Html.Len() + 128);
	int32 LastEnd = 0;

	do
	{
		const int32 MatchBegin = Matcher.GetMatchBeginning();
		const int32 MatchEnd = Matcher.GetMatchEnding();
		if (MatchBegin > LastEnd)
		{
			Output.Append(Html.Mid(LastEnd, MatchBegin - LastEnd));
		}

		const FString CrossRef = Matcher.GetCaptureGroup(1);
		const FResolvedLink Resolved = Resolve(CrossRef, Registry);
		const FString EscapedValue = EscapeHtmlAttrAndText(Resolved.Value);
		const FString EscapedDisplay = EscapeHtmlAttrAndText(Resolved.DisplayText);

		switch (Resolved.Type)
		{
		case ELinkType::Doc:
			Output.Append(FString::Printf(
				TEXT("<a href=\"pgxdoc://%s\" class=\"pgx-crossref pgx-doc-link\">%s</a>"),
				*EscapedValue, *EscapedDisplay));
			break;
		case ELinkType::Class:
			Output.Append(FString::Printf(
				TEXT("<a href=\"pgxclass://%s\" class=\"pgx-crossref pgx-class-link\">%s</a>"),
				*EscapedValue, *EscapedDisplay));
			break;
		case ELinkType::Blueprint:
			Output.Append(FString::Printf(
				TEXT("<a href=\"pgxbp://%s\" class=\"pgx-crossref pgx-bp-link\">%s</a>"),
				*EscapedValue, *EscapedDisplay));
			break;
		case ELinkType::External:
			Output.Append(FString::Printf(
				TEXT("<a href=\"%s\" class=\"pgx-crossref pgx-ext-link\">%s</a>"),
				*EscapedValue, *EscapedDisplay));
			break;
		default:
			Output.Append(FString::Printf(
				TEXT("<span class=\"pgx-crossref pgx-unresolved\">[[%s]]</span>"),
				*EscapeHtmlAttrAndText(CrossRef)));
			break;
		}

		LastEnd = MatchEnd;
	}
	while (Matcher.FindNext());

	if (LastEnd < Html.Len())
	{
		Output.Append(Html.Mid(LastEnd));
	}

	return Output;
}

bool FDocLinkResolver::ExecuteLink(const FResolvedLink& Link, const FPGXDocsConfigSnapshot* Policy) const
{
	FPGXDocsConfigSnapshot EffectivePolicy;
	if (Policy)
	{
		EffectivePolicy = *Policy;
	}
	else if (FDocSystem::Get().IsInitialized())
	{
		EffectivePolicy = FDocSystem::Get().GetConfigSnapshot();
	}

	switch (Link.Type)
	{
	case ELinkType::Doc:
		// EN: Actual Slate tree/content navigation occurs in UI; return whether enabled by policy
		// ES: La navegacion Slate ocurre en UI; retornar si esta habilitado por politica
		return EffectivePolicy.bEnableDocLinks && !Link.Value.TrimStartAndEnd().IsEmpty();

	case ELinkType::Class:
	{
		if (!EffectivePolicy.bEnableClassLinks)
		{
			PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Class link disabled by policy: %s"), *Link.Value);
			return false;
		}

#if WITH_EDITOR
		if (UClass* FoundClass = FindClassByDocName(Link.Value))
		{
			FString ClassHeaderPath;
			if (FSourceCodeNavigation::FindClassHeaderPath(FoundClass, ClassHeaderPath))
			{
				return FSourceCodeNavigation::OpenSourceFile(ClassHeaderPath);
			}
		}
#endif
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Could not resolve C++ class for link: %s"), *Link.Value);
		return false;
	}

	case ELinkType::Blueprint:
	{
		if (!EffectivePolicy.bEnableBlueprintLinks)
		{
			PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Blueprint link disabled by policy: %s"), *Link.Value);
			return false;
		}

#if WITH_EDITOR
		const FString AssetPath = Link.Value.TrimStartAndEnd();
		FString PackagePart = AssetPath;
		int32 DotIdx = INDEX_NONE;
		if (PackagePart.FindChar(TEXT('.'), DotIdx))
		{
			PackagePart = PackagePart.Left(DotIdx);
		}

		FString GuardErr;
		if (!FPGXEditorPathGuard::ValidateLongPackagePath(PackagePart, &GuardErr))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected invalid Blueprint path '%s': %s"), *AssetPath, *GuardErr);
			return false;
		}

		if (GEditor)
		{
			FString FullObjectPath = AssetPath;
			if (DotIdx == INDEX_NONE)
			{
				const FString AssetName = FPackageName::GetLongPackageAssetName(PackagePart);
				FullObjectPath = FString::Printf(TEXT("%s.%s"), *PackagePart, *AssetName);
			}

			if (UObject* Asset = StaticLoadObject(UObject::StaticClass(), nullptr, *FullObjectPath))
			{
				if (UAssetEditorSubsystem* AssetEditorSub = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
				{
					return AssetEditorSub->OpenEditorForAsset(Asset);
				}
			}
		}
#endif
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Could not open Blueprint asset: %s"), *Link.Value);
		return false;
	}

	case ELinkType::External:
	{
		if (!EffectivePolicy.bEnableExternalLinks)
		{
			PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: External URL blocked by bEnableExternalLinks=false: %s"), *Link.Value);
			return false;
		}
		if (!IsSafeExternalUrl(Link.Value))
		{
			PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Blocked unsafe external URL scheme: %s"), *Link.Value);
			return false;
		}

		FPlatformProcess::LaunchURL(*Link.Value, nullptr, nullptr);
		return true;
	}

	default:
		return false;
	}
}

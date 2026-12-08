// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXCommitTagger.h"
#include "PGXVersionControlSettings.h"
#include "Interfaces/IPluginManager.h"

namespace
{
	bool DoesNormalizedPathMatchSegment(const FString& NormalizedPath, const FString& Key)
	{
		if (Key.IsEmpty())
		{
			return false;
		}

		FString CleanKey = Key;
		CleanKey.ReplaceInline(TEXT("\\"), TEXT("/"));

		if (CleanKey.EndsWith(TEXT("/")))
		{
			return NormalizedPath.StartsWith(CleanKey, ESearchCase::IgnoreCase)
				|| (NormalizedPath.Contains(TEXT("/") + CleanKey, ESearchCase::IgnoreCase)
					&& !NormalizedPath.Contains(TEXT("/Plugins/"), ESearchCase::IgnoreCase));
		}

		return NormalizedPath.StartsWith(CleanKey + TEXT("/"), ESearchCase::IgnoreCase)
			|| NormalizedPath.Contains(TEXT("/") + CleanKey + TEXT("/"), ESearchCase::IgnoreCase)
			|| NormalizedPath.EndsWith(TEXT("/") + CleanKey, ESearchCase::IgnoreCase)
			|| NormalizedPath.Equals(CleanKey, ESearchCase::IgnoreCase);
	}
}

FPGXCommitTagger::FPGXCommitTagger()
{
	InitializeSystemMap();
}

void FPGXCommitTagger::RefreshSystemMap()
{
	SystemMap.Empty();

	// EN: Discover active enabled PGX plugins dynamically rather than hardcoding plugin names
	// ES: Descubrir plugins PGX habilitados dinamicamente en lugar de hardcodear nombres
	for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
	{
		if (!Plugin->IsEnabled())
		{
			continue;
		}

		const FString& PluginName = Plugin->GetName();
		if (PluginName.StartsWith(TEXT("PGX")) && PluginName.Len() > 3)
		{
			SystemMap.Add(PluginName, PluginName.Mid(3));
		}
	}

	// EN: Root project documentation folder / ES: Carpeta raiz de documentacion del proyecto
	SystemMap.Add(TEXT("Docs/"), TEXT("Docs"));
}

void FPGXCommitTagger::InitializeSystemMap()
{
	RefreshSystemMap();
}

TArray<FString> FPGXCommitTagger::DetectSystems(const TArray<FString>& InFilePaths) const
{
	TSet<FString> DetectedSet;
	const UPGXVersionControlSettings* Settings = GetDefault<UPGXVersionControlSettings>();

	for (const FString& RawPath : InFilePaths)
	{
		FString NormalizedPath = RawPath;
		NormalizedPath.ReplaceInline(TEXT("\\"), TEXT("/"));
		NormalizedPath.TrimStartAndEndInline();
		if (NormalizedPath.IsEmpty())
		{
			continue;
		}

		for (const TPair<FString, FString>& Pair : SystemMap)
		{
			if (DoesNormalizedPathMatchSegment(NormalizedPath, Pair.Key))
			{
				DetectedSet.Add(Pair.Value);
			}
		}

		if (Settings)
		{
			for (const TPair<FString, FString>& Pair : Settings->AdditionalSystemTagMappings)
			{
				const FString CustomTag = Pair.Value.TrimStartAndEnd();
				if (!CustomTag.IsEmpty() && DoesNormalizedPathMatchSegment(NormalizedPath, Pair.Key))
				{
					DetectedSet.Add(CustomTag);
				}
			}
		}
	}

	TArray<FString> Result = DetectedSet.Array();
	Result.Sort();
	return Result;
}

FString FPGXCommitTagger::BuildCommitPrefix(const TArray<FString>& InTags) const
{
	if (InTags.IsEmpty()) return FString();

	FString Prefix;
	for (const FString& Tag : InTags)
	{
		Prefix += FString::Printf(TEXT("[%s]"), *Tag);
	}
	return Prefix;
}

FString FPGXCommitTagger::GetCommitTemplate(
	const FString& InChangelistName,
	const TArray<FString>& InTags,
	const FString& InDescription) const
{
	const UPGXVersionControlSettings* Settings = GetDefault<UPGXVersionControlSettings>();
	FString Template = Settings ? Settings->CommitMessageTemplate : TEXT("{PREFIX} {NAME}\n\n{DESC}");

	const FString Prefix = BuildCommitPrefix(InTags);
	Template.ReplaceInline(TEXT("{PREFIX}"), *Prefix);
	Template.ReplaceInline(TEXT("{NAME}"), *InChangelistName);
	Template.ReplaceInline(TEXT("{DESC}"), *InDescription);

	// EN: Clean leading whitespace/blank lines left when {PREFIX} or {DESC} is empty
	// ES: Limpiar espacios iniciales o lineas vacias cuando {PREFIX} o {DESC} esta vacio
	Template.TrimStartAndEndInline();
	return Template;
}

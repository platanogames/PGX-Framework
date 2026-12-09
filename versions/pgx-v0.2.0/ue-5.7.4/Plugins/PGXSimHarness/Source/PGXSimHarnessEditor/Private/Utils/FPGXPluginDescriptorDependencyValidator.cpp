// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Utils/FPGXPluginDescriptorDependencyValidator.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace PGXDescriptorValidatorInternal
{
	void ExtractQuotedTokensOutsideComments(const FString& CSharpSource, TSet<FString>& OutQuotedTokens)
	{
		OutQuotedTokens.Reset();

		const int32 Len = CSharpSource.Len();
		bool bInLineComment = false;
		bool bInBlockComment = false;
		bool bInString = false;
		FString CurrentToken;

		for (int32 i = 0; i < Len; ++i)
		{
			const TCHAR C = CSharpSource[i];
			const TCHAR Next = (i + 1 < Len) ? CSharpSource[i + 1] : TEXT('\0');

			if (bInLineComment)
			{
				if (C == TEXT('\n') || C == TEXT('\r'))
				{
					bInLineComment = false;
				}
				continue;
			}

			if (bInBlockComment)
			{
				if (C == TEXT('*') && Next == TEXT('/'))
				{
					bInBlockComment = false;
					++i;
				}
				continue;
			}

			if (bInString)
			{
				if (C == TEXT('\\') && Next != TEXT('\0'))
				{
					CurrentToken.AppendChar(C);
					CurrentToken.AppendChar(Next);
					++i;
					continue;
				}
				if (C == TEXT('"'))
				{
					OutQuotedTokens.Add(CurrentToken);
					CurrentToken.Reset();
					bInString = false;
					continue;
				}
				CurrentToken.AppendChar(C);
				continue;
			}

			if (C == TEXT('/') && Next == TEXT('/'))
			{
				bInLineComment = true;
				++i;
				continue;
			}
			if (C == TEXT('/') && Next == TEXT('*'))
			{
				bInBlockComment = true;
				++i;
				continue;
			}
			if (C == TEXT('"'))
			{
				bInString = true;
				CurrentToken.Reset();
				continue;
			}
		}
	}
} // namespace PGXDescriptorValidatorInternal

bool FPGXPluginDescriptorDependencyValidator::ValidateBuildModulesDeclaredInDescriptor(
	const FString& BuildCsPath,
	const FString& UPluginPath,
	const TArray<FDependencyCheck>& Checks,
	TArray<FString>& OutIssues,
	bool bCheckExtraneousEnabledPlugins)
{
	FString BuildText;
	FString DescriptorText;
	if (!FFileHelper::LoadFileToString(BuildText, *BuildCsPath))
	{
		OutIssues.Add(FString::Printf(TEXT("[FAIL] Build.cs unreadable: %s"), *BuildCsPath));
		return false;
	}
	if (!FFileHelper::LoadFileToString(DescriptorText, *UPluginPath))
	{
		OutIssues.Add(FString::Printf(TEXT("[FAIL] .uplugin unreadable: %s"), *UPluginPath));
		return false;
	}

	TSharedPtr<FJsonObject> RootJson;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(DescriptorText);
	if (!FJsonSerializer::Deserialize(Reader, RootJson) || !RootJson.IsValid())
	{
		OutIssues.Add(FString::Printf(TEXT("[FAIL] .uplugin is not valid JSON: %s"), *UPluginPath));
		return false;
	}

	TMap<FString, bool> DescriptorPlugins;
	const TArray<TSharedPtr<FJsonValue>>* PluginsArray = nullptr;
	if (RootJson->TryGetArrayField(TEXT("Plugins"), PluginsArray) && PluginsArray)
	{
		for (const TSharedPtr<FJsonValue>& EntryVal : *PluginsArray)
		{
			const TSharedPtr<FJsonObject> EntryObj = EntryVal.IsValid() ? EntryVal->AsObject() : nullptr;
			if (!EntryObj.IsValid())
			{
				continue;
			}

			FString PluginName;
			if (EntryObj->TryGetStringField(TEXT("Name"), PluginName) && !PluginName.IsEmpty())
			{
				bool bEnabled = false;
				EntryObj->TryGetBoolField(TEXT("Enabled"), bEnabled);
				DescriptorPlugins.Add(PluginName, bEnabled);
			}
		}
	}

	TSet<FString> UsedModules;
	PGXDescriptorValidatorInternal::ExtractQuotedTokensOutsideComments(BuildText, UsedModules);

	TSet<FString> ActiveCheckedPlugins;
	bool bPassed = true;
	for (const FDependencyCheck& Check : Checks)
	{
		const bool bUsesModule = UsedModules.Contains(Check.ModuleName);
		if (!bUsesModule)
		{
			continue;
		}

		ActiveCheckedPlugins.Add(Check.PluginName);
		const bool* FoundEnabled = DescriptorPlugins.Find(Check.PluginName);
		if (!FoundEnabled)
		{
			OutIssues.Add(FString::Printf(
				TEXT("[FAIL] Module %s used in Build.cs but plugin %s is missing from .uplugin."),
				*Check.ModuleName, *Check.PluginName));
			bPassed = false;
		}
		else if (!(*FoundEnabled))
		{
			OutIssues.Add(FString::Printf(
				TEXT("[FAIL] Module %s used in Build.cs but plugin %s is marked Enabled=false in .uplugin."),
				*Check.ModuleName, *Check.PluginName));
			bPassed = false;
		}
	}

	if (bCheckExtraneousEnabledPlugins)
	{
		for (const TPair<FString, bool>& Pair : DescriptorPlugins)
		{
			if (Pair.Value && !ActiveCheckedPlugins.Contains(Pair.Key))
			{
				OutIssues.Add(FString::Printf(
					TEXT("[FAIL] Plugin %s is Enabled=true in .uplugin but unused by any checked Build.cs module."),
					*Pair.Key));
				bPassed = false;
			}
		}
	}

	if (bPassed)
	{
		OutIssues.Add(TEXT("[PASS] Build.cs cross-plugin modules are declared and enabled in .uplugin."));
	}
	return bPassed;
}

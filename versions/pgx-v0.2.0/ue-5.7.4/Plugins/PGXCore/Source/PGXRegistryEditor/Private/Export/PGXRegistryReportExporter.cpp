// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Export/PGXRegistryReportExporter.h"
#include "PGXRegistryEditorModule.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"

namespace
{
	bool ResolveConfinedExportPath(const FString& ExportDir, const FString& FileName, FString& OutFullPath)
	{
		OutFullPath.Reset();
		if (FileName.IsEmpty() || FileName == TEXT(".") || FileName == TEXT("..") ||
			FileName.Contains(TEXT("..")) || FileName.Contains(TEXT("/")) || FileName.Contains(TEXT("\\")) ||
			FileName.Contains(TEXT(":")) || FileName.Contains(TEXT("*")) || FileName.Contains(TEXT("?")) ||
			FileName.Contains(TEXT("\"")) || FileName.Contains(TEXT("<")) || FileName.Contains(TEXT(">")) ||
			FileName.Contains(TEXT("|")))
		{
			return false;
		}

		FString RootFull = FPaths::ConvertRelativePathToFull(ExportDir);
		FPaths::NormalizeDirectoryName(RootFull);
		FPaths::CollapseRelativeDirectories(RootFull);
		if (!RootFull.EndsWith(TEXT("/")))
		{
			RootFull += TEXT("/");
		}

		FString Candidate = FPaths::ConvertRelativePathToFull(FPaths::Combine(ExportDir, FileName));
		FPaths::NormalizeFilename(Candidate);
		FPaths::CollapseRelativeDirectories(Candidate);
		if (!Candidate.StartsWith(RootFull, ESearchCase::IgnoreCase))
		{
			return false;
		}

		OutFullPath = Candidate;
		return true;
	}

	FString EscapeCsvField(const FString& RawValue)
	{
		FString Safe = RawValue;
		if (!Safe.IsEmpty())
		{
			const TCHAR First = Safe[0];
			if (First == TEXT('=') || First == TEXT('+') || First == TEXT('-') || First == TEXT('@') ||
				First == TEXT('\t') || First == TEXT('\r'))
			{
				Safe = FString(TEXT("'")) + Safe;
			}
		}
		Safe.ReplaceInline(TEXT("\""), TEXT("\"\""));
		Safe.ReplaceInline(TEXT("\r\n"), TEXT(" "));
		Safe.ReplaceInline(TEXT("\n"), TEXT(" "));
		Safe.ReplaceInline(TEXT("\r"), TEXT(" "));
		return FString::Printf(TEXT("\"%s\""), *Safe);
	}
}

FString FPGXRegistryReportExporter::ExportToJSON(const TArray<FPGXRegistryValidationIssue>& Issues,
	const FString& OptionalFileName)
{
	const FString Dir = GetExportDirectory();
	const FString FileName = OptionalFileName.IsEmpty()
		? FString::Printf(TEXT("validation_report_%s.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")))
		: OptionalFileName;

	FString FullPath;
	if (!ResolveConfinedExportPath(Dir, FileName, FullPath))
	{
		UE_LOG(LogPGXRegistryEditor, Warning, TEXT("PGXRegistryReportExporter: Rejected unsafe JSON report filename [%s]"), *FileName);
		return FString();
	}

	const FString JSONString = BuildJSONString(Issues);

	if (FFileHelper::SaveStringToFile(JSONString, *FullPath))
	{
		UE_LOG(LogPGXRegistryEditor, Log, TEXT("PGXRegistryReportExporter: JSON report saved to [%s]"), *FullPath);
		return FullPath;
	}

	UE_LOG(LogPGXRegistryEditor, Warning, TEXT("PGXRegistryReportExporter: Failed to save JSON report to [%s]"), *FullPath);
	return FString();
}

FString FPGXRegistryReportExporter::ExportToCSV(const TArray<FPGXRegistryValidationIssue>& Issues,
	const FString& OptionalFileName)
{
	const FString Dir = GetExportDirectory();
	const FString FileName = OptionalFileName.IsEmpty()
		? FString::Printf(TEXT("validation_report_%s.csv"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")))
		: OptionalFileName;

	FString FullPath;
	if (!ResolveConfinedExportPath(Dir, FileName, FullPath))
	{
		UE_LOG(LogPGXRegistryEditor, Warning, TEXT("PGXRegistryReportExporter: Rejected unsafe CSV report filename [%s]"), *FileName);
		return FString();
	}

	// EN: Build CSV content with RFC 4180 quoting and spreadsheet formula neutralization
	// ES: Construir contenido CSV con comillas RFC 4180 y neutralizacion de formulas
	FString CSV;
	CSV += TEXT("RuleId,Severity,Table,Row,Key,AssetPath,AutoFixable,Message\n");

	for (const FPGXRegistryValidationIssue& Issue : Issues)
	{
		CSV += FString::Printf(TEXT("%s,%s,%s,%s,%s,%s,%s,%s\n"),
			*EscapeCsvField(Issue.GetRuleIdString()),
			*EscapeCsvField(Issue.GetSeverityString()),
			*EscapeCsvField(Issue.TableName),
			*EscapeCsvField(Issue.RowName.ToString()),
			*EscapeCsvField(Issue.KeyContext),
			*EscapeCsvField(Issue.AssetPath),
			*EscapeCsvField(Issue.bAutoFixable ? TEXT("Yes") : TEXT("No")),
			*EscapeCsvField(Issue.Message));
	}

	if (FFileHelper::SaveStringToFile(CSV, *FullPath))
	{
		UE_LOG(LogPGXRegistryEditor, Log, TEXT("PGXRegistryReportExporter: CSV report saved to [%s]"), *FullPath);
		return FullPath;
	}

	UE_LOG(LogPGXRegistryEditor, Warning, TEXT("PGXRegistryReportExporter: Failed to save CSV report to [%s]"), *FullPath);
	return FString();
}

FString FPGXRegistryReportExporter::GetExportDirectory()
{
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PGXRegistry"));
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	if (!PlatformFile.DirectoryExists(*Dir))
	{
		PlatformFile.CreateDirectoryTree(*Dir);
	}
	return Dir;
}

FString FPGXRegistryReportExporter::BuildJSONString(const TArray<FPGXRegistryValidationIssue>& Issues)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

	// EN: Summary / ES: Resumen
	Root->SetStringField(TEXT("timestamp"), FDateTime::UtcNow().ToIso8601());
	Root->SetNumberField(TEXT("totalIssues"), Issues.Num());

	int32 ErrorCount = 0;
	int32 WarningCount = 0;
	for (const FPGXRegistryValidationIssue& Issue : Issues)
	{
		if (Issue.Severity == EPGXRegistryValidationSeverity::Error) ++ErrorCount;
		else if (Issue.Severity == EPGXRegistryValidationSeverity::Warning) ++WarningCount;
	}
	Root->SetNumberField(TEXT("errorCount"), ErrorCount);
	Root->SetNumberField(TEXT("warningCount"), WarningCount);

	// EN: Issues array / ES: Array de problemas
	TArray<TSharedPtr<FJsonValue>> IssuesArray;
	for (const FPGXRegistryValidationIssue& Issue : Issues)
	{
		TSharedRef<FJsonObject> IssueObj = MakeShared<FJsonObject>();
		IssueObj->SetStringField(TEXT("ruleId"), Issue.GetRuleIdString());
		IssueObj->SetStringField(TEXT("severity"), Issue.GetSeverityString());
		IssueObj->SetStringField(TEXT("table"), Issue.TableName);
		IssueObj->SetStringField(TEXT("row"), Issue.RowName.ToString());
		IssueObj->SetStringField(TEXT("key"), Issue.KeyContext);
		IssueObj->SetStringField(TEXT("assetPath"), Issue.AssetPath);
		IssueObj->SetBoolField(TEXT("autoFixable"), Issue.bAutoFixable);
		IssueObj->SetStringField(TEXT("message"), Issue.Message);
		IssuesArray.Add(MakeShared<FJsonValueObject>(IssueObj));
	}
	Root->SetArrayField(TEXT("issues"), IssuesArray);

	// EN: Serialize / ES: Serializar
	FString OutputString;
	TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&OutputString);
	FJsonSerializer::Serialize(Root, Writer);
	return OutputString;
}

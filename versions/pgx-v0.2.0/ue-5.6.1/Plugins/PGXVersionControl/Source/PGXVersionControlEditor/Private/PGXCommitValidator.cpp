// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXCommitValidator.h"
#include "Logging/PGXLogMacros.h"
#include "PGXVersionControlSettings.h"
#include "PGXVersionControlEditor.h"
#include "Utils/PGXEditorPathGuard.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Internationalization/Regex.h"

namespace
{
	int32 PGXCalculateLineNumber(const FString& InContent, const int32 InIndex)
	{
		int32 LineNum = 1;
		const int32 ClampedIndex = FMath::Clamp(InIndex, 0, InContent.Len());
		for (int32 Index = 0; Index < ClampedIndex; ++Index)
		{
			if (InContent[Index] == TEXT('\n'))
			{
				++LineNum;
			}
		}
		return LineNum;
	}

	/**
	 * EN: Replace comments (and optionally string literals) with spaces while keeping newlines
	 *     intact so character offsets map 1:1 to original source line numbers.
	 * ES: Reemplazar comentarios (y opcionalmente strings) con espacios preservando saltos de linea
	 *     para mantener numeros de linea exactos 1:1.
	 */
	FString StripCommentsPreservingLines(const FString& InContent, bool bStripStringLiterals)
	{
		FString Out;
		Out.Reserve(InContent.Len());

		const int32 Len = InContent.Len();
		bool bInLineComment = false;
		bool bInBlockComment = false;
		bool bInString = false;
		bool bInChar = false;

		for (int32 i = 0; i < Len; ++i)
		{
			const TCHAR C = InContent[i];
			const TCHAR Next = (i + 1 < Len) ? InContent[i + 1] : TEXT('\0');

			if (bInLineComment)
			{
				if (C == TEXT('\n'))
				{
					bInLineComment = false;
					Out.AppendChar(TEXT('\n'));
				}
				else if (C == TEXT('\r'))
				{
					Out.AppendChar(TEXT('\r'));
				}
				else
				{
					Out.AppendChar(TEXT(' '));
				}
				continue;
			}

			if (bInBlockComment)
			{
				if (C == TEXT('*') && Next == TEXT('/'))
				{
					Out.AppendChar(TEXT(' '));
					Out.AppendChar(TEXT(' '));
					++i;
					bInBlockComment = false;
				}
				else if (C == TEXT('\n') || C == TEXT('\r'))
				{
					Out.AppendChar(C);
				}
				else
				{
					Out.AppendChar(TEXT(' '));
				}
				continue;
			}

			if (bInString)
			{
				if (C == TEXT('\\') && Next != TEXT('\0'))
				{
					Out.AppendChar(bStripStringLiterals ? TEXT(' ') : C);
					if (Next == TEXT('\n') || Next == TEXT('\r'))
					{
						Out.AppendChar(Next);
					}
					else
					{
						Out.AppendChar(bStripStringLiterals ? TEXT(' ') : Next);
					}
					++i;
					continue;
				}
				if (C == TEXT('"'))
				{
					bInString = false;
				}
				Out.AppendChar((bStripStringLiterals && C != TEXT('\n') && C != TEXT('\r')) ? TEXT(' ') : C);
				continue;
			}

			if (bInChar)
			{
				if (C == TEXT('\\') && Next != TEXT('\0'))
				{
					Out.AppendChar(bStripStringLiterals ? TEXT(' ') : C);
					Out.AppendChar((bStripStringLiterals && Next != TEXT('\n') && Next != TEXT('\r')) ? TEXT(' ') : Next);
					++i;
					continue;
				}
				if (C == TEXT('\''))
				{
					bInChar = false;
				}
				Out.AppendChar((bStripStringLiterals && C != TEXT('\n') && C != TEXT('\r')) ? TEXT(' ') : C);
				continue;
			}

			if (C == TEXT('/') && Next == TEXT('/'))
			{
				bInLineComment = true;
				Out.AppendChar(TEXT(' '));
				Out.AppendChar(TEXT(' '));
				++i;
				continue;
			}

			if (C == TEXT('/') && Next == TEXT('*'))
			{
				bInBlockComment = true;
				Out.AppendChar(TEXT(' '));
				Out.AppendChar(TEXT(' '));
				++i;
				continue;
			}

			if (C == TEXT('"'))
			{
				bInString = true;
				Out.AppendChar(bStripStringLiterals ? TEXT(' ') : C);
				continue;
			}

			if (C == TEXT('\''))
			{
				bInChar = true;
				Out.AppendChar(bStripStringLiterals ? TEXT(' ') : C);
				continue;
			}

			Out.AppendChar(C);
		}

		return Out;
	}

	/**
	 * EN: Build per-character mask indicating whether index lies inside a class/struct body
	 *     directly (not inside a nested function/lambda body `{ ... }`).
	 * ES: Construir mascara por caracter indicando si pertenece a cuerpo de clase/struct
	 *     (excluyendo cuerpos de funcion o lambda `{ ... }`).
	 */
	TArray<bool> BuildTypeMemberScopeMask(const FString& SanitizedCode)
	{
		const int32 Len = SanitizedCode.Len();
		TArray<bool> Mask;
		Mask.Init(false, Len);

		enum class EBraceKind : uint8
		{
			TypeDecl,
			Other
		};

		TArray<EBraceKind> ScopeStack;
		bool bSawTypeKeyword = false;
		FString CurrentIdent;

		int32 ParenDepth = 0;
		auto FlushIdent = [&CurrentIdent, &bSawTypeKeyword, &ParenDepth]()
		{
			if (ParenDepth == 0 && (CurrentIdent == TEXT("class") || CurrentIdent == TEXT("struct")))
			{
				bSawTypeKeyword = true;
			}
			CurrentIdent.Reset();
		};

		for (int32 i = 0; i < Len; ++i)
		{
			const TCHAR C = SanitizedCode[i];
			const bool bCurrentlyInTypeScope = ScopeStack.Num() > 0 && ScopeStack.Last() == EBraceKind::TypeDecl;
			Mask[i] = bCurrentlyInTypeScope;

			if (FChar::IsAlnum(C) || C == TEXT('_'))
			{
				CurrentIdent.AppendChar(C);
				continue;
			}

			FlushIdent();

			if (C == TEXT('('))
			{
				++ParenDepth;
				bSawTypeKeyword = false;
			}
			else if (C == TEXT(')'))
			{
				if (ParenDepth > 0)
				{
					--ParenDepth;
				}
				bSawTypeKeyword = false;
			}
			else if (C == TEXT('{'))
			{
				ScopeStack.Add(bSawTypeKeyword ? EBraceKind::TypeDecl : EBraceKind::Other);
				bSawTypeKeyword = false;
			}
			else if (C == TEXT('}'))
			{
				if (ScopeStack.Num() > 0)
				{
					ScopeStack.Pop();
				}
				bSawTypeKeyword = false;
			}
			else if (C == TEXT(';') || C == TEXT('='))
			{
				bSawTypeKeyword = false;
			}
		}

		return Mask;
	}

	bool PGXHasPrecedingUPropertyAnnotation(const FString& SanitizedCode, const int32 DeclarationIdx)
	{
		// Walk backward from DeclarationIdx to the end of the previous member/block boundary (;, {, }, or access specifier ':')
		int32 ScanStart = 0;
		for (int32 i = DeclarationIdx - 1; i >= 0; --i)
		{
			const TCHAR C = SanitizedCode[i];
			if (C == TEXT(';') || C == TEXT('{') || C == TEXT('}'))
			{
				ScanStart = i + 1;
				break;
			}
			// Access specifier colon like "public:" or "private:" (ignore "::")
			if (C == TEXT(':'))
			{
				const TCHAR Prev = (i > 0) ? SanitizedCode[i - 1] : TEXT('\0');
				const TCHAR Next = (i + 1 < SanitizedCode.Len()) ? SanitizedCode[i + 1] : TEXT('\0');
				if (Prev != TEXT(':') && Next != TEXT(':'))
				{
					ScanStart = i + 1;
					break;
				}
			}
		}

		const FString Preamble = SanitizedCode.Mid(ScanStart, FMath::Max(0, DeclarationIdx - ScanStart));
		static const FRegexPattern UPropPattern(TEXT("\\bUPROPERTY\\s*\\("));
		FRegexMatcher Matcher(UPropPattern, Preamble);
		return Matcher.FindNext();
	}

	FString FindNearestBuildCsFile(const FString& SourceFilePath)
	{
		FString Dir = FPaths::GetPath(SourceFilePath);
		for (int32 Depth = 0; Depth < 8 && !Dir.IsEmpty(); ++Depth)
		{
			TArray<FString> FoundBuildFiles;
			IFileManager::Get().FindFiles(FoundBuildFiles, *(Dir / TEXT("*.Build.cs")), true, false);
			if (FoundBuildFiles.Num() > 0)
			{
				FoundBuildFiles.Sort();
				return Dir / FoundBuildFiles[0];
			}

			const FString ParentDir = FPaths::GetPath(Dir);
			if (ParentDir == Dir)
			{
				break;
			}
			Dir = ParentDir;
		}
		return FString();
	}

	TSet<FString> ExtractDeclaredBuildCsModules(const FString& BuildCsContent)
	{
		TSet<FString> Declared;
		static const FRegexPattern QuotedModulePattern(TEXT("\"([A-Za-z0-9_]+)\""));
		FRegexMatcher Matcher(QuotedModulePattern, BuildCsContent);
		while (Matcher.FindNext())
		{
			Declared.Add(Matcher.GetCaptureGroup(1));
		}
		return Declared;
	}
} // namespace

bool FPGXCommitValidator::ResolveGuardedSourcePath(const FString& InFilePath, FString& OutSafePath) const
{
	if (InFilePath.IsEmpty() || InFilePath.Contains(TEXT("..")))
	{
		return false;
	}

	const FString Candidate = FPaths::IsRelative(InFilePath)
		? FPaths::Combine(FPaths::ProjectDir(), InFilePath)
		: InFilePath;

	FString GuardError;
	return FPGXEditorPathGuard::IsPathStrictlyUnderRoot(Candidate, FPaths::ProjectDir(), OutSafePath, &GuardError)
		|| FPGXEditorPathGuard::IsPathStrictlyUnderRoot(Candidate, FPaths::ProjectSavedDir(), OutSafePath, &GuardError)
		|| FPGXEditorPathGuard::IsPathStrictlyUnderRoot(Candidate, FPaths::ProjectIntermediateDir(), OutSafePath, &GuardError);
}

bool FPGXCommitValidator::IsPGXSourceFile(const FString& InFilePath) const
{
	if (!InFilePath.EndsWith(TEXT(".h")) && !InFilePath.EndsWith(TEXT(".cpp")))
	{
		return false;
	}

	FString Normalized = InFilePath;
	Normalized.ReplaceInline(TEXT("\\"), TEXT("/"));
	if (Normalized.Contains(TEXT("..")))
	{
		return false;
	}

	// Compute relative portion under allowed project workspace dirs so root directory names do not false-match
	auto StripRootPrefix = [](const FString& AbsOrRel, const FString& RootDir, FString& OutRel) -> bool
	{
		FString SafePath;
		FString DummyErr;
		if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(AbsOrRel, RootDir, SafePath, &DummyErr))
		{
			return false;
		}

		FString NormRoot = FPaths::ConvertRelativePathToFull(RootDir);
		FPaths::NormalizeDirectoryName(NormRoot);
		if (SafePath.Len() > NormRoot.Len() + 1)
		{
			OutRel = SafePath.Mid(NormRoot.Len() + 1);
			return true;
		}
		return false;
	};

	const FString Candidate = FPaths::IsRelative(Normalized)
		? FPaths::Combine(FPaths::ProjectDir(), Normalized)
		: Normalized;

	FString RelPath;
	if (StripRootPrefix(Candidate, FPaths::ProjectDir(), RelPath)
		|| StripRootPrefix(Candidate, FPaths::ProjectSavedDir(), RelPath)
		|| StripRootPrefix(Candidate, FPaths::ProjectIntermediateDir(), RelPath))
	{
		if (RelPath.StartsWith(TEXT("Plugins/PGX"), ESearchCase::IgnoreCase)
			|| RelPath.Contains(TEXT("/Plugins/PGX"), ESearchCase::IgnoreCase)
			|| RelPath.StartsWith(TEXT("Source/PGX"), ESearchCase::IgnoreCase)
			|| RelPath.Contains(TEXT("PGXVersionControlAutomation/"), ESearchCase::IgnoreCase)
			|| RelPath.Contains(TEXT("PGXVersionControlTests/"), ESearchCase::IgnoreCase))
		{
			return true;
		}

		const FString CleanFile = FPaths::GetCleanFilename(RelPath);
		return CleanFile.StartsWith(TEXT("PGX"), ESearchCase::CaseSensitive);
	}

	return false;
}

TArray<FPGXValidationIssue> FPGXCommitValidator::Validate(const TArray<FString>& InFilePaths) const
{
	TArray<FPGXValidationIssue> Issues;
	const UPGXVersionControlSettings* Settings = GetDefault<UPGXVersionControlSettings>();
	if (!Settings || !Settings->bEnablePreSubmitValidation)
	{
		return Issues;
	}

	for (const FString& FilePath : InFilePaths)
	{
		if (!IsPGXSourceFile(FilePath))
		{
			continue;
		}

		FString SafePath;
		if (!ResolveGuardedSourcePath(FilePath, SafePath))
		{
			PGX_LOG_WARNING(LogPGXVersionControl, TEXT("CommitValidator: Rejected outside or traversal path '%s'"), *FilePath);
			continue;
		}

		FString Content;
		if (!FFileHelper::LoadFileToString(Content, *SafePath))
		{
			PGX_LOG_WARNING(LogPGXVersionControl, TEXT("CommitValidator: Cannot read file %s — skipping."), *SafePath);
			continue;
		}

		if (Settings->bValidateLogCategories)
		{
			ValidateLogCategories(FilePath, Content, Issues);
		}

		if (Settings->bValidateDelegateSymmetry)
		{
			ValidateDelegateSymmetry(FilePath, Content, Issues);
		}

		if (Settings->bValidateBuildCsDeps)
		{
			ValidateBuildCsDeps(SafePath, Content, Issues);
		}

		if (Settings->bValidateNamingConventions)
		{
			ValidateNamingConventions(FilePath, Content, Issues);
		}

		if (Settings->bValidateUPropertyAnnotation)
		{
			ValidateUPropertyAnnotation(FilePath, Content, Issues);
		}
	}

	return Issues;
}

void FPGXCommitValidator::ValidateLogCategories(const FString& InFilePath, const FString& InContent, TArray<FPGXValidationIssue>& OutIssues) const
{
	// EN: [Operational] Search for LogTemp identifier outside comments and string literals
	// ES: [Operational] Buscar identificador LogTemp fuera de comentarios y literales string
	const FString Sanitized = StripCommentsPreservingLines(InContent, true);
	static const FRegexPattern LogTempPattern(TEXT("\\bLogTemp\\b"));
	FRegexMatcher Matcher(LogTempPattern, Sanitized);

	while (Matcher.FindNext())
	{
		const int32 Idx = Matcher.GetMatchBeginning();
		const int32 LineNum = PGXCalculateLineNumber(InContent, Idx);

		FPGXValidationIssue Issue;
		Issue.Severity = EPGXValidationSeverity::Warning;
		Issue.Confidence = EPGXValidationConfidence::Operational;
		Issue.RuleId = TEXT("Log.TempUsed");
		Issue.Message = FString::Printf(TEXT("LogTemp found at line %d — use LogPGX{System} instead (S7)"), LineNum);
		Issue.FilePath = InFilePath;
		Issue.LineNumber = LineNum;
		OutIssues.Add(MoveTemp(Issue));
	}
}

void FPGXCommitValidator::ValidateDelegateSymmetry(const FString& InFilePath, const FString& InContent, TArray<FPGXValidationIssue>& OutIssues) const
{
	// EN: [Partial] Same-file scan — look for delegate binds without delegate teardown
	// ES: [Partial] Scan mismo archivo — buscar binds de delegado sin teardown de delegado
	const FString Sanitized = StripCommentsPreservingLines(InContent, true);

	static const FRegexPattern BindPattern(
		TEXT("\\b(?:AddUObject|AddRaw|AddLambda|AddSP|AddDynamic|AddUniqueDynamic|BindUObject|BindRaw|BindLambda|BindSP)\\s*\\("));
	FRegexMatcher BindMatcher(BindPattern, Sanitized);
	if (!BindMatcher.FindNext())
	{
		return;
	}

	const int32 FirstBindLine = PGXCalculateLineNumber(InContent, BindMatcher.GetMatchBeginning());

	static const FRegexPattern TeardownPattern(
		TEXT("\\b(?:RemoveAll|RemoveDynamic|RemoveUObject|RemoveAllFrom|Unbind|Unregister)\\s*\\("));
	static const FRegexPattern DelegateHandleRemovePattern(
		TEXT("\\bFDelegateHandle\\b[\\s\\S]*\\.Remove\\s*\\("));

	FRegexMatcher TeardownMatcher(TeardownPattern, Sanitized);
	FRegexMatcher HandleRemoveMatcher(DelegateHandleRemovePattern, Sanitized);

	if (!TeardownMatcher.FindNext() && !HandleRemoveMatcher.FindNext())
	{
		FPGXValidationIssue Issue;
		Issue.Severity = EPGXValidationSeverity::Warning;
		Issue.Confidence = EPGXValidationConfidence::HeuristicPartial;
		Issue.RuleId = TEXT("Delegate.NoUnbind");
		Issue.Message = TEXT("[Partial] Delegate bind found without corresponding RemoveAll/RemoveDynamic/Unbind in same file (S1)");
		Issue.FilePath = InFilePath;
		Issue.LineNumber = FirstBindLine;
		OutIssues.Add(MoveTemp(Issue));
	}
}

void FPGXCommitValidator::ValidateBuildCsDeps(const FString& InFilePath, const FString& InContent, TArray<FPGXValidationIssue>& OutIssues) const
{
	// EN: [Partial] Check #include PGX module directives against nearest Build.cs declarations
	// ES: [Partial] Verificar directivas #include de modulos PGX contra declaraciones en Build.cs cercano
	if (!InFilePath.EndsWith(TEXT(".cpp")))
	{
		return;
	}

	const FString CommentsStripped = StripCommentsPreservingLines(InContent, false);
	static const FRegexPattern IncludePattern(TEXT("#include\\s+\"(PGX\\w+(?:Runtime|Editor)?)/"));
	FRegexMatcher Matcher(IncludePattern, CommentsStripped);

	TArray<TPair<FString, int32>> IncludedModules;
	TSet<FString> SeenModuleNames;
	while (Matcher.FindNext())
	{
		const FString ModuleName = Matcher.GetCaptureGroup(1);
		if (!SeenModuleNames.Contains(ModuleName))
		{
			SeenModuleNames.Add(ModuleName);
			IncludedModules.Emplace(ModuleName, PGXCalculateLineNumber(InContent, Matcher.GetMatchBeginning()));
		}
	}

	if (IncludedModules.IsEmpty())
	{
		return;
	}

	const FString BuildCsPath = FindNearestBuildCsFile(InFilePath);
	FString BuildCsContent;
	if (!BuildCsPath.IsEmpty() && FFileHelper::LoadFileToString(BuildCsContent, *BuildCsPath))
	{
		const FString OwnModuleName = FPaths::GetBaseFilename(FPaths::GetBaseFilename(BuildCsPath));
		const TSet<FString> DeclaredDeps = ExtractDeclaredBuildCsModules(BuildCsContent);

		for (const TPair<FString, int32>& ModPair : IncludedModules)
		{
			if (ModPair.Key != OwnModuleName && !DeclaredDeps.Contains(ModPair.Key))
			{
				FPGXValidationIssue Issue;
				Issue.Severity = EPGXValidationSeverity::Warning;
				Issue.Confidence = EPGXValidationConfidence::HeuristicPartial;
				Issue.RuleId = TEXT("BuildCs.MissingDep");
				Issue.Message = FString::Printf(
					TEXT("[Partial] #include references module '%s' not listed in %s (S3)"),
					*ModPair.Key, *FPaths::GetCleanFilename(BuildCsPath));
				Issue.FilePath = InFilePath;
				Issue.LineNumber = ModPair.Value;
				OutIssues.Add(MoveTemp(Issue));
			}
		}
		return;
	}

	// Fallback when no Build.cs exists adjacent to synthetic test files
	if (IncludedModules.Num() > 3)
	{
		FPGXValidationIssue Issue;
		Issue.Severity = EPGXValidationSeverity::Info;
		Issue.Confidence = EPGXValidationConfidence::HeuristicPartial;
		Issue.RuleId = TEXT("BuildCs.MissingDep");
		Issue.Message = FString::Printf(TEXT("[Partial] File includes %d PGX modules — verify Build.cs has all deps (S3)"), IncludedModules.Num());
		Issue.FilePath = InFilePath;
		Issue.LineNumber = IncludedModules[0].Value;
		OutIssues.Add(MoveTemp(Issue));
	}
}

void FPGXCommitValidator::ValidateNamingConventions(const FString& InFilePath, const FString& InContent, TArray<FPGXValidationIssue>& OutIssues) const
{
	// EN: [Partial] Check UCLASS/USTRUCT/exported type definitions in PGX headers for PGX prefix
	// ES: [Partial] Verificar definiciones UCLASS/USTRUCT/tipos exportados en headers PGX para prefijo PGX
	if (!InFilePath.EndsWith(TEXT(".h")))
	{
		return;
	}

	const FString Sanitized = StripCommentsPreservingLines(InContent, true);
	static const FRegexPattern TypeDeclPattern(
		TEXT("(?:class|struct)\\s+(?:\\w+_API\\s+)?(U|A|F|S)([A-Z]\\w*)(?:\\s+final)?\\s*(?::|\\{)"));
	FRegexMatcher Matcher(TypeDeclPattern, Sanitized);

	while (Matcher.FindNext())
	{
		const FString Prefix = Matcher.GetCaptureGroup(1);
		const FString Name = Matcher.GetCaptureGroup(2);
		if (Name.StartsWith(TEXT("PGX")))
		{
			continue;
		}

		// Require either *_API export or preceding UCLASS/USTRUCT macro so helper internal structs aren't noisy
		const int32 MatchStart = Matcher.GetMatchBeginning();
		const int32 LookbackStart = FMath::Max(0, MatchStart - 320);
		const FString Lookback = Sanitized.Mid(LookbackStart, MatchStart - LookbackStart);
		const FString FullDecl = Matcher.GetCaptureGroup(0);
		const bool bHasApi = FullDecl.Contains(TEXT("_API"));
		const bool bHasUhtMacro = Lookback.Contains(TEXT("UCLASS(")) || Lookback.Contains(TEXT("USTRUCT("));
		if (!bHasApi && !bHasUhtMacro)
		{
			continue;
		}

		const int32 LineNum = PGXCalculateLineNumber(InContent, MatchStart);
		FPGXValidationIssue Issue;
		Issue.Severity = EPGXValidationSeverity::Info;
		Issue.Confidence = EPGXValidationConfidence::HeuristicPartial;
		Issue.RuleId = TEXT("Naming.BadPrefix");
		Issue.Message = FString::Printf(
			TEXT("[Partial] Type %s%s missing PGX prefix at line %d (convention: %sPGX%s)"),
			*Prefix, *Name, LineNum, *Prefix, *Name);
		Issue.FilePath = InFilePath;
		Issue.LineNumber = LineNum;
		OutIssues.Add(MoveTemp(Issue));
	}
}

void FPGXCommitValidator::ValidateUPropertyAnnotation(const FString& InFilePath, const FString& InContent, TArray<FPGXValidationIssue>& OutIssues) const
{
	// EN: [Partial] Heuristic — check class/struct member UObject pointers (raw or TObjectPtr) for UPROPERTY
	// ES: [Partial] Heuristica — verificar miembros puntero UObject (raw o TObjectPtr) sin UPROPERTY
	if (!InFilePath.EndsWith(TEXT(".h")))
	{
		return;
	}

	const FString Sanitized = StripCommentsPreservingLines(InContent, true);
	const TArray<bool> TypeScopeMask = BuildTypeMemberScopeMask(Sanitized);

	static const FRegexPattern PtrMemberPattern(
		TEXT("(?:^|\\n)[ \\t]*(?:(?:const[ \\t]+)?(?:U|A)\\w+\\s*\\*|TObjectPtr\\s*<\\s*(?:const\\s+)?(?:U|A)\\w+\\s*>)\\s+\\w+(?:\\s*=[^;\\n]*)?;"));
	FRegexMatcher Matcher(PtrMemberPattern, Sanitized);

	while (Matcher.FindNext())
	{
		const FString Match = Matcher.GetCaptureGroup(0);
		const int32 MatchBeginning = Matcher.GetMatchBeginning();
		if (MatchBeginning == INDEX_NONE)
		{
			continue;
		}

		int32 DeclarationOffset = 0;
		while (DeclarationOffset < Match.Len() && FChar::IsWhitespace(Match[DeclarationOffset]))
		{
			++DeclarationOffset;
		}
		const int32 DeclarationIdx = MatchBeginning + DeclarationOffset;
		if (!TypeScopeMask.IsValidIndex(DeclarationIdx) || !TypeScopeMask[DeclarationIdx])
		{
			continue;
		}

		if (!PGXHasPrecedingUPropertyAnnotation(Sanitized, DeclarationIdx))
		{
			const int32 LineNum = PGXCalculateLineNumber(InContent, DeclarationIdx);
			FPGXValidationIssue Issue;
			Issue.Severity = EPGXValidationSeverity::Warning;
			Issue.Confidence = EPGXValidationConfidence::HeuristicPartial;
			Issue.RuleId = TEXT("UProperty.MissingTag");
			Issue.Message = FString::Printf(
				TEXT("[Partial] Possible UObject pointer member without UPROPERTY annotation at line %d: %s (S0)"),
				LineNum, *Match.TrimStartAndEnd());
			Issue.FilePath = InFilePath;
			Issue.LineNumber = LineNum;
			OutIssues.Add(MoveTemp(Issue));
		}
	}
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Utils/PGXEditorPathGuard.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#elif PLATFORM_UNIX || PLATFORM_MAC
#include <cerrno>
#include <sys/stat.h>
#endif

namespace
{
	bool HasControlOrForbiddenChars(const FString& Segment, bool bAllowColon)
	{
		for (const TCHAR Ch : Segment)
		{
			if (Ch < 32 || Ch == 127)
			{
				return true;
			}
			switch (Ch)
			{
			case TEXT('<'):
			case TEXT('>'):
			case TEXT('"'):
			case TEXT('|'):
			case TEXT('?'):
			case TEXT('*'):
				return true;
			case TEXT(':'):
				if (!bAllowColon)
				{
					return true;
				}
				break;
			default:
				break;
			}
		}
		return false;
	}

	bool IsWindowsReservedDeviceName(const FString& Segment)
	{
		FString Stem = Segment;
		int32 DotIndex = INDEX_NONE;
		if (Stem.FindChar(TEXT('.'), DotIndex))
		{
			Stem = Stem.Left(DotIndex);
		}
		Stem = Stem.ToUpper();

		static const TSet<FString> ReservedNames = {
			TEXT("CON"), TEXT("PRN"), TEXT("AUX"), TEXT("NUL"),
			TEXT("COM1"), TEXT("COM2"), TEXT("COM3"), TEXT("COM4"), TEXT("COM5"),
			TEXT("COM6"), TEXT("COM7"), TEXT("COM8"), TEXT("COM9"),
			TEXT("LPT1"), TEXT("LPT2"), TEXT("LPT3"), TEXT("LPT4"), TEXT("LPT5"),
			TEXT("LPT6"), TEXT("LPT7"), TEXT("LPT8"), TEXT("LPT9")
		};
		return ReservedNames.Contains(Stem);
	}

	FString NormalizeCanonicalDir(const FString& InPath)
	{
		FString Normalized = FPaths::ConvertRelativePathToFull(InPath);
		FPaths::NormalizeFilename(Normalized);
		FPaths::CollapseRelativeDirectories(Normalized);
		while (Normalized.Len() > 1 && Normalized.EndsWith(TEXT("/")))
		{
			// Preserve Windows drive root "C:/"
			if (Normalized.Len() == 3 && Normalized[1] == TEXT(':'))
			{
				break;
			}
			Normalized.LeftChopInline(1);
		}
		return Normalized;
	}

	void SetError(FString* OutError, const FString& Message)
	{
		if (OutError)
		{
			*OutError = Message;
		}
	}

	enum class EPhysicalComponentState : uint8
	{
		Safe,
		Missing,
		LinkOrReparsePoint,
		Unverifiable
	};

	EPhysicalComponentState GetPhysicalComponentState(const FString& Path, FString& OutDetail)
	{
#if PLATFORM_WINDOWS
		const DWORD Attributes = ::GetFileAttributesW(*Path);
		if (Attributes == INVALID_FILE_ATTRIBUTES)
		{
			const DWORD LastError = ::GetLastError();
			if (LastError == ERROR_FILE_NOT_FOUND || LastError == ERROR_PATH_NOT_FOUND)
			{
				return EPhysicalComponentState::Missing;
			}

			OutDetail = FString::Printf(TEXT("GetFileAttributesW failed with error %lu"), LastError);
			return EPhysicalComponentState::Unverifiable;
		}

		return (Attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0
			? EPhysicalComponentState::LinkOrReparsePoint
			: EPhysicalComponentState::Safe;
#elif PLATFORM_UNIX || PLATFORM_MAC
		const FTCHARToUTF8 Utf8Path(*Path);
		struct stat StatBuffer;
		if (::lstat(Utf8Path.Get(), &StatBuffer) == 0)
		{
			return S_ISLNK(StatBuffer.st_mode)
				? EPhysicalComponentState::LinkOrReparsePoint
				: EPhysicalComponentState::Safe;
		}

		const int32 LastError = errno;
		if (LastError == ENOENT || LastError == ENOTDIR)
		{
			return EPhysicalComponentState::Missing;
		}

		OutDetail = FString::Printf(TEXT("lstat failed with error %d"), LastError);
		return EPhysicalComponentState::Unverifiable;
#else
		OutDetail = TEXT("physical link inspection is unsupported on this platform");
		return EPhysicalComponentState::Unverifiable;
#endif
	}

	bool ValidateExistingComponentsDoNotLink(
		const FString& CanonicalRoot,
		const FString& RelativeRemainder,
		FString* OutError)
	{
		TArray<FString> Segments;
		RelativeRemainder.ParseIntoArray(Segments, TEXT("/"), /*bCullEmpty=*/true);

		FString CurrentPath = CanonicalRoot;
		for (const FString& Segment : Segments)
		{
			CurrentPath = FPaths::Combine(CurrentPath, Segment);

			FString Detail;
			switch (GetPhysicalComponentState(CurrentPath, Detail))
			{
			case EPhysicalComponentState::Safe:
				break;
			case EPhysicalComponentState::Missing:
				// No deeper component can exist until this missing component is created.
				return true;
			case EPhysicalComponentState::LinkOrReparsePoint:
				SetError(OutError, FString::Printf(
					TEXT("Path component '%s' is a symbolic link, junction, or reparse point."),
					*CurrentPath));
				return false;
			case EPhysicalComponentState::Unverifiable:
			default:
				SetError(OutError, FString::Printf(
					TEXT("Cannot verify physical path component '%s' (%s)."),
					*CurrentPath,
					*Detail));
				return false;
			}
		}

		return true;
	}
}

bool FPGXEditorPathGuard::IsSafeFileName(const FString& FileName, FString* OutError)
{
	if (FileName.IsEmpty())
	{
		SetError(OutError, TEXT("Filename is empty."));
		return false;
	}
	if (FileName == TEXT(".") || FileName == TEXT("..") || FileName.Contains(TEXT("..")))
	{
		SetError(OutError, TEXT("Filename contains invalid traversal tokens."));
		return false;
	}
	if (FileName.Contains(TEXT("/")) || FileName.Contains(TEXT("\\")))
	{
		SetError(OutError, TEXT("Filename must not contain path separators."));
		return false;
	}
	if (HasControlOrForbiddenChars(FileName, /*bAllowColon=*/false))
	{
		SetError(OutError, TEXT("Filename contains forbidden or control characters."));
		return false;
	}
	if (FileName.EndsWith(TEXT(" ")) || FileName.EndsWith(TEXT(".")))
	{
		SetError(OutError, TEXT("Filename must not end with a space or dot."));
		return false;
	}
	if (IsWindowsReservedDeviceName(FileName))
	{
		SetError(OutError, TEXT("Filename uses a reserved OS device name."));
		return false;
	}
	return true;
}

bool FPGXEditorPathGuard::SanitizeRelativeSubPath(
	const FString& RelativePath,
	FString& OutNormalizedRelativePath,
	FString* OutError)
{
	OutNormalizedRelativePath.Reset();
	if (RelativePath.IsEmpty())
	{
		SetError(OutError, TEXT("Relative path is empty."));
		return false;
	}

	FString Normalized = RelativePath;
	Normalized.ReplaceInline(TEXT("\\"), TEXT("/"));

	if (Normalized.StartsWith(TEXT("/")) || FPaths::IsDrive(Normalized)
		|| (Normalized.Len() >= 2 && FChar::IsAlpha(Normalized[0]) && Normalized[1] == TEXT(':')))
	{
		SetError(OutError, TEXT("Absolute or drive-qualified paths are not allowed."));
		return false;
	}

	TArray<FString> Segments;
	Normalized.ParseIntoArray(Segments, TEXT("/"), /*bCullEmpty=*/false);
	if (Segments.IsEmpty())
	{
		SetError(OutError, TEXT("Relative path contains no segments."));
		return false;
	}

	TArray<FString> CleanSegments;
	CleanSegments.Reserve(Segments.Num());
	for (const FString& Segment : Segments)
	{
		if (Segment.IsEmpty())
		{
			// Allow a single trailing slash by skipping only a final empty segment? Reject empty interior segments.
			if (&Segment == &Segments.Last() && CleanSegments.Num() > 0)
			{
				continue;
			}
			SetError(OutError, TEXT("Relative path contains an empty segment."));
			return false;
		}
		if (Segment == TEXT(".") || Segment == TEXT(".."))
		{
			SetError(OutError, TEXT("Relative path contains traversal segment ('.' or '..')."));
			return false;
		}
		if (HasControlOrForbiddenChars(Segment, /*bAllowColon=*/false))
		{
			SetError(OutError, TEXT("Relative path segment contains forbidden or control characters."));
			return false;
		}
		if (Segment.EndsWith(TEXT(" ")) || Segment.EndsWith(TEXT(".")))
		{
			SetError(OutError, TEXT("Relative path segment ends with space or dot."));
			return false;
		}
		if (IsWindowsReservedDeviceName(Segment))
		{
			SetError(OutError, TEXT("Relative path segment uses a reserved OS device name."));
			return false;
		}
		CleanSegments.Add(Segment);
	}

	if (CleanSegments.IsEmpty())
	{
		SetError(OutError, TEXT("Relative path resolved to empty."));
		return false;
	}

	OutNormalizedRelativePath = FString::Join(CleanSegments, TEXT("/"));
	return true;
}

bool FPGXEditorPathGuard::IsPathStrictlyUnderRoot(
	const FString& CandidatePath,
	const FString& AllowedRootDir,
	FString& OutNormalizedPath,
	FString* OutError,
	bool bAllowEqualToRoot)
{
	OutNormalizedPath.Reset();
	if (CandidatePath.IsEmpty() || AllowedRootDir.IsEmpty())
	{
		SetError(OutError, TEXT("Candidate path or allowed root directory is empty."));
		return false;
	}

	// Reject explicit control characters before normalization
	for (const TCHAR Ch : CandidatePath)
	{
		if (Ch < 32 || Ch == 127)
		{
			SetError(OutError, TEXT("Candidate path contains control characters."));
			return false;
		}
	}

	const FString CanonicalRoot = NormalizeCanonicalDir(AllowedRootDir);

	// If CandidatePath is relative, resolve it relative to CanonicalRoot rather than process CWD.
	FString CombinedCandidate = CandidatePath;
	CombinedCandidate.ReplaceInline(TEXT("\\"), TEXT("/"));
	const bool bIsAbsolute = FPaths::IsRelative(CombinedCandidate) == false
		|| CombinedCandidate.StartsWith(TEXT("/"))
		|| (CombinedCandidate.Len() >= 2 && FChar::IsAlpha(CombinedCandidate[0]) && CombinedCandidate[1] == TEXT(':'));

	FString FullCandidate = bIsAbsolute
		? CombinedCandidate
		: FPaths::Combine(CanonicalRoot, CombinedCandidate);

	FPaths::NormalizeFilename(FullCandidate);
	FullCandidate = FPaths::ConvertRelativePathToFull(FullCandidate);
	FPaths::NormalizeFilename(FullCandidate);

	if (!FPaths::CollapseRelativeDirectories(FullCandidate))
	{
		SetError(OutError, TEXT("Candidate path failed relative directory collapse (possible traversal)."));
		return false;
	}

	while (FullCandidate.Len() > 1 && FullCandidate.EndsWith(TEXT("/")))
	{
		if (FullCandidate.Len() == 3 && FullCandidate[1] == TEXT(':'))
		{
			break;
		}
		FullCandidate.LeftChopInline(1);
	}

#if PLATFORM_WINDOWS
	const ESearchCase::Type PathCompare = ESearchCase::IgnoreCase;
#else
	const ESearchCase::Type PathCompare = ESearchCase::CaseSensitive;
#endif

	if (FullCandidate.Equals(CanonicalRoot, PathCompare))
	{
		if (bAllowEqualToRoot)
		{
			OutNormalizedPath = FullCandidate;
			return true;
		}
		SetError(OutError, TEXT("Candidate path resolves to the root directory itself."));
		return false;
	}

	const FString RootPrefix = CanonicalRoot.EndsWith(TEXT("/"))
		? CanonicalRoot
		: (CanonicalRoot + TEXT("/"));

	if (!FullCandidate.StartsWith(RootPrefix, PathCompare))
	{
		SetError(OutError, FString::Printf(
			TEXT("Path '%s' escapes allowed root '%s'."), *CandidatePath, *CanonicalRoot));
		return false;
	}

	// Validate each relative segment beneath root for reserved device names or forbidden characters
	const FString RelativeRemainder = FullCandidate.RightChop(RootPrefix.Len());
	FString IgnoredNormalizedRel;
	if (!SanitizeRelativeSubPath(RelativeRemainder, IgnoredNormalizedRel, OutError))
	{
		return false;
	}

	OutNormalizedPath = FullCandidate;
	return true;
}

bool FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
	const FString& CandidatePath,
	const FString& AllowedRootDir,
	FString& OutNormalizedPath,
	FString* OutError,
	bool bAllowEqualToRoot)
{
	if (!IsPathStrictlyUnderRoot(
		CandidatePath,
		AllowedRootDir,
		OutNormalizedPath,
		OutError,
		bAllowEqualToRoot))
	{
		return false;
	}

	const FString CanonicalRoot = NormalizeCanonicalDir(AllowedRootDir);

#if PLATFORM_WINDOWS
	const ESearchCase::Type PathCompare = ESearchCase::IgnoreCase;
#else
	const ESearchCase::Type PathCompare = ESearchCase::CaseSensitive;
#endif

	if (OutNormalizedPath.Equals(CanonicalRoot, PathCompare))
	{
		return true;
	}

	const FString RootPrefix = CanonicalRoot.EndsWith(TEXT("/"))
		? CanonicalRoot
		: (CanonicalRoot + TEXT("/"));
	const FString RelativeRemainder = OutNormalizedPath.RightChop(RootPrefix.Len());

	if (!ValidateExistingComponentsDoNotLink(CanonicalRoot, RelativeRemainder, OutError))
	{
		OutNormalizedPath.Reset();
		return false;
	}

	return true;
}

bool FPGXEditorPathGuard::ValidateLongPackagePath(const FString& PackagePath, FString* OutError)
{
	if (PackagePath.IsEmpty())
	{
		SetError(OutError, TEXT("Package path is empty."));
		return false;
	}
	if (PackagePath.Contains(TEXT("..")) || PackagePath.Contains(TEXT("\\")))
	{
		SetError(OutError, TEXT("Package path contains invalid traversal or backslash characters."));
		return false;
	}

	FString Normalized = PackagePath;
	while (Normalized.Len() > 1 && Normalized.EndsWith(TEXT("/")))
	{
		Normalized.LeftChopInline(1);
	}

	FText Reason;
	if (!FPackageName::IsValidLongPackageName(Normalized, /*bIncludeReadOnlyRoots=*/false, &Reason))
	{
		SetError(OutError, Reason.ToString());
		return false;
	}

	return true;
}

bool FPGXEditorPathGuard::IsPackageUnderPrefix(
	const FString& PackagePath,
	const FString& AllowedPrefix,
	FString* OutError)
{
	if (!ValidateLongPackagePath(PackagePath, OutError))
	{
		return false;
	}

	FString NormPath = PackagePath;
	while (NormPath.Len() > 1 && NormPath.EndsWith(TEXT("/")))
	{
		NormPath.LeftChopInline(1);
	}

	FString NormPrefix = AllowedPrefix;
	while (NormPrefix.Len() > 1 && NormPrefix.EndsWith(TEXT("/")))
	{
		NormPrefix.LeftChopInline(1);
	}

	if (NormPrefix.IsEmpty() || !NormPrefix.StartsWith(TEXT("/")))
	{
		SetError(OutError, TEXT("Allowed package prefix is invalid."));
		return false;
	}

	if (NormPath.Equals(NormPrefix, ESearchCase::IgnoreCase))
	{
		return true;
	}

	if (NormPath.StartsWith(NormPrefix + TEXT("/"), ESearchCase::IgnoreCase))
	{
		return true;
	}

	SetError(OutError, FString::Printf(
		TEXT("Package path '%s' is outside allowed prefix '%s'."), *NormPath, *NormPrefix));
	return false;
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Style/PGXVisualTokens.h"
#include "Utils/PGXEditorPathGuard.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCoreEditor_PathGuardSafetyTest,
	"PGX.CoreEditor.PathGuard.FilesystemAndPackageValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCoreEditor_PathGuardSafetyTest::RunTest(const FString& /*Parameters*/)
{
	const FString Root = FPaths::ProjectSavedDir();
	const FString SafeChild = FPaths::Combine(Root, TEXT("Reports"), TEXT("summary.json"));
	const FString EscapedChild = FPaths::Combine(Root, TEXT(".."), TEXT("Config"), TEXT("DefaultEngine.ini"));

	FString NormalizedPath;
	TestTrue(TEXT("Confined child passes IsPathStrictlyUnderRoot"),
		FPGXEditorPathGuard::IsPathStrictlyUnderRoot(SafeChild, Root, NormalizedPath));
	TestFalse(TEXT("Traversal path fails IsPathStrictlyUnderRoot"),
		FPGXEditorPathGuard::IsPathStrictlyUnderRoot(EscapedChild, Root, NormalizedPath));
	TestFalse(TEXT("Root itself fails strict child check"),
		FPGXEditorPathGuard::IsPathStrictlyUnderRoot(Root, Root, NormalizedPath));

	FString Sanitized;
	TestTrue(TEXT("Valid relative subpath sanitizes"),
		FPGXEditorPathGuard::SanitizeRelativeSubPath(TEXT("Docs/Core/Overview.md"), Sanitized));
	TestFalse(TEXT("Traversal relative subpath is rejected"),
		FPGXEditorPathGuard::SanitizeRelativeSubPath(TEXT("../Secret/key.txt"), Sanitized));
	const FString DriveQualifiedProbe = FString::Printf(TEXT("%c:%s"), TEXT('Z'), TEXT("/AbsoluteProbe/sample.txt"));
	TestFalse(TEXT("Drive-qualified subpath is rejected"),
		FPGXEditorPathGuard::SanitizeRelativeSubPath(DriveQualifiedProbe, Sanitized));

	TestTrue(TEXT("Normal filename passes IsSafeFileName"),
		FPGXEditorPathGuard::IsSafeFileName(TEXT("report_2026.json")));
	TestFalse(TEXT("Filename with slash fails IsSafeFileName"),
		FPGXEditorPathGuard::IsSafeFileName(TEXT("sub/report.json")));
	TestFalse(TEXT("Filename with traversal fails IsSafeFileName"),
		FPGXEditorPathGuard::IsSafeFileName(TEXT("..report.json")));

	FString ValidationErr;
	TestTrue(TEXT("Valid /Game package path passes ValidateLongPackagePath"),
		FPGXEditorPathGuard::ValidateLongPackagePath(TEXT("/Game/PGX/Data/DA_Config"), &ValidationErr));
	TestFalse(TEXT("Package path with traversal fails ValidateLongPackagePath"),
		FPGXEditorPathGuard::ValidateLongPackagePath(TEXT("/Game/PGX/../Other/Asset"), &ValidationErr));
	TestTrue(TEXT("Package under /Game/PGX matches prefix"),
		FPGXEditorPathGuard::IsPackageUnderPrefix(TEXT("/Game/PGX/Data/DA_Config"), TEXT("/Game/PGX")));
	TestFalse(TEXT("Sibling prefix /Game/PGX2 does not match /Game/PGX"),
		FPGXEditorPathGuard::IsPackageUnderPrefix(TEXT("/Game/PGX2/Data/DA_Config"), TEXT("/Game/PGX")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCoreEditor_VisualTokensCoverageTest,
	"PGX.CoreEditor.VisualTokens.SystemColorsResolved",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCoreEditor_VisualTokensCoverageTest::RunTest(const FString& /*Parameters*/)
{
	const TArray<FName> ExpectedNamedSystems = {
		FName(TEXT("Simulation")),
		FName(TEXT("Tutorials")),
		FName(TEXT("VersionControl")),
		FName(TEXT("Multiplayer")),
		FName(TEXT("Online")),
		FName(TEXT("Trade")),
		FName(TEXT("Materials")),
		FName(TEXT("Animation")),
		FName(TEXT("Camera")),
		FName(TEXT("Cinematic")),
		FName(TEXT("VFX")),
		FName(TEXT("Inventory"))
	};

	for (const FName& Name : ExpectedNamedSystems)
	{
		const FLinearColor Color = PGX::System::GetColorByName(Name);
		TestFalse(FString::Printf(TEXT("System color [%s] is not Neutral fallback"), *Name.ToString()),
			Color.Equals(PGX::Semantic::Neutral, 0.001f));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

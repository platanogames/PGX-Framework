// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "PGXTutorialActionExecutor.h"
#include "PGXTutorialCatalog.h"
#include "PGXTutorialRunner.h"
#include "PGXTutorialTypes.h"
#include "Utils/PGXEditorPathGuard.h"

/**
 * EN: WITH_DEV_AUTOMATION_TESTS smoke tests for PGXTutorials editor types.
 *     File-level guard + IMPLEMENT_SIMPLE_AUTOMATION_TEST direct macro —
 *     no PGXCoreDeveloper dep, so PGXTutorialsEditor.Build.cs needs no
 *     mutation. Tests use the flat `PGX.Tutorials.<Name>` namespace.
 *
 *     Scope intentionally narrow at baseline:
 *     - Type construction sanity (enum default values + struct default
 *       construction + cardinality).
 *     - No PIE / editor-process fixture required.
 *
 *     Deferred until a PIE/editor fixture is available:
 *     - Module surface tests (NomadTab spawner registered, console
 *       command count post-StartupModule).
 *     - FPGXTutorialRunner state machine lifecycle.
 *     - FPGXTutorialActionExecutor end-to-end (CreateFolder / CreateAsset
 *       / OpenAsset / NavigateCB / ConfigBasePath all require an editor
 *       process with real Content Browser).
 *
 *
 * ES: Smoke tests WITH_DEV_AUTOMATION_TESTS para tipos editor de PGXTutorials.
 *     Guard file-level + macro IMPLEMENT_SIMPLE_AUTOMATION_TEST direct
 *     — sin dependencia PGXCoreDeveloper, asi que
 *     PGXTutorialsEditor.Build.cs no muta. Los tests usan el namespace
 *     `PGX.Tutorials.<Name>`.
 *
 *     Scope intencionalmente estrecho en baseline:
 *     - Sanity de construccion de tipos (defaults de enum + construccion
 *       default de struct + cardinalidad).
 *     - Sin fixture PIE / editor-process requerido.
 *
 *     DIFERIDO hasta disponer de fixture PIE/editor:
 *     - Tests de surface de modulo (NomadTab spawner registrado, count
 *       de comandos consola post-StartupModule).
 *     - Lifecycle state machine FPGXTutorialRunner.
 *     - End-to-end FPGXTutorialActionExecutor (CreateFolder / CreateAsset
 *       / OpenAsset / NavigateCB / ConfigBasePath todos requieren editor
 *       process con Content Browser real).
 *
 */

// ============================================================================
// EN: Enum default values
// ES: Defaults de enums
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorialsLanguageEnumDefaults,
	"PGX.Tutorials.LanguageEnumDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorialsLanguageEnumDefaults::RunTest(const FString& /*Parameters*/)
{
	// EN: Default-constructed FPGXTutorialStep does NOT carry an explicit
	//     language hint; language selection is resolved at runtime from
	//     the persisted preference. The enum itself defaults to its
	//     first declared value (English) per C++ enum class semantics.
	// ES: FPGXTutorialStep construido por defecto NO porta un hint de
	//     idioma explicito; la seleccion de idioma se resuelve en runtime
	//     desde la preferencia persistida. El enum mismo defaultea al
	//     primer valor declarado (English) per semantica enum class.
	const EPGXTutorialLanguage Default = static_cast<EPGXTutorialLanguage>(0);
	TestEqual(
		TEXT("EPGXTutorialLanguage first-declared value is English (0)"),
		static_cast<int32>(Default),
		static_cast<int32>(EPGXTutorialLanguage::English));
	TestNotEqual(
		TEXT("EPGXTutorialLanguage::Spanish differs from English"),
		static_cast<int32>(EPGXTutorialLanguage::Spanish),
		static_cast<int32>(EPGXTutorialLanguage::English));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorialsActionEnumDefaults,
	"PGX.Tutorials.ActionEnumDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorialsActionEnumDefaults::RunTest(const FString& /*Parameters*/)
{
	// EN: First-declared value semantics: EPGXTutorialAction::None = 0,
	//     and the canonical 6-value cardinality (None / CreateFolder /
	//     CreateAsset / OpenAsset / NavigateCB / ConfigBasePath) is
	//     locked by the public enum contract.
	// ES: Semantica de primer-valor-declarado: EPGXTutorialAction::None
	//     = 0, y la cardinalidad canonical 6-valores (None / CreateFolder
	//     / CreateAsset / OpenAsset / NavigateCB / ConfigBasePath) esta
	//     bloqueada por el contrato publico del enum.
	const EPGXTutorialAction Default = static_cast<EPGXTutorialAction>(0);
	TestEqual(
		TEXT("EPGXTutorialAction first-declared value is None (0)"),
		static_cast<int32>(Default),
		static_cast<int32>(EPGXTutorialAction::None));
	TestEqual(
		TEXT("EPGXTutorialAction::ConfigBasePath is the last canonical action (5)"),
		static_cast<int32>(EPGXTutorialAction::ConfigBasePath),
		5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorialsAgentTypeEnumDefaults,
	"PGX.Tutorials.AgentTypeEnumDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorialsAgentTypeEnumDefaults::RunTest(const FString& /*Parameters*/)
{
	// EN: EPGXTutorialAgentType has 2 canonical values: Guide
	//     (display-only) and Constructor (creates folders / assets).
	//     First-declared = Guide.
	// ES: EPGXTutorialAgentType tiene 2 valores canonicos: Guide (solo
	//     display) y Constructor (crea carpetas / assets).
	//     Primero-declarado = Guide.
	const EPGXTutorialAgentType Default = static_cast<EPGXTutorialAgentType>(0);
	TestEqual(
		TEXT("EPGXTutorialAgentType first-declared value is Guide (0)"),
		static_cast<int32>(Default),
		static_cast<int32>(EPGXTutorialAgentType::Guide));
	TestNotEqual(
		TEXT("EPGXTutorialAgentType::Constructor differs from Guide"),
		static_cast<int32>(EPGXTutorialAgentType::Constructor),
		static_cast<int32>(EPGXTutorialAgentType::Guide));
	return true;
}

// ============================================================================
// EN: Struct default construction
// ES: Construccion default de structs
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorialsActionResultDefaults,
	"PGX.Tutorials.ActionResultDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorialsActionResultDefaults::RunTest(const FString& /*Parameters*/)
{
	// EN: Default-constructed FPGXTutorialActionResult must signal
	//     failure (bSuccess = false) so that an unset-on-purpose action
	//     result cannot be confused with a successful execution. Empty
	//     FeedbackText follows.
	// ES: FPGXTutorialActionResult construido por defecto debe señalizar
	//     fallo (bSuccess = false) para que un resultado de accion
	//     no-set-on-purpose no pueda confundirse con una ejecucion
	//     exitosa. FeedbackText vacio sigue.
	const FPGXTutorialActionResult Default;
	TestFalse(TEXT("Default FPGXTutorialActionResult bSuccess must be false"), Default.bSuccess);
	TestTrue(TEXT("Default FPGXTutorialActionResult FeedbackText must be empty"), Default.FeedbackText.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorialsStepDefaults,
	"PGX.Tutorials.StepDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorialsStepDefaults::RunTest(const FString& /*Parameters*/)
{
	// EN: Default-constructed FPGXTutorialStep represents a callout-
	//     centered display-only step with no target tab and no action.
	//     The accent color default matches PGX::System::Tutorials warm
	//     orange-amber (0.95, 0.55, 0.15, 1.0).
	// ES: FPGXTutorialStep construido por defecto representa un paso
	//     callout-centrado solo-display sin tab target y sin accion.
	//     El default del accent color coincide con PGX::System::Tutorials
	//     naranja-ambar calido (0.95, 0.55, 0.15, 1.0).
	const FPGXTutorialStep Default;
	TestEqual(TEXT("Default Step TargetTabId is NAME_None"), Default.TargetTabId, FName(NAME_None));
	TestTrue(TEXT("Default Step bOpenTab is true"), Default.bOpenTab);
	TestEqual(
		TEXT("Default Step Action is None"),
		static_cast<int32>(Default.Action),
		static_cast<int32>(EPGXTutorialAction::None));
	TestTrue(TEXT("Default Step ActionPath empty"), Default.ActionPath.IsEmpty());
	TestTrue(TEXT("Default Step AssetClass empty"), Default.AssetClass.IsEmpty());
	TestTrue(TEXT("Default Step AssetName empty"), Default.AssetName.IsEmpty());

	// EN: Accent color sanity — non-zero RGB so a non-set accent is
	//     not visually identical to "no highlight" in the overlay.
	//     A=1.0 ensures full opacity.
	// ES: Sanity del accent color — RGB no-cero para que un accent
	//     no-set no sea visualmente identico a "sin highlight" en el
	//     overlay. A=1.0 asegura opacidad total.
	const float TotalRGB = Default.AccentColor.R + Default.AccentColor.G + Default.AccentColor.B;
	TestTrue(TEXT("Default Step AccentColor RGB sum > 0"), TotalRGB > 0.0f);
	TestEqual(TEXT("Default Step AccentColor alpha is 1.0"), Default.AccentColor.A, 1.0f);

	return true;
}

// ============================================================================
// Stabilization Regression Suite
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorials_Stabilization_BasePathGuardTest,
	"PGX.Tutorials.Stabilization.BasePathGuardAndNormalization",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorials_Stabilization_BasePathGuardTest::RunTest(const FString& /*Parameters*/)
{
	FString Clean;
	FString Err;

	TestTrue(TEXT("Valid base path accepted"),
		FPGXTutorialActionExecutor::NormalizeTutorialBasePath(TEXT("/Game/PGX_Tutorial"), Clean, &Err));
	TestEqual(TEXT("Clean base path preserved"), Clean, FString(TEXT("/Game/PGX_Tutorial")));

	TestTrue(TEXT("Trailing slash normalized cleanly"),
		FPGXTutorialActionExecutor::NormalizeTutorialBasePath(TEXT("\\Game\\PGX_Tutorial/"), Clean, &Err));
	TestEqual(TEXT("Normalized to /Game/PGX_Tutorial"), Clean, FString(TEXT("/Game/PGX_Tutorial")));

	const FString DriveProbe = FString::Printf(TEXT("%c:%s"), TEXT('Z'), TEXT("/Forbidden"));
	const TArray<FString> InvalidPaths = {
		TEXT(""),
		TEXT("/Game"),
		TEXT("/Game/"),
		TEXT("/Engine/Tutorial"),
		TEXT("/Game/Has Space"),
		TEXT("/Game/Has.Dot"),
		TEXT("/Game/../Escape"),
		TEXT("/Game/CON"),
		DriveProbe
	};

	for (const FString& Bad : InvalidPaths)
	{
		TestFalse(*FString::Printf(TEXT("Rejected invalid base path '%s'"), *Bad),
			FPGXTutorialActionExecutor::NormalizeTutorialBasePath(Bad, Clean, &Err));
	}

	const FString SavedBefore = FPGXTutorialRunner::GetBasePath();
	TestFalse(TEXT("SetBasePath rejects invalid path without mutating state"),
		FPGXTutorialRunner::SetBasePath(TEXT("/Game/../BadPath"), /*bPersist=*/false));
	TestEqual(TEXT("BasePath preserved on rejection"), FPGXTutorialRunner::GetBasePath(), SavedBefore);

	// Step execution must reject traversal/root outside BasePath cleanly
	FPGXTutorialStep BadStep;
	BadStep.Action = EPGXTutorialAction::CreateFolder;
	BadStep.ActionPath = TEXT("../SiblingEscape");
	const FPGXTutorialActionResult Res = FPGXTutorialActionExecutor::Execute(BadStep, TEXT("/Game/PGX_Tutorial"));
	TestFalse(TEXT("Executor rejects traversal ActionPath"), Res.bSuccess);

	FPGXTutorialActionExecutor::ResetTracking();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorials_Stabilization_RunnerStateMachineTest,
	"PGX.Tutorials.Stabilization.RunnerStateMachineAndProgress",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorials_Stabilization_RunnerStateMachineTest::RunTest(const FString& /*Parameters*/)
{
	TSharedPtr<FPGXTutorialRunner> Runner = MakeShared<FPGXTutorialRunner>();
	Runner->SetHeadlessForTesting(true);

	TestFalse(TEXT("Initially inactive"), Runner->IsActive());
	TestEqual(TEXT("Empty runner reports 0.0 progress"), Runner->GetProgress(), 0.0f);
	TestNull(TEXT("Empty runner returns null current step"), Runner->GetCurrentStep());

	// Empty steps should fail gracefully
	Runner->StartTutorial(TArray<FPGXTutorialStep>());
	TestFalse(TEXT("StartTutorial ignores empty array"), Runner->IsActive());

	// Single-step tutorial reports 1.0 progress and finishes on NextStep
	TArray<FPGXTutorialStep> OneStep;
	OneStep.Add(FPGXTutorialStep{});
	Runner->StartTutorial(OneStep);
	TestTrue(TEXT("Single-step active"), Runner->IsActive());
	TestEqual(TEXT("Single-step progress is 1.0"), Runner->GetProgress(), 1.0f);
	Runner->NextStep();
	TestFalse(TEXT("Advancing past last step closes tutorial"), Runner->IsActive());

	// Multi-step progression and delegate lifecycle
	bool bClosedFired = false;
	Runner->OnTutorialClosed.BindLambda([&bClosedFired]() { bClosedFired = true; });

	TArray<FPGXTutorialStep> ThreeSteps;
	for (int32 i = 0; i < 3; ++i)
	{
		FPGXTutorialStep S;
		S.Title = FText::FromString(FString::Printf(TEXT("Step %d"), i));
		ThreeSteps.Add(S);
	}

	Runner->StartTutorial(ThreeSteps);
	TestEqual(TEXT("Step 0 progress"), Runner->GetProgress(), 0.0f);
	TestTrue(TEXT("IsFirstStep true on index 0"), Runner->IsFirstStep());

	Runner->PrevStep();
	TestEqual(TEXT("PrevStep clamps at 0"), Runner->GetCurrentStepIndex(), 0);

	Runner->NextStep();
	TestEqual(TEXT("Step 1 index"), Runner->GetCurrentStepIndex(), 1);
	TestEqual(TEXT("Step 1 progress"), Runner->GetProgress(), 0.5f);

	Runner->NextStep();
	TestEqual(TEXT("Step 2 progress"), Runner->GetProgress(), 1.0f);
	TestTrue(TEXT("IsLastStep true on final step"), Runner->IsLastStep());

	Runner->PrevStep();
	TestEqual(TEXT("PrevStep decrements back to 1"), Runner->GetCurrentStepIndex(), 1);

	Runner->Close();
	TestFalse(TEXT("Close deactivates runner"), Runner->IsActive());
	TestTrue(TEXT("OnTutorialClosed delegate invoked"), bClosedFired);
	TestEqual(TEXT("Post-close progress resets to 0.0"), Runner->GetProgress(), 0.0f);

	Runner->OnTutorialClosed.Unbind();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXTutorials_Stabilization_CatalogIntegrityTest,
	"PGX.Tutorials.Stabilization.CatalogAndScriptIntegrity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXTutorials_Stabilization_CatalogIntegrityTest::RunTest(const FString& /*Parameters*/)
{
	const TArray<FPGXTutorialCatalogEntry>& Catalog = PGX::Tutorials::Catalog::GetAllEntries();
	TestEqual(TEXT("Catalog contains all 20 tutorials (T1-T5 + S1-S15)"), Catalog.Num(), 20);

	const TArray<FString> ForbiddenPatterns = {
		TEXT("PGXChannelConfig"),
		TEXT("UPGXChannelConfig"),
		TEXT("UPGXAudioEngineSubsystem"),
		TEXT("UPGXCraftingSettings"),
		TEXT("05_PGX_Log"),
		TEXT("pgx.events."),
		TEXT("pgx.levelflow."),
		TEXT("pgx.loading.show"),
		TEXT("pgx.loading.hide"),
		TEXT("pgx.save.status"),
		TEXT("pgx.profile.budgets"),
		TEXT("pgx.log.status"),
		TEXT("pgx.registry.status"),
		TEXT("pgx.mgos.profile"),
		TEXT("58 factories"),
		TEXT("11 subsistemas"),
		TEXT("11 budget-aware"),
		TEXT("tanda"),
		TEXT("v0.6.0")
	};

	const FString TestBase = TEXT("/Game/PGX_Tutorial");

	for (const FPGXTutorialCatalogEntry& Entry : Catalog)
	{
		TestNotNull(*FString::Printf(TEXT("Generator valid for %s"), Entry.Id), Entry.Generator);
		if (!Entry.Generator)
		{
			continue;
		}

		const TArray<FPGXTutorialStep> StepsEN = Entry.Generator(EPGXTutorialLanguage::English);
		const TArray<FPGXTutorialStep> StepsES = Entry.Generator(EPGXTutorialLanguage::Spanish);

		TestTrue(*FString::Printf(TEXT("%s has steps"), Entry.Id), StepsEN.Num() > 0);
		TestEqual(*FString::Printf(TEXT("%s EN/ES step counts match"), Entry.Id), StepsEN.Num(), StepsES.Num());

		TSet<FString> CreatedTargets;

		for (int32 idx = 0; idx < StepsEN.Num(); ++idx)
		{
			const FPGXTutorialStep& StepEN = StepsEN[idx];
			const FPGXTutorialStep& StepES = StepsES[idx];

			TestFalse(*FString::Printf(TEXT("%s[%d] EN title non-empty"), Entry.Id, idx), StepEN.Title.IsEmpty());
			TestFalse(*FString::Printf(TEXT("%s[%d] EN desc non-empty"), Entry.Id, idx), StepEN.Description.IsEmpty());
			TestFalse(*FString::Printf(TEXT("%s[%d] ES title non-empty"), Entry.Id, idx), StepES.Title.IsEmpty());
			TestFalse(*FString::Printf(TEXT("%s[%d] ES desc non-empty"), Entry.Id, idx), StepES.Description.IsEmpty());

			const FString CombinedText = StepEN.Title.ToString() + TEXT(" ") + StepEN.Description.ToString()
				+ TEXT(" ") + StepES.Title.ToString() + TEXT(" ") + StepES.Description.ToString();

			for (const FString& BadTerm : ForbiddenPatterns)
			{
				bool bMatched = false;
				if (BadTerm == TEXT("tanda"))
				{
					int32 SearchStart = 0;
					while (true)
					{
						const int32 FoundIdx = CombinedText.Find(BadTerm, ESearchCase::IgnoreCase, ESearchDir::FromStart, SearchStart);
						if (FoundIdx == INDEX_NONE)
						{
							break;
						}
						const bool bLeftBoundary = (FoundIdx == 0) || !FChar::IsAlpha(CombinedText[FoundIdx - 1]);
						const int32 EndIdx = FoundIdx + BadTerm.Len();
						const bool bRightBoundary = (EndIdx >= CombinedText.Len()) || !FChar::IsAlpha(CombinedText[EndIdx]);
						if (bLeftBoundary && bRightBoundary)
						{
							bMatched = true;
							break;
						}
						SearchStart = FoundIdx + 1;
					}
				}
				else
				{
					bMatched = CombinedText.Contains(BadTerm);
				}
				TestFalse(*FString::Printf(TEXT("%s[%d] free of stale term '%s'"), Entry.Id, idx, *BadTerm), bMatched);
			}

			FString CleanRel = StepEN.ActionPath;
			CleanRel.ReplaceInline(TEXT("\\"), TEXT("/"));
			CleanRel.TrimStartAndEndInline();
			while (CleanRel.StartsWith(TEXT("/"))) { CleanRel.RightChopInline(1); }
			while (CleanRel.EndsWith(TEXT("/"))) { CleanRel.LeftChopInline(1); }

			if (StepEN.Action != EPGXTutorialAction::None && StepEN.Action != EPGXTutorialAction::ConfigBasePath)
			{
				const FString TargetFolder = CleanRel.IsEmpty() ? TestBase : (TestBase / CleanRel);
				TestTrue(*FString::Printf(TEXT("%s[%d] path '%s' confined under BasePath"), Entry.Id, idx, *TargetFolder),
					FPGXEditorPathGuard::IsPackageUnderPrefix(TargetFolder, TestBase));
			}

			if (StepEN.Action == EPGXTutorialAction::CreateAsset)
			{
				TestTrue(*FString::Printf(TEXT("%s[%d] AssetClass starts with /Script/"), Entry.Id, idx),
					StepEN.AssetClass.StartsWith(TEXT("/Script/")));
				TestTrue(*FString::Printf(TEXT("%s[%d] AssetName '%s' safe"), Entry.Id, idx, *StepEN.AssetName),
					FPGXEditorPathGuard::IsSafeFileName(StepEN.AssetName));
				CreatedTargets.Add(CleanRel / StepEN.AssetName);
			}
			else if (StepEN.Action == EPGXTutorialAction::OpenAsset)
			{
				const FString OpenKey = CleanRel / StepEN.AssetName;
				TestTrue(*FString::Printf(TEXT("%s[%d] OpenAsset '%s' matches prior CreateAsset"), Entry.Id, idx, *OpenKey),
					CreatedTargets.Contains(OpenKey));
			}
		}
	}

	// Targeted checks for fixed S7 / S14 action contracts
	const TArray<FPGXTutorialStep> S7 = PGXSystemTutorials::GetS7_Audio(EPGXTutorialLanguage::English);
	TestTrue(TEXT("S7 Step 2 creates PGXAudioChannelConfig"),
		S7.IsValidIndex(2) && S7[2].AssetClass == TEXT("/Script/PGXAudioRuntime.PGXAudioChannelConfig"));

	const TArray<FPGXTutorialStep> S14 = PGXSystemTutorials::GetS14_Trade(EPGXTutorialLanguage::English);
	TestTrue(TEXT("S14 Step 3 uses ActionPath Trade + full script class"),
		S14.IsValidIndex(3) && S14[3].ActionPath == TEXT("Trade") && S14[3].AssetClass == TEXT("/Script/PGXTradeRuntime.PGXTradeConfig"));
	TestTrue(TEXT("S14 Step 4 OpenAsset uses matching ActionPath Trade"),
		S14.IsValidIndex(4) && S14[4].Action == EPGXTutorialAction::OpenAsset && S14[4].ActionPath == TEXT("Trade"));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

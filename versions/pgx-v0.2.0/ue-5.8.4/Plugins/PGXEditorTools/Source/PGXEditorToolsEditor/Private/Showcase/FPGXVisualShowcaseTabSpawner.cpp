// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#include "Showcase/FPGXVisualShowcaseTabSpawner.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Text/STextBlock.h"
#include "Utils/PGXTabRegistration.h"

#define LOCTEXT_NAMESPACE "PGXVisualShowcase"

const FName FPGXVisualShowcaseTabSpawner::TabId(TEXT("PGXVisualShowcase"));

void FPGXVisualShowcaseTabSpawner::Register()
{
	// EN: Intentionally disabled in production builds (incomplete prototype).
	// ES: Deshabilitado intencionadamente en produccion (prototipo incompleto).
}

void FPGXVisualShowcaseTabSpawner::Unregister()
{
	if (FSlateApplication::IsInitialized())
	{
		PGX::Editor::UnregisterNomadTab(TabId);
	}
}

TSharedRef<SDockTab> FPGXVisualShowcaseTabSpawner::SpawnTab(const FSpawnTabArgs& /*Args*/)
{
	return SNew(SDockTab)
		.TabRole(NomadTab)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ShowcaseDisabled", "Visual Showcase is disabled in this release."))
		];
}

#undef LOCTEXT_NAMESPACE

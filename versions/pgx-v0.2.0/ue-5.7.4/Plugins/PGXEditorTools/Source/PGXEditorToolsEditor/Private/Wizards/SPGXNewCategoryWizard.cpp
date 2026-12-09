// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Wizards/SPGXNewCategoryWizard.h"
#include "Style/PGXVisualTokens.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

void SPGXNewCategoryWizard::Construct(const FArguments& /*InArgs*/)
{
	ChildSlot
	[
		SNew(SBox)
		.Padding(12.0f)
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PGXNewCategoryWizard", "NotAvailable", "New Category Wizard is unavailable in this release."))
			.ColorAndOpacity(PGX::Text::Muted)
		]
	];
}

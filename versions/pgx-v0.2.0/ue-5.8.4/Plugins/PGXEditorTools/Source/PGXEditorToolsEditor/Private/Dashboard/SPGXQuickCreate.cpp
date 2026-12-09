// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Dashboard/SPGXQuickCreate.h"
#include "Style/PGXVisualTokens.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

void SPGXQuickCreate::Construct(const FArguments& /*InArgs*/)
{
	ChildSlot
	[
		SNew(SBox)
		.Padding(12.0f)
		[
			SNew(STextBlock)
			.Text(NSLOCTEXT("PGXQuickCreate", "UseContentBrowser", "Use Content Browser -> Add -> PGX DataAsset to create framework assets."))
			.ColorAndOpacity(PGX::Text::Muted)
		]
	];
}

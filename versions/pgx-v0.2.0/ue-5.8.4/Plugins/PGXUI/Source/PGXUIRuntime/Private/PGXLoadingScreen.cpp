// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLoadingScreen.h"

void UPGXLoadingScreen::UpdateProgress_Implementation(float Progress)
{
	if (!FMath::IsFinite(Progress))
	{
		return;
	}
	CurrentProgress = FMath::Clamp(Progress, 0.0f, 1.0f);
}

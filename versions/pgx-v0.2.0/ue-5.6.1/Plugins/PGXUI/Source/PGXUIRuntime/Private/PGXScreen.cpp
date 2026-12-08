// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXScreen.h"

void UPGXScreen::OnScreenOpened_Implementation()
{
	bScreenOpen = true;
}

void UPGXScreen::OnScreenClosed_Implementation()
{
	bScreenOpen = false;
}

void UPGXScreen::NativeDestruct()
{
	if (bScreenOpen)
	{
		OnScreenClosed();
		bScreenOpen = false;
	}
	Super::NativeDestruct();
}

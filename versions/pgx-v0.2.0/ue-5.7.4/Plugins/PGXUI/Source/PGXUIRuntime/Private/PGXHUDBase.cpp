// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXHUDBase.h"
#include "PGXUIRuntime.h"

APGXHUDBase::APGXHUDBase()
{
	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		UE_LOG(LogPGXUI, Log, TEXT("[APGXHUDBase] Legacy HUD instantiated; consider migrating to APGXCoreHUD in PGXCoreRuntime."));
	}
}

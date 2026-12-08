// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXColonyRuntime.h"

#include "Modules/ModuleManager.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXColonyConfig.h"

PGX_DEFINE_LOG_CATEGORY(LogPGXColony);

void FPGXColonyRuntimeModule::StartupModule()
{
	// EN: Explicit observability registration for direct IPGXObservable classes.
	// ES: Registro explicito de observabilidad para clases IPGXObservable directas.
	FPGXObservabilityRegistry::Register(UPGXColonyConfig::StaticClass());
}

void FPGXColonyRuntimeModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FPGXColonyRuntimeModule, PGXColonyRuntime)

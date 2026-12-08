// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilityRuntime.h"

#include "Observability/PGXObservabilityRegistry.h"
#include "PGXAbilityConfig.h"

PGX_DEFINE_LOG_CATEGORY(LogPGXAbility);

void FPGXAbilityRuntimeModule::StartupModule()
{
	UE_LOG(LogPGXAbility, Log, TEXT("PGXAbilityRuntime module started. GAS facade layer initialized."));
	FPGXObservabilityRegistry::Register(UPGXAbilityConfig::StaticClass());
}

void FPGXAbilityRuntimeModule::ShutdownModule()
{
	UE_LOG(LogPGXAbility, Log, TEXT("PGXAbilityRuntime module shut down. GAS facade layer deinitialized."));
}

IMPLEMENT_MODULE(FPGXAbilityRuntimeModule, PGXAbilityRuntime)

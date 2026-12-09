// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAIRuntime.h"

#include "Modules/ModuleManager.h"
#include "PGXAIConfig.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "Subsystems/PGXLogSubsystem.h"

PGX_DEFINE_LOG_CATEGORY(LogPGXAI);

void FPGXAIRuntimeModule::StartupModule()
{
	PGX_LOG_INFO(LogPGXAI, TEXT("PGXAIRuntime: Module started."));

	// EN: Explicit observability registration for IPGXObservable config metadata at module startup.
	// ES: Registro explicito de observabilidad para metadatos de config IPGXObservable al iniciar el modulo.
	FPGXObservabilityRegistry::Register(UPGXAIConfig::StaticClass());
}

void FPGXAIRuntimeModule::ShutdownModule()
{
	PGX_LOG_INFO(LogPGXAI, TEXT("PGXAIRuntime: Module shut down."));
}

IMPLEMENT_MODULE(FPGXAIRuntimeModule, PGXAIRuntime)

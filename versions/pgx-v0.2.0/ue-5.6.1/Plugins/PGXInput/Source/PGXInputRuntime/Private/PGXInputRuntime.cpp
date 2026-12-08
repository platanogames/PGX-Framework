// Copyright PGX Framework. All Rights Reserved.

#include "PGXInputRuntime.h"

#include "PGXInputConfig.h"
#include "PGXInputContext.h"
#include "Observability/PGXObservabilityRegistry.h"

PGX_DEFINE_LOG_CATEGORY(LogPGXInput);

#define LOCTEXT_NAMESPACE "FPGXInputRuntimeModule"

void FPGXInputRuntimeModule::StartupModule()
{
	// EN: PGXInputRuntime module started. Initializes input abstraction systems.
	// ES: Modulo PGXInputRuntime iniciado. Inicializa sistemas de abstraccion de input.
	UE_LOG(LogPGXInput, Log, TEXT("PGXInputRuntime: Module started"));

	// EN: Manual fallback registration of observable DA classes with FPGXObservabilityRegistry.
	// ES: Registro manual fallback de las clases DA observables con FPGXObservabilityRegistry.
	FPGXObservabilityRegistry::Register(UPGXInputConfig::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXInputContext::StaticClass());
}

void FPGXInputRuntimeModule::ShutdownModule()
{
	// EN: PGXInputRuntime module shut down. Cleanup input system resources.
	// ES: Modulo PGXInputRuntime detenido. Limpieza de recursos del sistema de input.
	UE_LOG(LogPGXInput, Log, TEXT("PGXInputRuntime: Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXInputRuntimeModule, PGXInputRuntime)

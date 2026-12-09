// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXVehiclesRuntime.h"
#include "Modules/ModuleManager.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXVehiclesTypes.h"
#include "Logging/PGXLogMacros.h"

PGX_DEFINE_LOG_CATEGORY(LogPGXVehicles);

void FPGXVehiclesRuntimeModule::StartupModule()
{
	PGX_LOG_INFO(LogPGXVehicles, TEXT("PGXVehiclesRuntime: Module started."));

	// EN: Manual observability registration for the plugin-owned DataAsset class.
	// ES: Registro manual de observabilidad para el DataAsset owned por el plugin.
	FPGXObservabilityRegistry::Register(UPGXVehicleDefinitionAsset::StaticClass());
}

void FPGXVehiclesRuntimeModule::ShutdownModule()
{
	PGX_LOG_INFO(LogPGXVehicles, TEXT("PGXVehiclesRuntime: Module shut down."));
}

IMPLEMENT_MODULE(FPGXVehiclesRuntimeModule, PGXVehiclesRuntime)
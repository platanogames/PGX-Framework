// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXUIRuntime.h"

#include "Observability/PGXObservabilityRegistry.h"
#include "PGXNotificationProfile.h"
#include "PGXScreenDefinition.h"
#include "PGXUIConfig.h"
#include "PGXWidgetPoolProfile.h"

PGX_DEFINE_LOG_CATEGORY(LogPGXUI);

#define LOCTEXT_NAMESPACE "FPGXUIRuntimeModule"

void FPGXUIRuntimeModule::StartupModule()
{
	UE_LOG(LogPGXUI, Log, TEXT("PGXUIRuntime: Module started"));

	FPGXObservabilityRegistry::Register(UPGXUIConfig::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXScreenDefinition::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXNotificationProfile::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXWidgetPoolProfile::StaticClass());
}

void FPGXUIRuntimeModule::ShutdownModule()
{
	UE_LOG(LogPGXUI, Log, TEXT("PGXUIRuntime: Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXUIRuntimeModule, PGXUIRuntime)
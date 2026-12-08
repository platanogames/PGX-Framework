// Copyright PGX Framework. All Rights Reserved.

#include "PGXTradeRuntime.h"
#include "Logging/PGXLogMacros.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXTradeConfig.h"
#include "PGXTradeSettings.h"
#include "PGXTradeSubsystem.h"

DEFINE_LOG_CATEGORY(LogPGXTrade);

#define LOCTEXT_NAMESPACE "FPGXTradeRuntimeModule"

void FPGXTradeRuntimeModule::StartupModule()
{
	PGX_LOG_INFO(LogPGXTrade, TEXT("PGXTradeRuntime: Module started."));
	FPGXObservabilityRegistry::Register(UPGXTradeConfig::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXTradeSettings::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXTradeSubsystem::StaticClass());
}

void FPGXTradeRuntimeModule::ShutdownModule()
{
	UE_LOG(LogPGXTrade, Log, TEXT("PGXTradeRuntime: Module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXTradeRuntimeModule, PGXTradeRuntime)

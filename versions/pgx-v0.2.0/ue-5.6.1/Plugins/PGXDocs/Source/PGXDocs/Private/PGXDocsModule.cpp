// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXDocsModule.h"
#include "Logging/PGXLogMacros.h"

PGX_DEFINE_PLUGIN_LOG(Docs);

#define LOCTEXT_NAMESPACE "FPGXDocsModule"

void FPGXDocsModule::StartupModule()
{
	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Module loaded"));
}

void FPGXDocsModule::ShutdownModule()
{
	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Module unloaded"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXDocsModule, PGXDocs)

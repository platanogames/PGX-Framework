// Copyright PGX Framework. All Rights Reserved.

#include "PGXInteractionRuntime.h"
#include "Logging/PGXLogMacros.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXInteractionComponent.h"
#include "PGXInteractionCondition.h"
#include "PGXInteractionPrompt.h"

DEFINE_LOG_CATEGORY(LogPGXInteraction);

#define LOCTEXT_NAMESPACE "FPGXInteractionRuntimeModule"

void FPGXInteractionRuntimeModule::StartupModule()
{
	// EN: PGXInteractionRuntime module started. Initializes interaction detection systems.
	// ES: Modulo PGXInteractionRuntime iniciado. Inicializa sistemas de deteccion de interaccion.
	PGX_LOG_INFO(LogPGXInteraction, TEXT("PGXInteractionRuntime: Module started"));

	FPGXObservabilityRegistry::Register(UPGXInteractionComponent::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXInteractionCondition::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXInteractionPrompt::StaticClass());
}

void FPGXInteractionRuntimeModule::ShutdownModule()
{
	// EN: Use direct UE_LOG during ShutdownModule because UObject subsystems may already be torn down.
	// ES: Usar UE_LOG directo en ShutdownModule porque los subsistemas UObject pueden haber terminado.
	UE_LOG(LogPGXInteraction, Log, TEXT("PGXInteractionRuntime: Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXInteractionRuntimeModule, PGXInteractionRuntime)

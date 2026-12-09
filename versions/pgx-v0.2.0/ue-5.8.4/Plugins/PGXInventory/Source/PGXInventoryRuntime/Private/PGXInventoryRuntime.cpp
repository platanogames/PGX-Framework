// Copyright PGX Framework. All Rights Reserved.

#include "PGXInventoryRuntime.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXItemDefinition.h"
#include "Logging/PGXLogMacros.h"

DEFINE_LOG_CATEGORY(LogPGXInventory);

#define LOCTEXT_NAMESPACE "FPGXInventoryRuntimeModule"

void FPGXInventoryRuntimeModule::StartupModule()
{
	// EN: PGXInventoryRuntime module started. Initializes item and inventory systems.
	// ES: Modulo PGXInventoryRuntime iniciado. Inicializa sistemas de items e inventario.
	PGX_LOG_INFO(LogPGXInventory, TEXT("PGXInventoryRuntime: Module started"));

	// EN: Manual observability registration for plugin-owned ItemDefinition DataAssets.
	// ES: Registro manual de observabilidad para los DataAssets ItemDefinition del plugin.
	FPGXObservabilityRegistry::Register(UPGXItemDefinition::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXWeaponItemDefinition::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXConsumableItemDefinition::StaticClass());
}

void FPGXInventoryRuntimeModule::ShutdownModule()
{
	// EN: Use direct UE_LOG during ShutdownModule because UObject subsystems may already be torn down.
	// ES: Usar UE_LOG directo en ShutdownModule porque los subsistemas UObject pueden haber terminado.
	UE_LOG(LogPGXInventory, Log, TEXT("PGXInventoryRuntime: Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXInventoryRuntimeModule, PGXInventoryRuntime)

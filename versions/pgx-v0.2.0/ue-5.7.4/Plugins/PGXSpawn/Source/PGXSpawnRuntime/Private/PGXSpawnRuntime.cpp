// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnRuntime.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Logging/PGXLogMacros.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXSpawnConfig.h"
#include "PGXSpawnSubsystem.h"
#include "PGXWaveDefinition.h"
#include "Profile/PGXProfileSubsystem.h"

DEFINE_LOG_CATEGORY(LogPGXSpawn);

#define LOCTEXT_NAMESPACE "FPGXSpawnRuntimeModule"

void FPGXSpawnRuntimeModule::StartupModule()
{
	PGX_LOG_INFO(LogPGXSpawn, TEXT("PGXSpawnRuntime: Module started."));

	FPGXObservabilityRegistry::Register(UPGXSpawnConfig::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXWaveDefinition::StaticClass());
#if !UE_BUILD_SHIPPING
	RegisterConsoleCommands();
#endif
}

void FPGXSpawnRuntimeModule::ShutdownModule()
{
#if !UE_BUILD_SHIPPING
	UnregisterConsoleCommands();
#endif
	UE_LOG(LogPGXSpawn, Log, TEXT("PGXSpawnRuntime: Module shut down."));
}

#if !UE_BUILD_SHIPPING
void FPGXSpawnRuntimeModule::RegisterConsoleCommands()
{
	IConsoleManager& Manager = IConsoleManager::Get();

	RegisteredConsoleCommands.Add(Manager.RegisterConsoleCommand(
		TEXT("pgx.spawn.list"),
		TEXT("PGXSpawn: dump all active spawn records to log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(this, &FPGXSpawnRuntimeModule::HandleConsoleList),
		ECVF_Default));
	RegisteredConsoleCommands.Add(Manager.RegisterConsoleCommand(
		TEXT("pgx.spawn.cleanup"),
		TEXT("PGXSpawn: force cleanup of all inactive records."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(this, &FPGXSpawnRuntimeModule::HandleConsoleCleanup),
		ECVF_Default));
	RegisteredConsoleCommands.Add(Manager.RegisterConsoleCommand(
		TEXT("pgx.spawn.budget"),
		TEXT("PGXSpawn: show budget state (current / peak / max)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(this, &FPGXSpawnRuntimeModule::HandleConsoleBudget),
		ECVF_Default));
	RegisteredConsoleCommands.Add(Manager.RegisterConsoleCommand(
		TEXT("pgx.spawn.waves"),
		TEXT("PGXSpawn: show active waves."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(this, &FPGXSpawnRuntimeModule::HandleConsoleWaves),
		ECVF_Default));
	RegisteredConsoleCommands.Add(Manager.RegisterConsoleCommand(
		TEXT("pgx.spawn.triggerpoint"),
		TEXT("PGXSpawn: trigger spawn at a specific SpawnPoint. Usage: pgx.spawn.triggerpoint <PointName>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(this, &FPGXSpawnRuntimeModule::HandleConsoleTriggerPoint),
		ECVF_Default));
	RegisteredConsoleCommands.Add(Manager.RegisterConsoleCommand(
		TEXT("pgx.spawn.pool.clear"),
		TEXT("PGXSpawn: clear the object pool (destroys pooled actors)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(this, &FPGXSpawnRuntimeModule::HandleConsolePoolClear),
		ECVF_Default));
}

void FPGXSpawnRuntimeModule::UnregisterConsoleCommands()
{
	IConsoleManager& Manager = IConsoleManager::Get();
	for (IConsoleCommand* Command : RegisteredConsoleCommands)
	{
		if (Command)
		{
			Manager.UnregisterConsoleObject(Command);
		}
	}
	RegisteredConsoleCommands.Reset();
}

bool FPGXSpawnRuntimeModule::IsConsoleCapabilityAllowed(FName CapabilityName, const TCHAR* CommandName) const
{
	if (const UPGXProfileSubsystem* Profile = UPGXProfileSubsystem::GetCachedInstance())
	{
		if (Profile->IsProfileResolved() && !Profile->IsCapabilityEnabled(CapabilityName))
		{
			UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: %s blocked by active Profile capability '%s'."),
				CommandName, *CapabilityName.ToString());
			return false;
		}
	}
	return true;
}

UPGXSpawnSubsystem* FPGXSpawnRuntimeModule::ResolveSpawnSubsystem(UWorld* World, const TCHAR* CommandName) const
{
	if (!World)
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: %s failed - no World."), CommandName);
		return nullptr;
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	UPGXSpawnSubsystem* SpawnSubsystem = GameInstance ? World->GetSubsystem<UPGXSpawnSubsystem>() : nullptr;
	if (!SpawnSubsystem)
	{
		UE_LOG(LogPGXSpawn, Warning, TEXT("PGXSpawn: %s failed - subsystem unavailable for World '%s'."),
			CommandName, *World->GetName());
	}
	return SpawnSubsystem;
}

void FPGXSpawnRuntimeModule::HandleConsoleList(const TArray<FString>& Args, UWorld* World)
{
	if (!IsConsoleCapabilityAllowed(TEXT("ConsoleCommands"), TEXT("pgx.spawn.list"))) return;
	if (UPGXSpawnSubsystem* Spawn = ResolveSpawnSubsystem(World, TEXT("pgx.spawn.list"))) Spawn->HandleConsoleList(Args);
}

void FPGXSpawnRuntimeModule::HandleConsoleCleanup(const TArray<FString>& Args, UWorld* World)
{
	if (!IsConsoleCapabilityAllowed(TEXT("ConsoleCommands"), TEXT("pgx.spawn.cleanup"))) return;
	if (UPGXSpawnSubsystem* Spawn = ResolveSpawnSubsystem(World, TEXT("pgx.spawn.cleanup"))) Spawn->HandleConsoleCleanup(Args);
}

void FPGXSpawnRuntimeModule::HandleConsoleBudget(const TArray<FString>& Args, UWorld* World)
{
	if (!IsConsoleCapabilityAllowed(TEXT("ConsoleCommands"), TEXT("pgx.spawn.budget"))) return;
	if (UPGXSpawnSubsystem* Spawn = ResolveSpawnSubsystem(World, TEXT("pgx.spawn.budget"))) Spawn->HandleConsoleBudget(Args);
}

void FPGXSpawnRuntimeModule::HandleConsoleWaves(const TArray<FString>& Args, UWorld* World)
{
	if (!IsConsoleCapabilityAllowed(TEXT("ConsoleCommands"), TEXT("pgx.spawn.waves"))) return;
	if (UPGXSpawnSubsystem* Spawn = ResolveSpawnSubsystem(World, TEXT("pgx.spawn.waves"))) Spawn->HandleConsoleWaves(Args);
}

void FPGXSpawnRuntimeModule::HandleConsoleTriggerPoint(const TArray<FString>& Args, UWorld* World)
{
	if (!IsConsoleCapabilityAllowed(TEXT("ConsoleCommands"), TEXT("pgx.spawn.triggerpoint"))) return;
	if (UPGXSpawnSubsystem* Spawn = ResolveSpawnSubsystem(World, TEXT("pgx.spawn.triggerpoint"))) Spawn->HandleConsoleTriggerPoint(Args);
}

void FPGXSpawnRuntimeModule::HandleConsolePoolClear(const TArray<FString>& Args, UWorld* World)
{
	if (!IsConsoleCapabilityAllowed(TEXT("DangerousCommands"), TEXT("pgx.spawn.pool.clear"))) return;
	if (UPGXSpawnSubsystem* Spawn = ResolveSpawnSubsystem(World, TEXT("pgx.spawn.pool.clear"))) Spawn->HandleConsolePoolClear(Args);
}
#endif // !UE_BUILD_SHIPPING

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXSpawnRuntimeModule, PGXSpawnRuntime)

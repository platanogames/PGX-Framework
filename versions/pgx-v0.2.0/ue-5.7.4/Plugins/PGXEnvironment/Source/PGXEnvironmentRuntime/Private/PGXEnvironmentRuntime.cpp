// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentRuntime.h"

#include "Engine/World.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXEnvironmentConfig.h"
#include "PGXEnvironmentSettings.h"
#include "PGXEnvironmentSubsystem.h"
#include "PGXEnvironmentTickProfile.h"
#include "PGXEnvironmentVariable.h"
#include "PGXEnvironmentZoneDefinition.h"
#include "Profile/PGXProfileSubsystem.h"
#include "Utils/FPGXSubsystemResolver.h"

DEFINE_LOG_CATEGORY(LogPGXEnvironment);

#define LOCTEXT_NAMESPACE "FPGXEnvironmentRuntimeModule"

#if !UE_BUILD_SHIPPING
namespace PGXEnvironmentConsole
{
	bool IsConsoleCapabilityEnabled(UWorld* World)
	{
		const UPGXProfileSubsystem* ProfileSubsystem = World
			? FPGXSubsystemResolver::GetGISubsystem<UPGXProfileSubsystem>(World)
			: nullptr;
		return !ProfileSubsystem || ProfileSubsystem->IsCapabilityEnabled(FName(TEXT("ConsoleCommands")));
	}

	void CmdEnvironmentStatus(const TArray<FString>& /*Args*/, UWorld* World)
	{
		if (!IsConsoleCapabilityEnabled(World))
		{
			return;
		}
		UPGXEnvironmentSubsystem* Sub = FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(World);
		if (!IsValid(Sub))
		{
			UE_LOG(LogPGXEnvironment, Log, TEXT("pgx.environment.status: no active UPGXEnvironmentSubsystem for current world."));
			return;
		}
		UE_LOG(LogPGXEnvironment, Log,
			TEXT("pgx.environment.status: HasActiveConfig=%s, ZoneCount=%d, Verbose=%s"),
			Sub->HasActiveConfig() ? TEXT("true") : TEXT("false"),
			Sub->GetCount(),
			Sub->IsVerbose() ? TEXT("true") : TEXT("false"));
	}

	void CmdEnvironmentZones(const TArray<FString>& /*Args*/, UWorld* World)
	{
		if (!IsConsoleCapabilityEnabled(World))
		{
			return;
		}
		UPGXEnvironmentSubsystem* Sub = FPGXSubsystemResolver::GetWorldSubsystem<UPGXEnvironmentSubsystem>(World);
		if (!IsValid(Sub))
		{
			UE_LOG(LogPGXEnvironment, Log, TEXT("pgx.environment.zones: no active UPGXEnvironmentSubsystem for current world."));
			return;
		}
		const TArray<FGameplayTag> Tags = Sub->GetRegisteredZoneTags();
		UE_LOG(LogPGXEnvironment, Log, TEXT("pgx.environment.zones: %d registered zone(s):"), Tags.Num());
		for (const FGameplayTag& ZoneTag : Tags)
		{
			UE_LOG(LogPGXEnvironment, Log, TEXT("  - %s"), *ZoneTag.ToString());
		}
	}
}
#endif

void FPGXEnvironmentRuntimeModule::StartupModule()
{
	UE_LOG(LogPGXEnvironment, Log, TEXT("PGXEnvironmentRuntime: Module started."));

	FPGXObservabilityRegistry::Register(UPGXEnvironmentConfig::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXEnvironmentVariable::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXEnvironmentZoneDefinition::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXEnvironmentTickProfile::StaticClass());
	FPGXObservabilityRegistry::Register(UPGXEnvironmentSettings::StaticClass());

#if !UE_BUILD_SHIPPING
	ConsoleCommands = MakeUnique<FPGXConsoleCommandRegistry>();
	ConsoleCommands->RegisterCommandWithWorldAndArgs(
		TEXT("pgx.environment.status"),
		TEXT("Print active PGXEnvironmentSubsystem status for the current world."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PGXEnvironmentConsole::CmdEnvironmentStatus));
	ConsoleCommands->RegisterCommandWithWorldAndArgs(
		TEXT("pgx.environment.zones"),
		TEXT("List all currently registered PGXEnvironment zone tags."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PGXEnvironmentConsole::CmdEnvironmentZones));
#endif
}

void FPGXEnvironmentRuntimeModule::ShutdownModule()
{
#if !UE_BUILD_SHIPPING
	ConsoleCommands.Reset();
#endif
	UE_LOG(LogPGXEnvironment, Log, TEXT("PGXEnvironmentRuntime: Module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXEnvironmentRuntimeModule, PGXEnvironmentRuntime)

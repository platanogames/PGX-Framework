// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"
#include "Modules/ModuleManager.h"

#if !UE_BUILD_SHIPPING
#include "Utils/FPGXConsoleCommandRegistry.h"
#endif

/**
 * Runtime module for authored environment variables, zone registration,
 * threshold evaluation and bounded variable modifiers.
 */
class FPGXEnvironmentRuntimeModule : public IModuleInterface
{
public:
	void StartupModule() override;
	void ShutdownModule() override;

private:
#if !UE_BUILD_SHIPPING
	TUniquePtr<FPGXConsoleCommandRegistry> ConsoleCommands;
#endif
};

/** Log category shared by the PGXEnvironment runtime module. */
PGXENVIRONMENTRUNTIME_API DECLARE_LOG_CATEGORY_EXTERN(LogPGXEnvironment, Log, All);

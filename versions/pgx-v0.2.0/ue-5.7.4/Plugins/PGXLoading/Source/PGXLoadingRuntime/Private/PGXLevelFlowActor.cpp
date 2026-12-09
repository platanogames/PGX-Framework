// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLevelFlowActor.h"
#include "Logging/PGXLogMacros.h"
#include "PGXLevelFlowSubsystem.h"
#include "PGXLoadingRuntime.h"
#include "Engine/GameInstance.h"
#include "Utils/FPGXSubsystemResolver.h"

APGXLevelFlowActor::APGXLevelFlowActor()
{
	PrimaryActorTick.bCanEverTick = false;
}

void APGXLevelFlowActor::BeginPlay()
{
	Super::BeginPlay();

	if (UPGXLevelFlowSubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXLevelFlowSubsystem>(GetGameInstance()))
	{
		Sub->RegisterLevelFlowActor(this);
	}

	PGX_LOG_INFO(LogPGXLoading, TEXT("[LevelFlowActor] BeginPlay: %s (LevelTag: %s)"),
		*GetName(),
		LevelTag.IsValid() ? *LevelTag.ToString() : TEXT("(none)"));
}

void APGXLevelFlowActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UPGXLevelFlowSubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXLevelFlowSubsystem>(GetGameInstance()))
	{
		Sub->UnregisterLevelFlowActor(this);
	}

	Super::EndPlay(EndPlayReason);
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXCameraSubsystem.h"

#include "PGXCameraMode.h"
#include "PGXCameraRuntime.h"
#include "Engine/World.h"
#include "Logging/PGXLogMacros.h"

// EN: Camera mode manager implementation
// ES: Implementacion del manager de modos de camara

void UPGXCameraSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UPGXCameraSubsystem::Deinitialize()
{
	ClearCameraMode();
	Super::Deinitialize();
}

bool UPGXCameraSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	if (!IsValid(World) || World->bIsTearingDown)
	{
		return false;
	}

	if (World->WorldType == EWorldType::EditorPreview
		|| World->WorldType == EWorldType::GamePreview
		|| World->WorldType == EWorldType::Inactive)
	{
		return false;
	}

	if (IsRunningDedicatedServer() || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	return true;
}

// Thin Blueprint surface; camera component transition logic is outside this subsystem.
bool UPGXCameraSubsystem::SetCameraMode(UPGXCameraMode* NewMode)
{
	if (!IsValid(NewMode))
	{
		return false;
	}

	if (!FMath::IsFinite(NewMode->FieldOfView)
		|| NewMode->FieldOfView < 30.0f
		|| NewMode->FieldOfView > 170.0f
		|| !FMath::IsFinite(NewMode->BlendTime)
		|| NewMode->BlendTime < 0.0f
		|| NewMode->CameraOffset.ContainsNaN())
	{
		PGX_LOG_WARNING(LogPGXCamera, TEXT("PGXCameraSubsystem::SetCameraMode rejected invalid camera mode metrics."));
		return false;
	}

	ActiveCameraMode = NewMode;
	return true;
}

void UPGXCameraSubsystem::ClearCameraMode()
{
	ActiveCameraMode = nullptr;
}

UPGXCameraMode* UPGXCameraSubsystem::GetActiveCameraMode() const
{
	return IsValid(ActiveCameraMode.Get()) ? ActiveCameraMode.Get() : nullptr;
}

FName UPGXCameraSubsystem::GetActiveCameraModeName() const
{
	const UPGXCameraMode* CurrentMode = GetActiveCameraMode();
	return CurrentMode ? CurrentMode->ModeName : NAME_None;
}

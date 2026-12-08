// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Manager/PGXSoundPool.h"
#include "PGXAudioLog.h"
#include "Logging/PGXLogMacros.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Sound/SoundAttenuation.h"

void UPGXSoundPool::Initialize(int32 InInitialSize, int32 InMaxCapacity)
{
	InitialSize = FMath::Max(0, InInitialSize);
	MaxCapacity = FMath::Max(0, InMaxCapacity);
	if (MaxCapacity > 0)
	{
		InitialSize = FMath::Min(InitialSize, MaxCapacity);
	}
	PeakUsage = 0;
	MissCount = 0;
	GrowthEvents = 0;

	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXSoundPool::Initialize — InitialSize=%d, MaxCapacity=%d"),
		InitialSize, MaxCapacity);
}

void UPGXSoundPool::Deinitialize()
{
	for (UAudioComponent* Comp : AvailableComponents)
	{
		if (IsValid(Comp))
		{
			Comp->OnAudioFinishedNative.RemoveAll(this);
			Comp->Stop();
			Comp->DestroyComponent();
		}
	}
	AvailableComponents.Empty();

	for (UAudioComponent* Comp : ActiveComponents)
	{
		if (IsValid(Comp))
		{
			Comp->OnAudioFinishedNative.RemoveAll(this);
			Comp->Stop();
			Comp->DestroyComponent();
		}
	}
	ActiveComponents.Empty();

	PGX_LOG_INFO(LogPGXAudio, TEXT("UPGXSoundPool::Deinitialize — Pool destroyed (peak: %d, misses: %d, growths: %d)"),
		PeakUsage, MissCount, GrowthEvents);
}

void UPGXSoundPool::PruneInvalidComponents(UWorld* CurrentWorld)
{
	AvailableComponents.RemoveAll([CurrentWorld](const TObjectPtr<UAudioComponent>& CompPtr)
	{
		UAudioComponent* Comp = CompPtr.Get();
		if (!IsValid(Comp))
		{
			return true;
		}
		if (CurrentWorld && Comp->GetWorld() != CurrentWorld)
		{
			Comp->Stop();
			Comp->DestroyComponent();
			return true;
		}
		return false;
	});

	ActiveComponents.RemoveAll([CurrentWorld](const TObjectPtr<UAudioComponent>& CompPtr)
	{
		UAudioComponent* Comp = CompPtr.Get();
		if (!IsValid(Comp))
		{
			return true;
		}
		if (CurrentWorld && Comp->GetWorld() != CurrentWorld)
		{
			Comp->Stop();
			Comp->DestroyComponent();
			return true;
		}
		return false;
	});
}

UAudioComponent* UPGXSoundPool::AcquireComponent(UObject* WorldContextObject)
{
	if (!WorldContextObject || !GEngine || IsRunningDedicatedServer())
	{
		return nullptr;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!IsValid(World) || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}

	PruneInvalidComponents(World);

	while (AvailableComponents.Num() > 0)
	{
		UAudioComponent* Comp = AvailableComponents.Pop(EAllowShrinking::No);
		if (IsValid(Comp))
		{
			ActiveComponents.AddUnique(Comp);
			PeakUsage = FMath::Max(PeakUsage, ActiveComponents.Num());
			return Comp;
		}
	}

	MissCount++;

	const int32 TotalComponents = ActiveComponents.Num() + AvailableComponents.Num();
	if (MaxCapacity > 0 && TotalComponents >= MaxCapacity)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("AcquireComponent — Pool exhausted (max: %d)"), MaxCapacity);
		return nullptr;
	}

	const int32 DesiredBatch = (TotalComponents == 0 && InitialSize > 0) ? InitialSize : 8;
	const int32 GrowCount = MaxCapacity > 0 ? FMath::Min(DesiredBatch, MaxCapacity - TotalComponents) : DesiredBatch;
	GrowPool(GrowCount, World);

	while (AvailableComponents.Num() > 0)
	{
		UAudioComponent* Comp = AvailableComponents.Pop(EAllowShrinking::No);
		if (IsValid(Comp))
		{
			ActiveComponents.AddUnique(Comp);
			PeakUsage = FMath::Max(PeakUsage, ActiveComponents.Num());
			return Comp;
		}
	}

	return nullptr;
}

void UPGXSoundPool::ReleaseComponent(UAudioComponent* Component)
{
	if (!IsValid(Component))
	{
		PruneInvalidComponents(nullptr);
		return;
	}

	if (Component->IsPlaying())
	{
		Component->Stop();
	}
	Component->SetSound(nullptr);
	Component->SoundClassOverride = nullptr;
	Component->SetModulationRouting({}, EModulationDestination::Volume, EModulationRouting::Inherit);
	Component->SetAttenuationSettings(nullptr);
	Component->ConcurrencySet.Reset();
	Component->SetVolumeMultiplier(1.0f);
	Component->SetPitchMultiplier(1.0f);
	Component->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);

	ActiveComponents.Remove(Component);

	const int32 TotalComponents = ActiveComponents.Num() + AvailableComponents.Num();
	if (MaxCapacity > 0 && TotalComponents >= MaxCapacity)
	{
		Component->DestroyComponent();
		return;
	}

	AvailableComponents.AddUnique(Component);
}

bool UPGXSoundPool::IsActivePooledComponent(const UAudioComponent* Component) const
{
	if (!IsValid(Component))
	{
		return false;
	}
	for (const TObjectPtr<UAudioComponent>& Ptr : ActiveComponents)
	{
		if (Ptr.Get() == Component)
		{
			return true;
		}
	}
	return false;
}

void UPGXSoundPool::EnforceMaxCapacity(int32 NewMaxCapacity)
{
	if (NewMaxCapacity <= 0)
	{
		return;
	}

	MaxCapacity = FMath::Min(MaxCapacity > 0 ? MaxCapacity : NewMaxCapacity, NewMaxCapacity);
	InitialSize = FMath::Min(InitialSize, MaxCapacity);

	while (ActiveComponents.Num() + AvailableComponents.Num() > MaxCapacity && AvailableComponents.Num() > 0)
	{
		UAudioComponent* Excess = AvailableComponents.Pop(EAllowShrinking::No);
		if (IsValid(Excess))
		{
			Excess->Stop();
			Excess->DestroyComponent();
		}
	}
}

FPGXSoundPoolStats UPGXSoundPool::GetStats() const
{
	FPGXSoundPoolStats Stats;
	Stats.TotalCapacity = AvailableComponents.Num() + ActiveComponents.Num();
	Stats.InUse = ActiveComponents.Num();
	Stats.Available = AvailableComponents.Num();
	Stats.PeakUsage = PeakUsage;
	Stats.MissCount = MissCount;
	Stats.GrowthEvents = GrowthEvents;
	return Stats;
}

FPGXAudioMemoryInfo UPGXSoundPool::GetMemoryInfo() const
{
	FPGXAudioMemoryInfo Info;
	Info.PoolAllocated = AvailableComponents.Num() + ActiveComponents.Num();
	Info.PoolInUse = ActiveComponents.Num();
	Info.PeakConcurrent = PeakUsage;
	Info.EstimatedMemoryBytes = Info.PoolAllocated * 4096;
	return Info;
}

void UPGXSoundPool::GrowPool(int32 Count, UObject* WorldContextObject)
{
	if (Count <= 0 || !WorldContextObject || !GEngine || IsRunningDedicatedServer())
	{
		return;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!IsValid(World) || World->GetNetMode() == NM_DedicatedServer)
	{
		PGX_LOG_WARNING(LogPGXAudio, TEXT("GrowPool — No valid world context for component creation"));
		return;
	}

	int32 CreatedCount = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		UAudioComponent* NewComp = NewObject<UAudioComponent>(World, NAME_None, RF_Transient);
		if (IsValid(NewComp))
		{
			NewComp->bAutoActivate = false;
			NewComp->bAutoDestroy = false;
			NewComp->bAllowSpatialization = false;
			NewComp->RegisterComponentWithWorld(World);
			AvailableComponents.Add(NewComp);
			++CreatedCount;
		}
	}

	if (CreatedCount > 0)
	{
		GrowthEvents++;
		PGX_LOG_INFO(LogPGXAudio, TEXT("GrowPool — Added %d dormant components (total: %d)"),
			CreatedCount, AvailableComponents.Num() + ActiveComponents.Num());
	}
}

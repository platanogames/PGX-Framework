// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Backend/PGXAudioBackend.h"
#include "PGXAudioBackendModulation.generated.h"

class UPGXAudioChannelConfig;
class USoundControlBus;
class USoundControlBusMix;
class UWorld;

/**
 * EN: Modulation audio backend using ControlBus and ControlBusMix.
 *     Uses real UWorld context from the owner GameInstance for AudioModulation calls
 *     and keeps strong GC retention for channel configs and control buses.
 *
 * ES: Backend de audio Modulation usando ControlBus y ControlBusMix.
 *     Usa contexto UWorld real del GameInstance propietario para AudioModulation
 *     y mantiene retencion GC fuerte para configs de canal y control buses.
 */
UCLASS()
class PGXAUDIORUNTIME_API UPGXAudioBackendModulation : public UPGXAudioBackend
{
	GENERATED_BODY()

public:
	//~ Begin UPGXAudioBackend Interface
	bool InitializeBackend(const UPGXAudioConfig* Config) override;
	void ShutdownBackend() override;
	EPGXAudioBackendType GetBackendType() const override { return EPGXAudioBackendType::Modulation; }
	void SetChannelVolume(const FGameplayTag& ChannelTag, float Volume) override;
	float GetChannelVolume(const FGameplayTag& ChannelTag) const override;
	void SetChannelMuted(const FGameplayTag& ChannelTag, bool bMuted) override;
	bool IsChannelMuted(const FGameplayTag& ChannelTag) const override;
	void ApplyMixLayer(EPGXMixLayer Layer, const TMap<FGameplayTag, float>& ChannelValues) override;
	void RemoveMixLayer(EPGXMixLayer Layer) override;
	void ApplyEffectiveChannelVolume(const FGameplayTag& ChannelTag, float EffectiveVolume) override;
	void RegisterOrUpdateChannelConfig(const UPGXAudioChannelConfig* ChannelConfig) override;
	TArray<FGameplayTag> GetRegisteredChannelTags() const override;
	FString GetStatusText() const override;
	bool IsOperational() const override { return bInitialized; }
	//~ End UPGXAudioBackend Interface

private:
	/** EN: Per-channel runtime state / ES: Estado runtime por canal */
	struct FChannelState
	{
		float Volume = 1.0f;
		bool bMuted = false;
		TWeakObjectPtr<UPGXAudioChannelConfig> Config;
		TWeakObjectPtr<USoundControlBus> ControlBus;
	};

	/** EN: Channel states keyed by tag / ES: Estados de canal indexados por tag */
	TMap<FGameplayTag, FChannelState> ChannelStates;

	/** EN: Strong GC retention for discovered channel configs / ES: Retencion GC fuerte para configs de canal */
	UPROPERTY()
	TMap<FGameplayTag, TObjectPtr<UPGXAudioChannelConfig>> RetainedChannelConfigs;

	/** EN: Strong GC retention for ControlBus assets / ES: Retencion GC fuerte para assets ControlBus */
	UPROPERTY()
	TMap<FGameplayTag, TObjectPtr<USoundControlBus>> RetainedControlBuses;

	/** EN: Cached active mix layer overrides by layer / ES: Overrides de mezcla cacheados por capa */
	TMap<EPGXMixLayer, TMap<FGameplayTag, float>> LayerChannelOverrides;

	/** EN: Whether backend is initialized / ES: Si el backend esta inicializado */
	bool bInitialized = false;

	/** EN: Resolve active world context for AudioModulation calls / ES: Resolver contexto de mundo activo */
	UWorld* ResolveWorldContext() const;

	/** EN: Compute final effective volume combining base + active layers / ES: Calcular volumen efectivo combinando base + capas */
	float ComputeEffectiveVolume(const FGameplayTag& ChannelTag) const;

	/** EN: Apply the effective volume through ControlBus / ES: Aplicar el volumen efectivo a traves de ControlBus */
	void ApplyVolumeToControlBus(const FGameplayTag& ChannelTag, float EffectiveVolume);
};

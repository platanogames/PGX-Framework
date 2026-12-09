// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Backend/PGXAudioBackend.h"
#include "PGXAudioBackendLegacy.generated.h"

class UPGXAudioChannelConfig;
class USoundClass;
class USoundMix;
class UWorld;

/**
 * EN: Legacy audio backend using transient SoundMix overrides and SoundClass routing.
 *     Pushes a transient USoundMix per active backend lifecycle without mutating
 *     source USoundClass assets on disk/in memory.
 *
 * ES: Backend de audio Legacy usando overrides transient de SoundMix y SoundClass.
 *     Empuja un USoundMix transient sin mutar assets USoundClass en editor/memoria.
 */
UCLASS()
class PGXAUDIORUNTIME_API UPGXAudioBackendLegacy : public UPGXAudioBackend
{
	GENERATED_BODY()

public:
	//~ Begin UPGXAudioBackend Interface
	bool InitializeBackend(const UPGXAudioConfig* Config) override;
	void ShutdownBackend() override;
	EPGXAudioBackendType GetBackendType() const override { return EPGXAudioBackendType::Legacy; }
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
	};

	/** EN: Channel states keyed by tag / ES: Estados de canal indexados por tag */
	TMap<FGameplayTag, FChannelState> ChannelStates;

	/** EN: Strong GC retention for discovered channel configs / ES: Retencion GC fuerte para configs de canal */
	UPROPERTY()
	TMap<FGameplayTag, TObjectPtr<UPGXAudioChannelConfig>> RetainedChannelConfigs;

	/** EN: Strong GC retention for loaded SoundClasses / ES: Retencion GC fuerte para SoundClasses */
	UPROPERTY()
	TMap<FGameplayTag, TObjectPtr<USoundClass>> RetainedSoundClasses;

	/** EN: Transient SoundMix modifier pushed for non-destructive overrides / ES: SoundMix transient para overrides no destructivos */
	UPROPERTY()
	TObjectPtr<USoundMix> ActiveSoundMix = nullptr;

	/** EN: Cached active mix layer overrides by layer / ES: Overrides de mezcla cacheados por capa */
	TMap<EPGXMixLayer, TMap<FGameplayTag, float>> LayerChannelOverrides;

	/** EN: Whether backend is initialized / ES: Si el backend esta inicializado */
	bool bInitialized = false;

	/** EN: Resolve active world context for GameplayStatics calls / ES: Resolver contexto de mundo activo */
	UWorld* ResolveWorldContext() const;

	/** EN: Compute final effective volume combining base + active layers / ES: Calcular volumen efectivo combinando base + capas */
	float ComputeEffectiveVolume(const FGameplayTag& ChannelTag) const;

	/** EN: Apply the effective volume through transient SoundMix / ES: Aplicar volumen efectivo via SoundMix transient */
	void ApplyVolumeToSoundClass(const FGameplayTag& ChannelTag, float EffectiveVolume);
};

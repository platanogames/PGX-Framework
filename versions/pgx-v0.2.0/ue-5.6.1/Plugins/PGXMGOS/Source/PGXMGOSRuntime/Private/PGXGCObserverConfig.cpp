// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXGCObserverConfig.h"
#include "Observability/PGXCoreObservability.h"

namespace
{
	float SanitizeFloatRange(float Value, float DefaultValue, float MinVal, float MaxVal)
	{
		if (!FMath::IsFinite(Value))
		{
			return DefaultValue;
		}
		return FMath::Clamp(Value, MinVal, MaxVal);
	}
}

void UPGXGCObserverConfig::PostLoad()
{
	Super::PostLoad();
	SanitizeSettings();
}

void UPGXGCObserverConfig::SanitizeSettings()
{
	HistoryWindowSize = FMath::Clamp(HistoryWindowSize, 4, 256);
	TestWindowSize = FMath::Clamp(TestWindowSize, 2, 16);
	WarmupCycles = FMath::Clamp(WarmupCycles, 1, 128);
	ConfirmCycles = FMath::Clamp(ConfirmCycles, 1, 32);
	TopKClasses = FMath::Clamp(TopKClasses, 1, 50);
	SnapshotFrequency = FMath::Clamp(SnapshotFrequency, 1, 10);
	MaxIncidentHistory = FMath::Clamp(MaxIncidentHistory, 0, 10000);

	ThresholdAccumulation = SanitizeFloatRange(ThresholdAccumulation, 0.005f, 0.001f, 0.1f);
	ThresholdLeak = SanitizeFloatRange(ThresholdLeak, 0.01f, 0.005f, 0.5f);
	if (ThresholdLeak < ThresholdAccumulation)
	{
		ThresholdLeak = ThresholdAccumulation;
	}
	ThresholdVarianceDuration = SanitizeFloatRange(ThresholdVarianceDuration, 5.0f, 0.1f, 100.0f);
	ThresholdPKRatio = SanitizeFloatRange(ThresholdPKRatio, 0.1f, 0.01f, 0.5f);
	ThresholdZScoreDuration = SanitizeFloatRange(ThresholdZScoreDuration, 3.0f, 1.0f, 10.0f);
	ThresholdZScoreDestruction = SanitizeFloatRange(ThresholdZScoreDestruction, 2.5f, 1.0f, 10.0f);
	ThresholdDrift = SanitizeFloatRange(ThresholdDrift, 500.0f, 10.0f, 10000.0f);
	EpsilonAbsolute = SanitizeFloatRange(EpsilonAbsolute, 5.0f, 0.0f, 100.0f);
	EpsilonRelative = SanitizeFloatRange(EpsilonRelative, 0.01f, 0.001f, 0.1f);
	InterCycleCheckInterval = SanitizeFloatRange(InterCycleCheckInterval, 5.0f, 1.0f, 60.0f);
	CriticalGrowthThreshold = SanitizeFloatRange(CriticalGrowthThreshold, 10000.0f, 100.0f, 100000.0f);
	ProcessMemoryDriftThresholdMB = SanitizeFloatRange(ProcessMemoryDriftThresholdMB, 100.0f, 10.0f, 2048.0f);
}

FPGXJsonValue UPGXGCObserverConfig::ToJson() const
{
	return PGXCoreObservability::MakeJsonEnvelope(this, GetSchemaVersion());
}

FPGXValidationResult UPGXGCObserverConfig::FromJson(const FPGXJsonValue& Json)
{
	return PGXCoreObservability::ValidateJsonEnvelope(Json);
}

FName UPGXGCObserverConfig::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXGCObserverConfig::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

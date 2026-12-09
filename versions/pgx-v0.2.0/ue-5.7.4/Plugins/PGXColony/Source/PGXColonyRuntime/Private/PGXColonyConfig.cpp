// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXColonyConfig.h"

#include "PGXColonyObservability.h"
#include "Dom/JsonObject.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const FName UPGXColonyConfig::SchemaVersion(TEXT("1.0"));

FPGXJsonValue UPGXColonyConfig::ToJson() const
{
	const float SafeWeight = FMath::IsFinite(DefaultWorkerRoleWeight) ? DefaultWorkerRoleWeight : 0.0f;
	const float SafeDecay = FMath::IsFinite(DefaultMoraleDecayRate) ? DefaultMoraleDecayRate : 0.0f;
	const float SafeConflict = FMath::IsFinite(ConflictMoraleThreshold) ? ConflictMoraleThreshold : 0.0f;
	const float SafeDormancy = FMath::IsFinite(DormancyThresholdSeconds) ? DormancyThresholdSeconds : 5.0f;

	const FString DataJson = FString::Printf(
		TEXT("{\"MaxSurvivorsPerSettlement\":%d,\"DefaultWorkerRoleWeight\":%.6f,\"DefaultMoraleDecayRate\":%.6f,\"ConflictMoraleThreshold\":%.6f,\"DormancyThresholdSeconds\":%.6f,\"bQueueDormantEventsForCatchUp\":%s}"),
		MaxSurvivorsPerSettlement,
		SafeWeight,
		SafeDecay,
		SafeConflict,
		SafeDormancy,
		bQueueDormantEventsForCatchUp ? TEXT("true") : TEXT("false"));
	return PGXColonyObservability::MakeJsonEnvelope(this, GetSchemaVersion(), DataJson);
}

FPGXValidationResult UPGXColonyConfig::FromJson(const FPGXJsonValue& Json)
{
	FPGXValidationResult EnvelopeValidation = PGXCoreObservability::ValidateJsonEnvelope(Json);
	if (!EnvelopeValidation.bValid)
	{
		return EnvelopeValidation;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.JsonParseError")), TEXT("root"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Failed to parse JSON envelope.")));
		return EnvelopeValidation;
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.MissingSchema")), TEXT("schema"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Missing 'schema' object.")));
		return EnvelopeValidation;
	}

	FString ParsedType;
	FString ParsedVersion;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	(*SchemaObj)->TryGetStringField(TEXT("version"), ParsedVersion);
	if (ParsedType != GetClass()->GetName())
	{
		EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.SchemaTypeMismatch")), TEXT("schema.type"), FText::FromString(FString::Printf(
			TEXT("PGXColonyConfig::FromJson: Schema type mismatch (expected '%s', got '%s')."),
			*GetClass()->GetName(), *ParsedType)));
		return EnvelopeValidation;
	}
	if (ParsedVersion != GetSchemaVersion().ToString())
	{
		EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.SchemaVersionMismatch")), TEXT("schema.version"), FText::FromString(FString::Printf(
			TEXT("PGXColonyConfig::FromJson: Schema version mismatch (expected '%s', got '%s')."),
			*GetSchemaVersion().ToString(), *ParsedVersion)));
		return EnvelopeValidation;
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataObj) || !DataObj || !DataObj->IsValid())
	{
		EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.MissingData")), TEXT("data"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Missing 'data' object.")));
		return EnvelopeValidation;
	}

	int32 NewMaxSurvivors = MaxSurvivorsPerSettlement;
	double TmpNumber = 0.0;
	if ((*DataObj)->HasField(TEXT("MaxSurvivorsPerSettlement")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("MaxSurvivorsPerSettlement"), TmpNumber)
			|| !FMath::IsFinite(TmpNumber)
			|| FMath::FloorToDouble(TmpNumber) != TmpNumber
			|| TmpNumber < 1.0
			|| TmpNumber > 256.0)
		{
			EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.InvalidMaxSurvivors")), TEXT("data.MaxSurvivorsPerSettlement"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Invalid 'MaxSurvivorsPerSettlement' (expected integer in [1, 256]).")));
			return EnvelopeValidation;
		}
		NewMaxSurvivors = static_cast<int32>(TmpNumber);
	}

	float NewWorkerWeight = DefaultWorkerRoleWeight;
	if ((*DataObj)->HasField(TEXT("DefaultWorkerRoleWeight")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("DefaultWorkerRoleWeight"), TmpNumber)
			|| !FMath::IsFinite(TmpNumber)
			|| TmpNumber < 0.0
			|| TmpNumber > 1.0)
		{
			EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.InvalidWorkerWeight")), TEXT("data.DefaultWorkerRoleWeight"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Invalid 'DefaultWorkerRoleWeight' (expected [0.0, 1.0]).")));
			return EnvelopeValidation;
		}
		NewWorkerWeight = static_cast<float>(TmpNumber);
	}

	float NewMoraleDecay = DefaultMoraleDecayRate;
	if ((*DataObj)->HasField(TEXT("DefaultMoraleDecayRate")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("DefaultMoraleDecayRate"), TmpNumber)
			|| !FMath::IsFinite(TmpNumber)
			|| TmpNumber < 0.0)
		{
			EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.InvalidMoraleDecay")), TEXT("data.DefaultMoraleDecayRate"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Invalid 'DefaultMoraleDecayRate' (expected >= 0.0).")));
			return EnvelopeValidation;
		}
		NewMoraleDecay = static_cast<float>(TmpNumber);
	}

	float NewConflictThreshold = ConflictMoraleThreshold;
	if ((*DataObj)->HasField(TEXT("ConflictMoraleThreshold")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("ConflictMoraleThreshold"), TmpNumber)
			|| !FMath::IsFinite(TmpNumber)
			|| TmpNumber < 0.0
			|| TmpNumber > 1.0)
		{
			EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.InvalidConflictThreshold")), TEXT("data.ConflictMoraleThreshold"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Invalid 'ConflictMoraleThreshold' (expected [0.0, 1.0]).")));
			return EnvelopeValidation;
		}
		NewConflictThreshold = static_cast<float>(TmpNumber);
	}

	float NewDormancyThreshold = DormancyThresholdSeconds;
	if ((*DataObj)->HasField(TEXT("DormancyThresholdSeconds")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("DormancyThresholdSeconds"), TmpNumber)
			|| !FMath::IsFinite(TmpNumber)
			|| TmpNumber < 5.0)
		{
			EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.InvalidDormancyThreshold")), TEXT("data.DormancyThresholdSeconds"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Invalid 'DormancyThresholdSeconds' (expected >= 5.0).")));
			return EnvelopeValidation;
		}
		NewDormancyThreshold = static_cast<float>(TmpNumber);
	}

	bool NewQueueDormant = bQueueDormantEventsForCatchUp;
	if ((*DataObj)->HasField(TEXT("bQueueDormantEventsForCatchUp")))
	{
		if (!(*DataObj)->TryGetBoolField(TEXT("bQueueDormantEventsForCatchUp"), NewQueueDormant))
		{
			EnvelopeValidation.AddError(FName(TEXT("PGX.Colony.InvalidQueueDormant")), TEXT("data.bQueueDormantEventsForCatchUp"), FText::FromString(TEXT("PGXColonyConfig::FromJson: Invalid 'bQueueDormantEventsForCatchUp' (expected boolean).")));
			return EnvelopeValidation;
		}
	}

	// Atomic apply after all checks pass.
	MaxSurvivorsPerSettlement = NewMaxSurvivors;
	DefaultWorkerRoleWeight = NewWorkerWeight;
	DefaultMoraleDecayRate = NewMoraleDecay;
	ConflictMoraleThreshold = NewConflictThreshold;
	DormancyThresholdSeconds = NewDormancyThreshold;
	bQueueDormantEventsForCatchUp = NewQueueDormant;
	return EnvelopeValidation;
}

FName UPGXColonyConfig::GetSchemaVersion() const
{
	return SchemaVersion;
}

FPGXSchemaDescriptor UPGXColonyConfig::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnConfig.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Observability/PGXCoreObservability.h"
#include "PGXSpawnObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

const FName UPGXSpawnConfig::SchemaVersion(TEXT("1.0"));

bool UPGXSpawnConfig::IsConfigValid() const
{
	return MaxConcurrentActors >= 1
		&& ObjectPoolInitialSizePerClass >= 0
		&& FMath::IsFinite(DefaultWaveDelay) && DefaultWaveDelay >= 0.0f
		&& FMath::IsFinite(BudgetWarningThresholdPercent) && BudgetWarningThresholdPercent >= 0.0f && BudgetWarningThresholdPercent <= 1.0f
		&& FMath::IsFinite(SpawnCheckInterval) && SpawnCheckInterval > 0.0f
		&& FMath::IsFinite(MaxSpawnDistance) && MaxSpawnDistance >= 0.0f
		&& FMath::IsFinite(MinSpawnDistance) && MinSpawnDistance >= 0.0f
		&& MinSpawnDistance <= MaxSpawnDistance;
}

FPGXJsonValue UPGXSpawnConfig::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetNumberField(TEXT("MaxConcurrentActors"), MaxConcurrentActors);
	DataObj->SetNumberField(TEXT("DefaultWaveDelay"), FMath::IsFinite(DefaultWaveDelay) ? DefaultWaveDelay : 5.0f);
	DataObj->SetBoolField(TEXT("bUsePoolingForSpawns"), bUsePoolingForSpawns);
	DataObj->SetNumberField(TEXT("ObjectPoolInitialSizePerClass"), ObjectPoolInitialSizePerClass);
	DataObj->SetNumberField(TEXT("BudgetWarningThresholdPercent"), FMath::IsFinite(BudgetWarningThresholdPercent) ? BudgetWarningThresholdPercent : 0.8f);

	TArray<TSharedPtr<FJsonValue>> CondTagsArray;
	for (const FPGXSpawnConditionDefinition& Cond : GlobalConditions)
	{
		CondTagsArray.Add(MakeShared<FJsonValueString>(Cond.ConditionTag.ToString()));
	}
	DataObj->SetArrayField(TEXT("GlobalConditions"), CondTagsArray);
	DataObj->SetNumberField(TEXT("SpawnCheckInterval"), FMath::IsFinite(SpawnCheckInterval) ? SpawnCheckInterval : 0.5f);
	DataObj->SetNumberField(TEXT("MaxSpawnDistance"), FMath::IsFinite(MaxSpawnDistance) ? MaxSpawnDistance : 10000.0f);
	DataObj->SetNumberField(TEXT("MinSpawnDistance"), FMath::IsFinite(MinSpawnDistance) ? MinSpawnDistance : 500.0f);

	FString DataJson;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&DataJson);
	FJsonSerializer::Serialize(DataObj, Writer);
	return PGXSpawnObservability::MakeJsonEnvelope(this, GetSchemaVersion(), DataJson);
}

FPGXValidationResult UPGXSpawnConfig::FromJson(const FPGXJsonValue& Json)
{
	const FPGXValidationResult EnvelopeCheck = PGXCoreObservability::ValidateJsonEnvelope(Json);
	if (!EnvelopeCheck.bValid)
	{
		return EnvelopeCheck;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MalformedJson"), TEXT("JsonString"), NSLOCTEXT("PGXSpawn", "ConfigMalformedJson", "Malformed JSON payload"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingSchema"), TEXT("schema"), NSLOCTEXT("PGXSpawn", "ConfigMissingSchema", "Missing schema object"));
	}

	FString SchemaType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), SchemaType);
	if (!SchemaType.IsEmpty() && SchemaType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaTypeMismatch"), TEXT("schema.type"), NSLOCTEXT("PGXSpawn", "ConfigTypeMismatch", "Schema type mismatch"));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (RootObj->TryGetObjectField(TEXT("data"), DataObj) && DataObj && DataObj->IsValid())
	{
		int32 NextMaxConcurrent = MaxConcurrentActors;
		float NextWaveDelay = DefaultWaveDelay;
		bool NextPooling = bUsePoolingForSpawns;
		int32 NextPoolInitial = ObjectPoolInitialSizePerClass;
		float NextThreshold = BudgetWarningThresholdPercent;
		float NextCheckInterval = SpawnCheckInterval;
		float NextMaxDist = MaxSpawnDistance;
		float NextMinDist = MinSpawnDistance;

		double NumVal = 0.0;
		if ((*DataObj)->TryGetNumberField(TEXT("MaxConcurrentActors"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 1.0 || NumVal > static_cast<double>(MAX_int32))
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidMaxConcurrentActors"), TEXT("MaxConcurrentActors"), NSLOCTEXT("PGXSpawn", "InvalidMaxConcurrent", "MaxConcurrentActors must be >= 1"));
			}
			NextMaxConcurrent = FMath::RoundToInt(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("DefaultWaveDelay"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidDefaultWaveDelay"), TEXT("DefaultWaveDelay"), NSLOCTEXT("PGXSpawn", "InvalidWaveDelay", "DefaultWaveDelay must be finite >= 0"));
			}
			NextWaveDelay = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("ObjectPoolInitialSizePerClass"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0 || NumVal > static_cast<double>(MAX_int32))
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidPoolInitialSize"), TEXT("ObjectPoolInitialSizePerClass"), NSLOCTEXT("PGXSpawn", "InvalidPoolInitial", "ObjectPoolInitialSizePerClass must be >= 0"));
			}
			NextPoolInitial = FMath::RoundToInt(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("BudgetWarningThresholdPercent"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0 || NumVal > 1.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidThreshold"), TEXT("BudgetWarningThresholdPercent"), NSLOCTEXT("PGXSpawn", "InvalidThreshold", "BudgetWarningThresholdPercent must be in [0, 1]"));
			}
			NextThreshold = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("SpawnCheckInterval"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal <= 0.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidCheckInterval"), TEXT("SpawnCheckInterval"), NSLOCTEXT("PGXSpawn", "InvalidInterval", "SpawnCheckInterval must be > 0"));
			}
			NextCheckInterval = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("MaxSpawnDistance"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidMaxSpawnDistance"), TEXT("MaxSpawnDistance"), NSLOCTEXT("PGXSpawn", "InvalidMaxDist", "MaxSpawnDistance must be >= 0"));
			}
			NextMaxDist = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("MinSpawnDistance"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidMinSpawnDistance"), TEXT("MinSpawnDistance"), NSLOCTEXT("PGXSpawn", "InvalidMinDist", "MinSpawnDistance must be >= 0"));
			}
			NextMinDist = static_cast<float>(NumVal);
		}
		if (NextMinDist > NextMaxDist)
		{
			return FPGXValidationResult::MakeFailure(TEXT("InvalidDistanceRange"), TEXT("MinSpawnDistance"), NSLOCTEXT("PGXSpawn", "InvalidDistRange", "MinSpawnDistance cannot exceed MaxSpawnDistance"));
		}

		bool BoolVal = false;
		if ((*DataObj)->TryGetBoolField(TEXT("bUsePoolingForSpawns"), BoolVal))
		{
			NextPooling = BoolVal;
		}

		MaxConcurrentActors = NextMaxConcurrent;
		DefaultWaveDelay = NextWaveDelay;
		bUsePoolingForSpawns = NextPooling;
		ObjectPoolInitialSizePerClass = NextPoolInitial;
		BudgetWarningThresholdPercent = NextThreshold;
		SpawnCheckInterval = NextCheckInterval;
		MaxSpawnDistance = NextMaxDist;
		MinSpawnDistance = NextMinDist;
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXSpawnConfig::GetSchemaVersion() const
{
	return SchemaVersion;
}

FPGXSchemaDescriptor UPGXSpawnConfig::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

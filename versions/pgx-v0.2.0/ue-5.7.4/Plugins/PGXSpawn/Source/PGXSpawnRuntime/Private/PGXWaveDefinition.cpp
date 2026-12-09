// Copyright PGX Framework. All Rights Reserved.

#include "PGXWaveDefinition.h"

#include "Dom/JsonObject.h"
#include "GameplayTagsManager.h"
#include "Observability/PGXCoreObservability.h"
#include "PGXSpawnObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

const FName UPGXWaveDefinition::SchemaVersion(TEXT("1.0"));

FPGXJsonValue UPGXWaveDefinition::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("WaveName"), WaveName.ToString());
	DataObj->SetStringField(TEXT("WaveTag"), WaveTag.ToString());
	DataObj->SetStringField(TEXT("DefaultSpawnClass"), DefaultSpawnClass ? DefaultSpawnClass->GetPathName() : TEXT(""));
	DataObj->SetNumberField(TEXT("TotalSpawnCount"), TotalSpawnCount);
	DataObj->SetNumberField(TEXT("SpawnInterval"), FMath::IsFinite(SpawnInterval) ? SpawnInterval : 1.0f);

	FString DataJson;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&DataJson);
	FJsonSerializer::Serialize(DataObj, Writer);
	return PGXSpawnObservability::MakeJsonEnvelope(this, GetSchemaVersion(), DataJson);
}

FPGXValidationResult UPGXWaveDefinition::FromJson(const FPGXJsonValue& Json)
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
		return FPGXValidationResult::MakeFailure(TEXT("MalformedJson"), TEXT("JsonString"), NSLOCTEXT("PGXSpawn", "WaveMalformedJson", "Malformed JSON payload"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingSchema"), TEXT("schema"), NSLOCTEXT("PGXSpawn", "WaveMissingSchema", "Missing schema object"));
	}

	FString SchemaType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), SchemaType);
	if (!SchemaType.IsEmpty() && SchemaType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaTypeMismatch"), TEXT("schema.type"), NSLOCTEXT("PGXSpawn", "WaveTypeMismatch", "Schema type mismatch"));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (RootObj->TryGetObjectField(TEXT("data"), DataObj) && DataObj && DataObj->IsValid())
	{
		FName NextWaveName = WaveName;
		FGameplayTag NextWaveTag = WaveTag;
		int32 NextTotalCount = TotalSpawnCount;
		float NextInterval = SpawnInterval;

		FString StrVal;
		if ((*DataObj)->TryGetStringField(TEXT("WaveName"), StrVal))
		{
			NextWaveName = StrVal.IsEmpty() ? NAME_None : FName(*StrVal);
		}
		if ((*DataObj)->TryGetStringField(TEXT("WaveTag"), StrVal))
		{
			NextWaveTag = StrVal.IsEmpty() ? FGameplayTag() : UGameplayTagsManager::Get().RequestGameplayTag(FName(*StrVal), false);
		}

		double NumVal = 0.0;
		if ((*DataObj)->TryGetNumberField(TEXT("TotalSpawnCount"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0 || NumVal > static_cast<double>(MAX_int32))
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidTotalSpawnCount"), TEXT("TotalSpawnCount"), NSLOCTEXT("PGXSpawn", "InvalidWaveCount", "TotalSpawnCount must be >= 0"));
			}
			NextTotalCount = FMath::RoundToInt(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("SpawnInterval"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal <= 0.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidSpawnInterval"), TEXT("SpawnInterval"), NSLOCTEXT("PGXSpawn", "InvalidWaveInterval", "SpawnInterval must be > 0"));
			}
			NextInterval = static_cast<float>(NumVal);
		}

		WaveName = NextWaveName;
		WaveTag = NextWaveTag;
		TotalSpawnCount = NextTotalCount;
		SpawnInterval = NextInterval;
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXWaveDefinition::GetSchemaVersion() const
{
	return SchemaVersion;
}

FPGXSchemaDescriptor UPGXWaveDefinition::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

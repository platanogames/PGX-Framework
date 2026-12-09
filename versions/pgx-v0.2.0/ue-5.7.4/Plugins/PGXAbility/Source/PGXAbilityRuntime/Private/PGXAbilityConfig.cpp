// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilityConfig.h"

#include "Dom/JsonObject.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace PGXAbilityConfigJson
{
	bool ReadFiniteFloat(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, double MinVal, double MaxVal, float& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		double Raw = 0.0;
		if (!DataObj->TryGetNumberField(Field, Raw) || !FMath::IsFinite(Raw))
		{
			OutResult.AddError(TEXT("InvalidNumber"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXAbilityConfig", "InvalidNum", "Field '{0}' must be finite"), FText::FromString(Field)));
			return false;
		}
		if (Raw < MinVal || Raw > MaxVal)
		{
			OutResult.AddError(TEXT("OutOfRange"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXAbilityConfig", "FloatRange", "Field '{0}' value out of range"), FText::FromString(Field)));
			return false;
		}
		OutVal = static_cast<float>(Raw);
		return true;
	}

	bool ReadIntRange(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, int32 MinVal, int32 MaxVal, int32& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		double Raw = 0.0;
		if (!DataObj->TryGetNumberField(Field, Raw) || !FMath::IsFinite(Raw) || !FMath::IsNearlyEqual(Raw, FMath::RoundToDouble(Raw)))
		{
			OutResult.AddError(TEXT("InvalidInteger"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXAbilityConfig", "InvalidInt", "Field '{0}' must be an integer"), FText::FromString(Field)));
			return false;
		}
		const int64 Rounded = FMath::RoundToInt64(Raw);
		if (Rounded < static_cast<int64>(MinVal) || Rounded > static_cast<int64>(MaxVal))
		{
			OutResult.AddError(TEXT("OutOfRange"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXAbilityConfig", "IntRange", "Field '{0}' value out of range"), FText::FromString(Field)));
			return false;
		}
		OutVal = static_cast<int32>(Rounded);
		return true;
	}

	bool ReadBool(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, bool& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		bool bVal = false;
		if (!DataObj->TryGetBoolField(Field, bVal))
		{
			OutResult.AddError(TEXT("InvalidBoolean"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXAbilityConfig", "InvalidBool", "Field '{0}' must be a boolean"), FText::FromString(Field)));
			return false;
		}
		OutVal = bVal;
		return true;
	}
}

FPGXJsonValue UPGXAbilityConfig::ToJson() const
{
	FPGXJsonValue Out;
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXAbilityRuntime"));
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetNumberField(TEXT("CooldownPollIntervalSeconds"), static_cast<double>(CooldownPollIntervalSeconds));
	DataObj->SetNumberField(TEXT("GlobalCooldownFloorSeconds"), static_cast<double>(GlobalCooldownFloorSeconds));
	DataObj->SetNumberField(TEXT("DefaultAttributeClampMin"), static_cast<double>(DefaultAttributeClampMin));
	DataObj->SetNumberField(TEXT("DefaultAttributeClampMax"), static_cast<double>(DefaultAttributeClampMax));
	DataObj->SetNumberField(TEXT("AttributeChangeSignificanceThreshold"), static_cast<double>(AttributeChangeSignificanceThreshold));
	DataObj->SetNumberField(TEXT("DefaultMaxEffectStacks"), static_cast<double>(DefaultMaxEffectStacks));
	DataObj->SetNumberField(TEXT("InspectorEffectHistoryLimit"), static_cast<double>(InspectorEffectHistoryLimit));
	DataObj->SetBoolField(TEXT("bEnableVerboseAbilityLogging"), bEnableVerboseAbilityLogging);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXAbilityConfig::FromJson(const FPGXJsonValue& Json)
{
	FPGXValidationResult Validation = PGXCoreObservability::ValidateJsonEnvelope(Json);
	if (!Validation.bValid)
	{
		return Validation;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("InvalidJson"), TEXT(""),
			NSLOCTEXT("PGXAbilityConfig", "InvalidJson", "Failed to parse JSON payload"));
	}

	const TSharedPtr<FJsonObject>* SchemaPtr = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaPtr) || !SchemaPtr || !(*SchemaPtr).IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingSchemaEnvelope"), TEXT("schema"),
			NSLOCTEXT("PGXAbilityConfig", "MissingSchema", "Missing 'schema' object"));
	}

	FString SchemaType;
	FString SchemaVer;
	(*SchemaPtr)->TryGetStringField(TEXT("type"), SchemaType);
	(*SchemaPtr)->TryGetStringField(TEXT("version"), SchemaVer);
	if (SchemaType != GetClass()->GetName())
	{
		Validation.AddError(TEXT("SchemaMismatch"), TEXT("schema.type"),
			FText::Format(NSLOCTEXT("PGXAbilityConfig", "SchemaMismatch", "Expected schema.type '{0}', got '{1}'"),
				FText::FromString(GetClass()->GetName()), FText::FromString(SchemaType)));
	}
	if (SchemaVer != GetSchemaVersion().ToString())
	{
		Validation.AddError(TEXT("SchemaVersionMismatch"), TEXT("schema.version"),
			FText::Format(NSLOCTEXT("PGXAbilityConfig", "VersionMismatch", "Expected schema.version '{0}', got '{1}'"),
				FText::FromName(GetSchemaVersion()), FText::FromString(SchemaVer)));
	}

	const TSharedPtr<FJsonObject>* DataPtr = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataPtr) || !DataPtr || !(*DataPtr).IsValid())
	{
		Validation.AddError(TEXT("MissingDataEnvelope"), TEXT("data"),
			NSLOCTEXT("PGXAbilityConfig", "MissingData", "Missing 'data' object"));
		return Validation;
	}

	if (!Validation.bValid)
	{
		return Validation;
	}

	const TSharedPtr<FJsonObject>& DataObj = *DataPtr;
	float NewPoll = CooldownPollIntervalSeconds;
	float NewFloor = GlobalCooldownFloorSeconds;
	float NewClampMin = DefaultAttributeClampMin;
	float NewClampMax = DefaultAttributeClampMax;
	float NewThreshold = AttributeChangeSignificanceThreshold;
	int32 NewMaxStacks = DefaultMaxEffectStacks;
	int32 NewHistoryLimit = InspectorEffectHistoryLimit;
	bool bNewVerbose = bEnableVerboseAbilityLogging;

	constexpr double HugeLimit = 1e9;
	PGXAbilityConfigJson::ReadFiniteFloat(DataObj, TEXT("CooldownPollIntervalSeconds"), 0.0, 3600.0, NewPoll, Validation);
	PGXAbilityConfigJson::ReadFiniteFloat(DataObj, TEXT("GlobalCooldownFloorSeconds"), 0.0, 86400.0, NewFloor, Validation);
	PGXAbilityConfigJson::ReadFiniteFloat(DataObj, TEXT("DefaultAttributeClampMin"), -HugeLimit, HugeLimit, NewClampMin, Validation);
	PGXAbilityConfigJson::ReadFiniteFloat(DataObj, TEXT("DefaultAttributeClampMax"), -HugeLimit, HugeLimit, NewClampMax, Validation);
	PGXAbilityConfigJson::ReadFiniteFloat(DataObj, TEXT("AttributeChangeSignificanceThreshold"), 0.0, HugeLimit, NewThreshold, Validation);
	PGXAbilityConfigJson::ReadIntRange(DataObj, TEXT("DefaultMaxEffectStacks"), 0, 10000, NewMaxStacks, Validation);
	PGXAbilityConfigJson::ReadIntRange(DataObj, TEXT("InspectorEffectHistoryLimit"), 1, 1024, NewHistoryLimit, Validation);
	PGXAbilityConfigJson::ReadBool(DataObj, TEXT("bEnableVerboseAbilityLogging"), bNewVerbose, Validation);

	if (Validation.bValid && NewClampMin > NewClampMax)
	{
		Validation.AddError(TEXT("InvalidClampRange"), TEXT("data.DefaultAttributeClampMin"),
			NSLOCTEXT("PGXAbilityConfig", "BadClamp", "DefaultAttributeClampMin cannot exceed DefaultAttributeClampMax"));
	}

	if (Validation.bValid)
	{
		CooldownPollIntervalSeconds = NewPoll;
		GlobalCooldownFloorSeconds = NewFloor;
		DefaultAttributeClampMin = NewClampMin;
		DefaultAttributeClampMax = NewClampMax;
		AttributeChangeSignificanceThreshold = NewThreshold;
		DefaultMaxEffectStacks = NewMaxStacks;
		InspectorEffectHistoryLimit = NewHistoryLimit;
		bEnableVerboseAbilityLogging = bNewVerbose;
	}

	return Validation;
}

FName UPGXAbilityConfig::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXAbilityConfig::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

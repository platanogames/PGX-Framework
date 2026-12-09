// Copyright PGX Framework. All Rights Reserved.

#include "PGXTradeConfig.h"

#include "Dom/JsonObject.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#if WITH_EDITOR
#include "UObject/UnrealType.h"
#endif

const FName UPGXTradeConfig::SchemaVersion(TEXT("1.0"));

bool UPGXTradeConfig::IsPolicyValid() const
{
	return FMath::IsFinite(FairTradeTolerance) && FairTradeTolerance >= 0.0f
		&& FMath::IsFinite(DefaultOfferExpirationSeconds) && DefaultOfferExpirationSeconds >= 0.0f
		&& FMath::IsFinite(MinReputation) && FMath::IsFinite(MaxReputation)
		&& MinReputation >= -100.0f && MaxReputation <= 100.0f
		&& MinReputation <= MaxReputation
		&& FMath::IsFinite(DefaultInformationFreshness)
		&& DefaultInformationFreshness >= 0.0f && DefaultInformationFreshness <= 1.0f;
}

#if WITH_EDITOR
void UPGXTradeConfig::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	FairTradeTolerance = FMath::IsFinite(FairTradeTolerance) ? FMath::Max(FairTradeTolerance, 0.0f) : 0.25f;
	DefaultOfferExpirationSeconds = FMath::IsFinite(DefaultOfferExpirationSeconds) ? FMath::Max(DefaultOfferExpirationSeconds, 0.0f) : 300.0f;
	MinReputation = FMath::IsFinite(MinReputation) ? FMath::Clamp(MinReputation, -100.0f, 100.0f) : -100.0f;
	MaxReputation = FMath::IsFinite(MaxReputation) ? FMath::Clamp(MaxReputation, -100.0f, 100.0f) : 100.0f;
	if (MinReputation > MaxReputation)
	{
		MaxReputation = MinReputation;
	}
	DefaultInformationFreshness = FMath::IsFinite(DefaultInformationFreshness) ? FMath::Clamp(DefaultInformationFreshness, 0.0f, 1.0f) : 1.0f;
}
#endif

FPGXJsonValue UPGXTradeConfig::ToJson() const
{
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXTradeRuntime"));
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetNumberField(TEXT("FairTradeTolerance"), FMath::IsFinite(FairTradeTolerance) ? FairTradeTolerance : 0.25f);
	DataObj->SetNumberField(TEXT("DefaultOfferExpirationSeconds"), FMath::IsFinite(DefaultOfferExpirationSeconds) ? DefaultOfferExpirationSeconds : 300.0f);
	DataObj->SetNumberField(TEXT("MinReputation"), FMath::IsFinite(MinReputation) ? MinReputation : -100.0f);
	DataObj->SetNumberField(TEXT("MaxReputation"), FMath::IsFinite(MaxReputation) ? MaxReputation : 100.0f);
	DataObj->SetNumberField(TEXT("DefaultInformationFreshness"), FMath::IsFinite(DefaultInformationFreshness) ? DefaultInformationFreshness : 1.0f);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	FPGXJsonValue Out;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXTradeConfig::FromJson(const FPGXJsonValue& Json)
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
		return FPGXValidationResult::MakeFailure(
			TEXT("MalformedJson"),
			TEXT("JsonString"),
			NSLOCTEXT("PGXTrade", "MalformedJson", "PGXTradeConfig FromJson received malformed JSON."));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchema"),
			TEXT("schema"),
			NSLOCTEXT("PGXTrade", "MissingSchema", "Missing schema object in JSON payload."));
	}

	FString ParsedType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	if (!ParsedType.IsEmpty() && ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("SchemaTypeMismatch"),
			TEXT("schema.type"),
			FText::Format(NSLOCTEXT("PGXTrade", "SchemaTypeMismatch", "Schema type mismatch: expected {0}"), FText::FromString(GetClass()->GetName())));
	}

	FString ParsedVersion;
	if ((*SchemaObj)->TryGetStringField(TEXT("version"), ParsedVersion) && !ParsedVersion.IsEmpty() && ParsedVersion != SchemaVersion.ToString())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("SchemaVersionMismatch"),
			TEXT("schema.version"),
			FText::Format(NSLOCTEXT("PGXTrade", "SchemaVersionMismatch", "Unsupported schema version '{0}'"), FText::FromString(ParsedVersion)));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (RootObj->TryGetObjectField(TEXT("data"), DataObj) && DataObj && DataObj->IsValid())
	{
		float NextTolerance = FairTradeTolerance;
		float NextExpiration = DefaultOfferExpirationSeconds;
		float NextMinRep = MinReputation;
		float NextMaxRep = MaxReputation;
		float NextFreshness = DefaultInformationFreshness;

		double NumVal = 0.0;
		if ((*DataObj)->TryGetNumberField(TEXT("FairTradeTolerance"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidTolerance"), TEXT("FairTradeTolerance"), NSLOCTEXT("PGXTrade", "InvalidTolerance", "FairTradeTolerance must be finite >= 0."));
			}
			NextTolerance = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("DefaultOfferExpirationSeconds"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidExpiration"), TEXT("DefaultOfferExpirationSeconds"), NSLOCTEXT("PGXTrade", "InvalidExpiration", "DefaultOfferExpirationSeconds must be finite >= 0."));
			}
			NextExpiration = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("MinReputation"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < -100.0 || NumVal > 100.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidMinReputation"), TEXT("MinReputation"), NSLOCTEXT("PGXTrade", "InvalidMinRep", "MinReputation must be in [-100, 100]."));
			}
			NextMinRep = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("MaxReputation"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < -100.0 || NumVal > 100.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidMaxReputation"), TEXT("MaxReputation"), NSLOCTEXT("PGXTrade", "InvalidMaxRep", "MaxReputation must be in [-100, 100]."));
			}
			NextMaxRep = static_cast<float>(NumVal);
		}
		if ((*DataObj)->TryGetNumberField(TEXT("DefaultInformationFreshness"), NumVal))
		{
			if (!FMath::IsFinite(NumVal) || NumVal < 0.0 || NumVal > 1.0)
			{
				return FPGXValidationResult::MakeFailure(TEXT("InvalidFreshness"), TEXT("DefaultInformationFreshness"), NSLOCTEXT("PGXTrade", "InvalidFreshness", "DefaultInformationFreshness must be in [0, 1]."));
			}
			NextFreshness = static_cast<float>(NumVal);
		}

		if (NextMinRep > NextMaxRep)
		{
			return FPGXValidationResult::MakeFailure(TEXT("InvalidReputationRange"), TEXT("MinReputation"), NSLOCTEXT("PGXTrade", "InvalidRepRange", "MinReputation cannot exceed MaxReputation."));
		}

		FairTradeTolerance = NextTolerance;
		DefaultOfferExpirationSeconds = NextExpiration;
		MinReputation = NextMinRep;
		MaxReputation = NextMaxRep;
		DefaultInformationFreshness = NextFreshness;
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXTradeConfig::GetSchemaVersion() const
{
	return SchemaVersion;
}

FPGXSchemaDescriptor UPGXTradeConfig::GetSchemaDescriptor() const
{
	FPGXSchemaDescriptor Descriptor;
	Descriptor.TypeName = GetClass()->GetFName();
	Descriptor.SchemaVersion = GetSchemaVersion();
	Descriptor.OwningPlugin = FName(TEXT("PGXTradeRuntime"));

	auto AddFloatField = [&Descriptor](const TCHAR* FieldName, const TCHAR* ConstraintText)
	{
		FPGXSchemaField Field;
		Field.FieldName = FName(FieldName);
		Field.FieldType = FName(TEXT("float"));
		Field.bRequired = false;
		Field.Constraints = FText::FromString(ConstraintText);
		Descriptor.Fields.Add(Field);
	};

	AddFloatField(TEXT("FairTradeTolerance"), TEXT("ClampMin=0.0"));
	AddFloatField(TEXT("DefaultOfferExpirationSeconds"), TEXT("ClampMin=0.0"));
	AddFloatField(TEXT("MinReputation"), TEXT("ClampMin=-100.0 ClampMax=100.0 MinReputation<=MaxReputation"));
	AddFloatField(TEXT("MaxReputation"), TEXT("ClampMin=-100.0 ClampMax=100.0 MinReputation<=MaxReputation"));
	AddFloatField(TEXT("DefaultInformationFreshness"), TEXT("ClampMin=0.0 ClampMax=1.0"));

	return Descriptor;
}

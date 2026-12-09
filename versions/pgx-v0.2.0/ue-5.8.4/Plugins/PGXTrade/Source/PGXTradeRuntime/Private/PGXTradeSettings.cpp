// Copyright PGX Framework. All Rights Reserved.

#include "PGXTradeSettings.h"

#include "Dom/JsonObject.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

UPGXTradeSettings::UPGXTradeSettings()
{
	CategoryName = TEXT("PGX");
	SectionName = TEXT("Trade");
}

FPGXJsonValue UPGXTradeSettings::ToJson() const
{
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXTradeRuntime"));
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("ActiveConfig"), ActiveConfig.ToSoftObjectPath().ToString());
	DataObj->SetBoolField(TEXT("bVerboseLogging"), bVerboseLogging);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	FPGXJsonValue Out;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXTradeSettings::FromJson(const FPGXJsonValue& Json)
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
		return FPGXValidationResult::MakeFailure(TEXT("MalformedJson"), TEXT("JsonString"), NSLOCTEXT("PGXTrade", "SettingsMalformedJson", "Malformed JSON payload"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingSchema"), TEXT("schema"), NSLOCTEXT("PGXTrade", "SettingsMissingSchema", "Missing schema object"));
	}

	FString ParsedType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	if (!ParsedType.IsEmpty() && ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaTypeMismatch"), TEXT("schema.type"), NSLOCTEXT("PGXTrade", "SettingsTypeMismatch", "Schema type mismatch"));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (RootObj->TryGetObjectField(TEXT("data"), DataObj) && DataObj && DataObj->IsValid())
	{
		bool bParsedVerbose = bVerboseLogging;
		if ((*DataObj)->TryGetBoolField(TEXT("bVerboseLogging"), bParsedVerbose))
		{
			bVerboseLogging = bParsedVerbose;
		}
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXTradeSettings::GetSchemaVersion() const
{
	return FName(TEXT("1.0"));
}

FPGXSchemaDescriptor UPGXTradeSettings::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

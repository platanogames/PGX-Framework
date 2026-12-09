// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXInputContext.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/PackageName.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace PGXInputContextJson
{
	FString ActivationModeToString(EPGXInputContextActivationMode Mode)
	{
		return Mode == EPGXInputContextActivationMode::Exclusive ? TEXT("Exclusive") : TEXT("Additive");
	}

	bool TryParseActivationMode(const FString& InStr, EPGXInputContextActivationMode& OutMode)
	{
		if (InStr.Equals(TEXT("Additive"), ESearchCase::IgnoreCase))
		{
			OutMode = EPGXInputContextActivationMode::Additive;
			return true;
		}
		if (InStr.Equals(TEXT("Exclusive"), ESearchCase::IgnoreCase))
		{
			OutMode = EPGXInputContextActivationMode::Exclusive;
			return true;
		}
		return false;
	}
}

FPGXJsonValue UPGXInputContext::ToJson() const
{
	FPGXJsonValue Out;
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXInputRuntime"));
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("ContextTag"), ContextTag.IsValid() ? ContextTag.ToString() : FString());
	const FSoftObjectPath MappingPath = MappingContext.ToSoftObjectPath();
	DataObj->SetStringField(TEXT("MappingContext"), MappingPath.IsNull() ? FString() : MappingPath.ToString());
	DataObj->SetStringField(TEXT("ContextName"), ContextName.IsNone() ? FString() : ContextName.ToString());
	DataObj->SetNumberField(TEXT("Priority"), static_cast<double>(Priority));
	DataObj->SetStringField(TEXT("ActivationMode"), PGXInputContextJson::ActivationModeToString(ActivationMode));
	DataObj->SetBoolField(TEXT("bActivateOnStart"), bActivateOnStart);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXInputContext::FromJson(const FPGXJsonValue& Json)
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
		return FPGXValidationResult::MakeFailure(
			TEXT("InvalidJson"),
			TEXT(""),
			NSLOCTEXT("PGXInputContext", "InvalidJson", "Failed to parse JSON payload"));
	}

	const TSharedPtr<FJsonObject>* SchemaObjPtr = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObjPtr) || !SchemaObjPtr || !(*SchemaObjPtr).IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchemaEnvelope"),
			TEXT("schema"),
			NSLOCTEXT("PGXInputContext", "MissingSchema", "Missing 'schema' object"));
	}

	FString SchemaType;
	FString SchemaVer;
	(*SchemaObjPtr)->TryGetStringField(TEXT("type"), SchemaType);
	(*SchemaObjPtr)->TryGetStringField(TEXT("version"), SchemaVer);

	if (SchemaType != GetClass()->GetName())
	{
		Validation.AddError(
			TEXT("SchemaMismatch"),
			TEXT("schema.type"),
			FText::Format(NSLOCTEXT("PGXInputContext", "SchemaMismatch", "Expected schema.type '{0}', got '{1}'"),
				FText::FromString(GetClass()->GetName()), FText::FromString(SchemaType)));
	}
	if (SchemaVer != GetSchemaVersion().ToString())
	{
		Validation.AddError(
			TEXT("SchemaVersionMismatch"),
			TEXT("schema.version"),
			FText::Format(NSLOCTEXT("PGXInputContext", "SchemaVersionMismatch", "Expected schema.version '{0}', got '{1}'"),
				FText::FromName(GetSchemaVersion()), FText::FromString(SchemaVer)));
	}

	const TSharedPtr<FJsonObject>* DataObjPtr = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataObjPtr) || !DataObjPtr || !(*DataObjPtr).IsValid())
	{
		Validation.AddError(
			TEXT("MissingDataEnvelope"),
			TEXT("data"),
			NSLOCTEXT("PGXInputContext", "MissingData", "Missing 'data' object"));
		return Validation;
	}

	if (!Validation.bValid)
	{
		return Validation;
	}

	const TSharedPtr<FJsonObject>& DataObj = *DataObjPtr;
	FGameplayTag NewContextTag = ContextTag;
	TSoftObjectPtr<UInputMappingContext> NewMappingContext = MappingContext;
	FName NewContextName = ContextName;
	int32 NewPriority = Priority;
	EPGXInputContextActivationMode NewActivationMode = ActivationMode;
	bool bNewActivateOnStart = bActivateOnStart;

	if (DataObj->HasField(TEXT("ContextTag")))
	{
		FString TagStr;
		if (!DataObj->TryGetStringField(TEXT("ContextTag"), TagStr))
		{
			Validation.AddError(TEXT("InvalidString"), TEXT("data.ContextTag"),
				NSLOCTEXT("PGXInputContext", "InvalidContextTag", "ContextTag must be a string"));
		}
		else if (TagStr.IsEmpty())
		{
			NewContextTag = FGameplayTag();
		}
		else
		{
			const FGameplayTag Resolved = FGameplayTag::RequestGameplayTag(FName(*TagStr), false);
			if (!Resolved.IsValid())
			{
				Validation.AddError(TEXT("InvalidGameplayTag"), TEXT("data.ContextTag"),
					FText::Format(NSLOCTEXT("PGXInputContext", "UnknownTag", "Unknown or invalid GameplayTag '{0}'"), FText::FromString(TagStr)));
			}
			else
			{
				NewContextTag = Resolved;
			}
		}
	}

	if (DataObj->HasField(TEXT("MappingContext")))
	{
		FString PathStr;
		if (!DataObj->TryGetStringField(TEXT("MappingContext"), PathStr))
		{
			Validation.AddError(TEXT("InvalidString"), TEXT("data.MappingContext"),
				NSLOCTEXT("PGXInputContext", "InvalidMappingPath", "MappingContext must be a string"));
		}
		else if (PathStr.IsEmpty())
		{
			NewMappingContext = TSoftObjectPtr<UInputMappingContext>();
		}
		else if (!FPackageName::IsValidObjectPath(PathStr))
		{
			Validation.AddError(TEXT("InvalidObjectPath"), TEXT("data.MappingContext"),
				FText::Format(NSLOCTEXT("PGXInputContext", "BadPath", "Invalid soft object path '{0}'"), FText::FromString(PathStr)));
		}
		else
		{
			NewMappingContext = TSoftObjectPtr<UInputMappingContext>(FSoftObjectPath(PathStr));
		}
	}

	if (DataObj->HasField(TEXT("ContextName")))
	{
		FString NameStr;
		if (!DataObj->TryGetStringField(TEXT("ContextName"), NameStr))
		{
			Validation.AddError(TEXT("InvalidString"), TEXT("data.ContextName"),
				NSLOCTEXT("PGXInputContext", "InvalidContextName", "ContextName must be a string"));
		}
		else
		{
			NewContextName = NameStr.IsEmpty() ? NAME_None : FName(*NameStr);
		}
	}

	if (DataObj->HasField(TEXT("Priority")))
	{
		double PriorityRaw = 0.0;
		if (!DataObj->TryGetNumberField(TEXT("Priority"), PriorityRaw) || !FMath::IsFinite(PriorityRaw) || !FMath::IsNearlyEqual(PriorityRaw, FMath::RoundToDouble(PriorityRaw)))
		{
			Validation.AddError(TEXT("InvalidInteger"), TEXT("data.Priority"),
				NSLOCTEXT("PGXInputContext", "InvalidPriority", "Priority must be an integer"));
		}
		else
		{
			NewPriority = static_cast<int32>(FMath::RoundToInt64(PriorityRaw));
		}
	}

	if (DataObj->HasField(TEXT("ActivationMode")))
	{
		FString ModeStr;
		if (!DataObj->TryGetStringField(TEXT("ActivationMode"), ModeStr) || !PGXInputContextJson::TryParseActivationMode(ModeStr, NewActivationMode))
		{
			Validation.AddError(TEXT("InvalidEnum"), TEXT("data.ActivationMode"),
				NSLOCTEXT("PGXInputContext", "InvalidMode", "ActivationMode must be 'Additive' or 'Exclusive'"));
		}
	}

	if (DataObj->HasField(TEXT("bActivateOnStart")))
	{
		bool bActivate = false;
		if (!DataObj->TryGetBoolField(TEXT("bActivateOnStart"), bActivate))
		{
			Validation.AddError(TEXT("InvalidBoolean"), TEXT("data.bActivateOnStart"),
				NSLOCTEXT("PGXInputContext", "InvalidActivateOnStart", "bActivateOnStart must be a boolean"));
		}
		else
		{
			bNewActivateOnStart = bActivate;
		}
	}

	if (Validation.bValid)
	{
		ContextTag = NewContextTag;
		MappingContext = NewMappingContext;
		ContextName = NewContextName;
		Priority = NewPriority;
		ActivationMode = NewActivationMode;
		bActivateOnStart = bNewActivateOnStart;
	}

	return Validation;
}

FName UPGXInputContext::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXInputContext::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}


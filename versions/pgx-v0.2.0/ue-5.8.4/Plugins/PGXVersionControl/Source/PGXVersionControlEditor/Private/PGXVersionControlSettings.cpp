// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXVersionControlSettings.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Class.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "PGXVersionControlSettings"

UPGXVersionControlSettings::UPGXVersionControlSettings()
{
}

FText UPGXVersionControlSettings::GetSectionText() const
{
	return LOCTEXT("SectionText", "Version Control");
}

FText UPGXVersionControlSettings::GetSectionDescription() const
{
	return LOCTEXT("SectionDesc",
		"PGX Version Control overlay settings: auto-tagging, commit templates, and pre-commit validation rules.");
}

// ============================================================================
// The plugin has one observable settings class, so its JSON conversion remains
// local instead of introducing a separate helper namespace.
// ============================================================================

namespace
{
	FName GetVersionControlOwningPlugin()
	{
		return TEXT("PGXVersionControlEditor");
	}
}

FPGXJsonValue UPGXVersionControlSettings::ToJson() const
{
	FPGXJsonValue Out;
	const UClass* Class = GetClass();
	if (!Class)
	{
		return Out;
	}

	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), Class->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), GetVersionControlOwningPlugin().ToString());

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetBoolField(TEXT("bEnableAutoTagging"), bEnableAutoTagging);
	DataObj->SetStringField(TEXT("CommitMessageTemplate"), CommitMessageTemplate);
	DataObj->SetBoolField(TEXT("bEnablePreSubmitValidation"), bEnablePreSubmitValidation);
	DataObj->SetBoolField(TEXT("bValidateBuildCsDeps"), bValidateBuildCsDeps);
	DataObj->SetBoolField(TEXT("bValidateDelegateSymmetry"), bValidateDelegateSymmetry);
	DataObj->SetBoolField(TEXT("bValidateLogCategories"), bValidateLogCategories);
	DataObj->SetBoolField(TEXT("bValidateNamingConventions"), bValidateNamingConventions);
	DataObj->SetBoolField(TEXT("bValidateUPropertyAnnotation"), bValidateUPropertyAnnotation);

	const UEnum* ModeEnum = StaticEnum<EPGXValidationMode>();
	const FString ModeStr = ModeEnum
		? ModeEnum->GetNameStringByValue(static_cast<int64>(ValidationMode))
		: TEXT("WarningOnly");
	DataObj->SetStringField(TEXT("ValidationMode"), ModeStr);

	TSharedRef<FJsonObject> MappingsObj = MakeShared<FJsonObject>();
	for (const TPair<FString, FString>& Pair : AdditionalSystemTagMappings)
	{
		MappingsObj->SetStringField(Pair.Key, Pair.Value);
	}
	DataObj->SetObjectField(TEXT("AdditionalSystemTagMappings"), MappingsObj);

	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out.JsonString);
	if (!FJsonSerializer::Serialize(RootObj, Writer))
	{
		Out.JsonString.Empty();
	}
	return Out;
}

FPGXValidationResult UPGXVersionControlSettings::FromJson(const FPGXJsonValue& Json)
{
	if (Json.IsEmpty())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("EmptyPayload"),
			TEXT(""),
			LOCTEXT("EmptyPayload", "FromJson called with empty FPGXJsonValue payload"));
	}

	const UClass* Class = GetClass();
	if (!Class)
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingClass"),
			TEXT(""),
			LOCTEXT("MissingClass", "Settings UClass is null"));
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MalformedJson"),
			TEXT(""),
			LOCTEXT("MalformedJson", "Settings payload is not a valid JSON object"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchema"),
			TEXT("schema"),
			LOCTEXT("MissingSchema", "Settings JSON payload is missing 'schema' object"));
	}

	FString PayloadType;
	if (!(*SchemaObj)->TryGetStringField(TEXT("type"), PayloadType) || PayloadType != Class->GetName())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("SchemaMismatch"),
			TEXT("schema.type"),
			LOCTEXT("SchemaMismatch", "Settings JSON payload schema.type does not match UPGXVersionControlSettings"));
	}

	FString PayloadVersion;
	if (!(*SchemaObj)->TryGetStringField(TEXT("version"), PayloadVersion) || PayloadVersion != GetSchemaVersion().ToString())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("VersionMismatch"),
			TEXT("schema.version"),
			LOCTEXT("VersionMismatch", "Settings JSON payload schema.version does not match expected version"));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataObj) || !DataObj || !DataObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingData"),
			TEXT("data"),
			LOCTEXT("MissingData", "Settings JSON payload is missing 'data' object"));
	}

	// Validate into temporary copies so partial failures never mutate live settings
	bool NewEnableAutoTagging = bEnableAutoTagging;
	FString NewCommitMessageTemplate = CommitMessageTemplate;
	bool NewEnablePreSubmitValidation = bEnablePreSubmitValidation;
	bool NewValidateBuildCsDeps = bValidateBuildCsDeps;
	bool NewValidateDelegateSymmetry = bValidateDelegateSymmetry;
	bool NewValidateLogCategories = bValidateLogCategories;
	bool NewValidateNamingConventions = bValidateNamingConventions;
	bool NewValidateUPropertyAnnotation = bValidateUPropertyAnnotation;
	EPGXValidationMode NewValidationMode = ValidationMode;
	TMap<FString, FString> NewMappings = AdditionalSystemTagMappings;

	const TSharedRef<FJsonObject> DataRef = DataObj->ToSharedRef();
	auto ReadOptionalBool = [&DataRef](const TCHAR* FieldName, bool& TargetVal, FPGXValidationResult& OutErr) -> bool
	{
		if (DataRef->HasField(FieldName))
		{
			const TSharedPtr<FJsonValue> FieldVal = DataRef->TryGetField(FieldName);
			if (!FieldVal.IsValid() || FieldVal->Type != EJson::Boolean || !FieldVal->TryGetBool(TargetVal))
			{
				OutErr = FPGXValidationResult::MakeFailure(
					TEXT("InvalidFieldType"),
					FieldName,
					FText::Format(LOCTEXT("ExpectedBool", "Expected boolean for field '{0}'"), FText::FromString(FieldName)));
				return false;
			}
		}
		return true;
	};

	FPGXValidationResult Err;
	if (!ReadOptionalBool(TEXT("bEnableAutoTagging"), NewEnableAutoTagging, Err)
		|| !ReadOptionalBool(TEXT("bEnablePreSubmitValidation"), NewEnablePreSubmitValidation, Err)
		|| !ReadOptionalBool(TEXT("bValidateBuildCsDeps"), NewValidateBuildCsDeps, Err)
		|| !ReadOptionalBool(TEXT("bValidateDelegateSymmetry"), NewValidateDelegateSymmetry, Err)
		|| !ReadOptionalBool(TEXT("bValidateLogCategories"), NewValidateLogCategories, Err)
		|| !ReadOptionalBool(TEXT("bValidateNamingConventions"), NewValidateNamingConventions, Err)
		|| !ReadOptionalBool(TEXT("bValidateUPropertyAnnotation"), NewValidateUPropertyAnnotation, Err))
	{
		return Err;
	}

	if (DataRef->HasField(TEXT("CommitMessageTemplate")))
	{
		if (!DataRef->TryGetStringField(TEXT("CommitMessageTemplate"), NewCommitMessageTemplate))
		{
			return FPGXValidationResult::MakeFailure(
				TEXT("InvalidFieldType"),
				TEXT("CommitMessageTemplate"),
				LOCTEXT("ExpectedTemplateStr", "Expected string for field 'CommitMessageTemplate'"));
		}
	}

	if (DataRef->HasField(TEXT("ValidationMode")))
	{
		FString ModeStr;
		if (!DataRef->TryGetStringField(TEXT("ValidationMode"), ModeStr))
		{
			return FPGXValidationResult::MakeFailure(
				TEXT("InvalidFieldType"),
				TEXT("ValidationMode"),
				LOCTEXT("ExpectedModeStr", "Expected string enum name for field 'ValidationMode'"));
		}

		const UEnum* ModeEnum = StaticEnum<EPGXValidationMode>();
		const int64 EnumVal = ModeEnum ? ModeEnum->GetValueByNameString(ModeStr) : INDEX_NONE;
		if (EnumVal == INDEX_NONE)
		{
			return FPGXValidationResult::MakeFailure(
				TEXT("InvalidEnumValue"),
				TEXT("ValidationMode"),
				LOCTEXT("InvalidModeEnum", "Unrecognized enum value for 'ValidationMode'"));
		}
		NewValidationMode = static_cast<EPGXValidationMode>(EnumVal);
	}

	if (DataRef->HasField(TEXT("AdditionalSystemTagMappings")))
	{
		const TSharedPtr<FJsonObject>* MappingsObj = nullptr;
		if (!DataRef->TryGetObjectField(TEXT("AdditionalSystemTagMappings"), MappingsObj) || !MappingsObj || !MappingsObj->IsValid())
		{
			return FPGXValidationResult::MakeFailure(
				TEXT("InvalidFieldType"),
				TEXT("AdditionalSystemTagMappings"),
				LOCTEXT("ExpectedMappingsObj", "Expected JSON object for 'AdditionalSystemTagMappings'"));
		}

		NewMappings.Empty();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*MappingsObj)->Values)
		{
			FString TagStr;
			if (!Pair.Value.IsValid() || !Pair.Value->TryGetString(TagStr))
			{
				return FPGXValidationResult::MakeFailure(
					TEXT("InvalidFieldType"),
					TEXT("AdditionalSystemTagMappings"),
					LOCTEXT("ExpectedMappingValueStr", "Expected string tag values inside 'AdditionalSystemTagMappings'"));
			}
			NewMappings.Add(Pair.Key, TagStr);
		}
	}

	bEnableAutoTagging = NewEnableAutoTagging;
	CommitMessageTemplate = MoveTemp(NewCommitMessageTemplate);
	bEnablePreSubmitValidation = NewEnablePreSubmitValidation;
	bValidateBuildCsDeps = NewValidateBuildCsDeps;
	bValidateDelegateSymmetry = NewValidateDelegateSymmetry;
	bValidateLogCategories = NewValidateLogCategories;
	bValidateNamingConventions = NewValidateNamingConventions;
	bValidateUPropertyAnnotation = NewValidateUPropertyAnnotation;
	ValidationMode = NewValidationMode;
	AdditionalSystemTagMappings = MoveTemp(NewMappings);

	return FPGXValidationResult::MakeValid();
}

FName UPGXVersionControlSettings::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXVersionControlSettings::GetSchemaDescriptor() const
{
	FPGXSchemaDescriptor Descriptor;
	const UClass* Class = GetClass();
	if (!Class)
	{
		return Descriptor;
	}

	Descriptor.TypeName = Class->GetFName();
	Descriptor.SchemaVersion = GetSchemaVersion();
	Descriptor.OwningPlugin = GetVersionControlOwningPlugin();

	for (TFieldIterator<FProperty> PropertyIt(Class); PropertyIt; ++PropertyIt)
	{
		FProperty* Property = *PropertyIt;
		if (!Property || Property->GetOwnerClass() != Class)
		{
			continue;
		}

		FPGXSchemaField Field;
		Field.FieldName = Property->GetFName();
		Field.FieldType = FName(*Property->GetCPPType());
		Field.bRequired = !Property->HasAnyPropertyFlags(CPF_Transient);

		FString ConstraintBuffer;
#if WITH_METADATA
		if (Property->HasMetaData(TEXT("ClampMin")))
		{
			ConstraintBuffer += FString::Printf(TEXT("ClampMin=%s "), *Property->GetMetaData(TEXT("ClampMin")));
		}
		if (Property->HasMetaData(TEXT("ClampMax")))
		{
			ConstraintBuffer += FString::Printf(TEXT("ClampMax=%s "), *Property->GetMetaData(TEXT("ClampMax")));
		}
		if (Property->HasMetaData(TEXT("Categories")))
		{
			ConstraintBuffer += FString::Printf(TEXT("Categories=%s "), *Property->GetMetaData(TEXT("Categories")));
		}
#endif

		Field.Constraints = FText::FromString(ConstraintBuffer);
		Descriptor.Fields.Add(Field);
	}

	return Descriptor;
}

#undef LOCTEXT_NAMESPACE

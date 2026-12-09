// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXInputConfig.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/PackageName.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace PGXInputConfigJson
{
	FString SoftPathToString(const FSoftObjectPath& Path)
	{
		return Path.IsNull() ? FString() : Path.ToString();
	}

	bool ParseOptionalSoftPath(const FString& InStr, const FString& FieldPath, FSoftObjectPath& OutPath, FPGXValidationResult& OutResult)
	{
		if (InStr.IsEmpty())
		{
			OutPath.Reset();
			return true;
		}
		if (!FPackageName::IsValidObjectPath(InStr))
		{
			OutResult.AddError(
				TEXT("InvalidObjectPath"),
				FieldPath,
				FText::Format(NSLOCTEXT("PGXInputConfig", "InvalidObjectPath", "Invalid soft object path '{0}'"), FText::FromString(InStr)));
			return false;
		}
		OutPath = FSoftObjectPath(InStr);
		return true;
	}

	bool ParseOptionalTag(const FString& InStr, const FString& FieldPath, FGameplayTag& OutTag, FPGXValidationResult& OutResult)
	{
		if (InStr.IsEmpty())
		{
			OutTag = FGameplayTag();
			return true;
		}
		const FGameplayTag Resolved = FGameplayTag::RequestGameplayTag(FName(*InStr), false);
		if (!Resolved.IsValid())
		{
			OutResult.AddError(
				TEXT("InvalidGameplayTag"),
				FieldPath,
				FText::Format(NSLOCTEXT("PGXInputConfig", "InvalidTag", "Unknown or invalid GameplayTag '{0}'"), FText::FromString(InStr)));
			return false;
		}
		OutTag = Resolved;
		return true;
	}

	bool ReadFiniteFloatField(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* FieldName, float MinVal, float MaxVal, float& OutValue, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(FieldName))
		{
			return true;
		}
		double RawVal = 0.0;
		if (!DataObj->TryGetNumberField(FieldName, RawVal) || !FMath::IsFinite(RawVal))
		{
			OutResult.AddError(
				TEXT("InvalidNumber"),
				FString::Printf(TEXT("data.%s"), FieldName),
				FText::Format(NSLOCTEXT("PGXInputConfig", "InvalidNumber", "Field '{0}' must be a finite number"), FText::FromString(FieldName)));
			return false;
		}
		if (RawVal < static_cast<double>(MinVal) || RawVal > static_cast<double>(MaxVal))
		{
			OutResult.AddError(
				TEXT("OutOfRange"),
				FString::Printf(TEXT("data.%s"), FieldName),
				FText::Format(NSLOCTEXT("PGXInputConfig", "OutOfRangeFloat", "Field '{0}' value {1} is outside [{2}, {3}]"),
					FText::FromString(FieldName), FText::AsNumber(RawVal), FText::AsNumber(MinVal), FText::AsNumber(MaxVal)));
			return false;
		}
		OutValue = static_cast<float>(RawVal);
		return true;
	}

	bool ReadIntRangeField(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* FieldName, int32 MinVal, int32 MaxVal, int32& OutValue, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(FieldName))
		{
			return true;
		}
		double RawVal = 0.0;
		if (!DataObj->TryGetNumberField(FieldName, RawVal) || !FMath::IsFinite(RawVal) || !FMath::IsNearlyEqual(RawVal, FMath::RoundToDouble(RawVal)))
		{
			OutResult.AddError(
				TEXT("InvalidInteger"),
				FString::Printf(TEXT("data.%s"), FieldName),
				FText::Format(NSLOCTEXT("PGXInputConfig", "InvalidInt", "Field '{0}' must be an integer"), FText::FromString(FieldName)));
			return false;
		}
		const int64 IntVal = FMath::RoundToInt64(RawVal);
		if (IntVal < static_cast<int64>(MinVal) || IntVal > static_cast<int64>(MaxVal))
		{
			OutResult.AddError(
				TEXT("OutOfRange"),
				FString::Printf(TEXT("data.%s"), FieldName),
				FText::Format(NSLOCTEXT("PGXInputConfig", "OutOfRangeInt", "Field '{0}' value {1} is outside [{2}, {3}]"),
					FText::FromString(FieldName), FText::AsNumber(IntVal), FText::AsNumber(MinVal), FText::AsNumber(MaxVal)));
			return false;
		}
		OutValue = static_cast<int32>(IntVal);
		return true;
	}

	bool ReadBoolFieldChecked(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* FieldName, bool& OutValue, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(FieldName))
		{
			return true;
		}
		bool bVal = false;
		if (!DataObj->TryGetBoolField(FieldName, bVal))
		{
			OutResult.AddError(
				TEXT("InvalidBoolean"),
				FString::Printf(TEXT("data.%s"), FieldName),
				FText::Format(NSLOCTEXT("PGXInputConfig", "InvalidBool", "Field '{0}' must be a boolean"), FText::FromString(FieldName)));
			return false;
		}
		OutValue = bVal;
		return true;
	}
}

FPGXJsonValue UPGXInputConfig::ToJson() const
{
	FPGXJsonValue Out;
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXInputRuntime"));
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetNumberField(TEXT("DefaultDeadZone"), static_cast<double>(DefaultDeadZone));
	DataObj->SetBoolField(TEXT("bShowInputPrompts"), bShowInputPrompts);
	DataObj->SetNumberField(TEXT("InputBufferWindowSeconds"), static_cast<double>(InputBufferWindowSeconds));
	DataObj->SetNumberField(TEXT("InputBufferCapacity"), static_cast<double>(InputBufferCapacity));
	DataObj->SetBoolField(TEXT("bEnableGamepadSupport"), bEnableGamepadSupport);
	DataObj->SetBoolField(TEXT("bAutoSwitchInputDevice"), bAutoSwitchInputDevice);

	TArray<TSharedPtr<FJsonValue>> ContextValues;
	ContextValues.Reserve(DefaultContexts.Num());
	for (const FPGXInputContextEntry& Entry : DefaultContexts)
	{
		TSharedRef<FJsonObject> EntryObj = MakeShared<FJsonObject>();
		EntryObj->SetStringField(TEXT("ContextTag"), Entry.ContextTag.IsValid() ? Entry.ContextTag.ToString() : FString());
		EntryObj->SetStringField(TEXT("Context"), PGXInputConfigJson::SoftPathToString(Entry.Context.ToSoftObjectPath()));
		EntryObj->SetNumberField(TEXT("PriorityOverride"), static_cast<double>(Entry.PriorityOverride));
		ContextValues.Add(MakeShared<FJsonValueObject>(EntryObj));
	}
	DataObj->SetArrayField(TEXT("DefaultContexts"), ContextValues);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXInputConfig::FromJson(const FPGXJsonValue& Json)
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
			NSLOCTEXT("PGXInputConfig", "InvalidJson", "Failed to parse JSON payload"));
	}

	const TSharedPtr<FJsonObject>* SchemaObjPtr = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObjPtr) || !SchemaObjPtr || !(*SchemaObjPtr).IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchemaEnvelope"),
			TEXT("schema"),
			NSLOCTEXT("PGXInputConfig", "MissingSchema", "Missing 'schema' object"));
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
			FText::Format(NSLOCTEXT("PGXInputConfig", "SchemaMismatch", "Expected schema.type '{0}', got '{1}'"),
				FText::FromString(GetClass()->GetName()), FText::FromString(SchemaType)));
	}
	if (SchemaVer != GetSchemaVersion().ToString())
	{
		Validation.AddError(
			TEXT("SchemaVersionMismatch"),
			TEXT("schema.version"),
			FText::Format(NSLOCTEXT("PGXInputConfig", "SchemaVersionMismatch", "Expected schema.version '{0}', got '{1}'"),
				FText::FromName(GetSchemaVersion()), FText::FromString(SchemaVer)));
	}

	const TSharedPtr<FJsonObject>* DataObjPtr = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataObjPtr) || !DataObjPtr || !(*DataObjPtr).IsValid())
	{
		Validation.AddError(
			TEXT("MissingDataEnvelope"),
			TEXT("data"),
			NSLOCTEXT("PGXInputConfig", "MissingData", "Missing 'data' object"));
		return Validation;
	}

	if (!Validation.bValid)
	{
		return Validation;
	}

	const TSharedPtr<FJsonObject>& DataObj = *DataObjPtr;
	float NewDeadZone = DefaultDeadZone;
	bool bNewShowPrompts = bShowInputPrompts;
	float NewBufferWindow = InputBufferWindowSeconds;
	int32 NewBufferCapacity = InputBufferCapacity;
	bool bNewGamepadSupport = bEnableGamepadSupport;
	bool bNewAutoSwitch = bAutoSwitchInputDevice;
	TArray<FPGXInputContextEntry> NewDefaultContexts = DefaultContexts;

	PGXInputConfigJson::ReadFiniteFloatField(DataObj, TEXT("DefaultDeadZone"), 0.0f, 1.0f, NewDeadZone, Validation);
	PGXInputConfigJson::ReadBoolFieldChecked(DataObj, TEXT("bShowInputPrompts"), bNewShowPrompts, Validation);
	PGXInputConfigJson::ReadFiniteFloatField(DataObj, TEXT("InputBufferWindowSeconds"), 0.0f, 1.0f, NewBufferWindow, Validation);
	PGXInputConfigJson::ReadIntRangeField(DataObj, TEXT("InputBufferCapacity"), 1, 128, NewBufferCapacity, Validation);
	PGXInputConfigJson::ReadBoolFieldChecked(DataObj, TEXT("bEnableGamepadSupport"), bNewGamepadSupport, Validation);
	PGXInputConfigJson::ReadBoolFieldChecked(DataObj, TEXT("bAutoSwitchInputDevice"), bNewAutoSwitch, Validation);

	if (DataObj->HasField(TEXT("DefaultContexts")))
	{
		const TArray<TSharedPtr<FJsonValue>>* ContextArrayPtr = nullptr;
		if (!DataObj->TryGetArrayField(TEXT("DefaultContexts"), ContextArrayPtr) || !ContextArrayPtr)
		{
			Validation.AddError(
				TEXT("InvalidArray"),
				TEXT("data.DefaultContexts"),
				NSLOCTEXT("PGXInputConfig", "InvalidDefaultContexts", "Field 'DefaultContexts' must be an array"));
		}
		else
		{
			NewDefaultContexts.Reset(ContextArrayPtr->Num());
			for (int32 Index = 0; Index < ContextArrayPtr->Num(); ++Index)
			{
				const FString EntryPath = FString::Printf(TEXT("data.DefaultContexts[%d]"), Index);
				const TSharedPtr<FJsonObject>* EntryObjPtr = nullptr;
				if (!(*ContextArrayPtr)[Index].IsValid() || !(*ContextArrayPtr)[Index]->TryGetObject(EntryObjPtr) || !EntryObjPtr || !(*EntryObjPtr).IsValid())
				{
					Validation.AddError(
						TEXT("InvalidObject"),
						EntryPath,
						NSLOCTEXT("PGXInputConfig", "InvalidEntryObject", "DefaultContexts element must be a JSON object"));
					continue;
				}

				const TSharedPtr<FJsonObject>& EntryObj = *EntryObjPtr;
				FPGXInputContextEntry ParsedEntry;

				if (EntryObj->HasField(TEXT("ContextTag")))
				{
					FString TagStr;
					if (!EntryObj->TryGetStringField(TEXT("ContextTag"), TagStr))
					{
						Validation.AddError(TEXT("InvalidString"), EntryPath + TEXT(".ContextTag"),
							NSLOCTEXT("PGXInputConfig", "InvalidEntryTag", "ContextTag must be a string"));
					}
					else
					{
						PGXInputConfigJson::ParseOptionalTag(TagStr, EntryPath + TEXT(".ContextTag"), ParsedEntry.ContextTag, Validation);
					}
				}

				if (EntryObj->HasField(TEXT("Context")))
				{
					FString ContextPathStr;
					if (!EntryObj->TryGetStringField(TEXT("Context"), ContextPathStr))
					{
						Validation.AddError(TEXT("InvalidString"), EntryPath + TEXT(".Context"),
							NSLOCTEXT("PGXInputConfig", "InvalidEntryContext", "Context must be a soft object path string"));
					}
					else
					{
						FSoftObjectPath ResolvedPath;
						if (PGXInputConfigJson::ParseOptionalSoftPath(ContextPathStr, EntryPath + TEXT(".Context"), ResolvedPath, Validation))
						{
							ParsedEntry.Context = TSoftObjectPtr<UPGXInputContext>(ResolvedPath);
						}
					}
				}

				if (EntryObj->HasField(TEXT("PriorityOverride")))
				{
					double PriorityRaw = 0.0;
					if (!EntryObj->TryGetNumberField(TEXT("PriorityOverride"), PriorityRaw) || !FMath::IsFinite(PriorityRaw) || !FMath::IsNearlyEqual(PriorityRaw, FMath::RoundToDouble(PriorityRaw)))
					{
						Validation.AddError(TEXT("InvalidInteger"), EntryPath + TEXT(".PriorityOverride"),
							NSLOCTEXT("PGXInputConfig", "InvalidPriority", "PriorityOverride must be an integer"));
					}
					else
					{
						ParsedEntry.PriorityOverride = static_cast<int32>(FMath::RoundToInt64(PriorityRaw));
					}
				}

				NewDefaultContexts.Add(ParsedEntry);
			}
		}
	}

	if (Validation.bValid)
	{
		DefaultDeadZone = NewDeadZone;
		bShowInputPrompts = bNewShowPrompts;
		InputBufferWindowSeconds = NewBufferWindow;
		InputBufferCapacity = NewBufferCapacity;
		bEnableGamepadSupport = bNewGamepadSupport;
		bAutoSwitchInputDevice = bNewAutoSwitch;
		DefaultContexts = MoveTemp(NewDefaultContexts);
	}

	return Validation;
}

FName UPGXInputConfig::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXInputConfig::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}


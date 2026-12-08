// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "GameplayTagContainer.h"
#include "Misc/PackageName.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/SoftObjectPath.h"

namespace PGXEnvironmentJsonHelpers
{
	inline TSharedRef<FJsonObject> MakeEnvelope(const UObject* Owner, FName SchemaVersion, TSharedRef<FJsonObject>& OutDataObj)
	{
		TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
		TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
		SchemaObj->SetStringField(TEXT("type"), Owner ? Owner->GetClass()->GetName() : TEXT("Unknown"));
		SchemaObj->SetStringField(TEXT("version"), SchemaVersion.ToString());
		SchemaObj->SetStringField(TEXT("plugin"), TEXT("PGXEnvironmentRuntime"));
		RootObj->SetObjectField(TEXT("schema"), SchemaObj);
		RootObj->SetObjectField(TEXT("data"), OutDataObj);
		return RootObj;
	}

	inline FPGXJsonValue SerializeEnvelope(const TSharedRef<FJsonObject>& RootObj)
	{
		FPGXJsonValue Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
		FJsonSerializer::Serialize(RootObj, Writer);
		return Out;
	}

	inline FPGXValidationResult ValidateAndExtractData(
		const UObject* Owner,
		const FPGXJsonValue& Json,
		FName ExpectedVersion,
		TSharedPtr<FJsonObject>& OutDataObj)
	{
		OutDataObj.Reset();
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
				NSLOCTEXT("PGXEnvJson", "InvalidJson", "Failed to parse JSON payload"));
		}

		const TSharedPtr<FJsonObject>* SchemaPtr = nullptr;
		if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaPtr) || !SchemaPtr || !(*SchemaPtr).IsValid())
		{
			return FPGXValidationResult::MakeFailure(TEXT("MissingSchemaEnvelope"), TEXT("schema"),
				NSLOCTEXT("PGXEnvJson", "MissingSchema", "Missing 'schema' object"));
		}

		FString SchemaType;
		FString SchemaVer;
		(*SchemaPtr)->TryGetStringField(TEXT("type"), SchemaType);
		(*SchemaPtr)->TryGetStringField(TEXT("version"), SchemaVer);

		const FString ExpectedType = Owner ? Owner->GetClass()->GetName() : FString();
		if (SchemaType != ExpectedType)
		{
			Validation.AddError(TEXT("SchemaMismatch"), TEXT("schema.type"),
				FText::Format(NSLOCTEXT("PGXEnvJson", "SchemaMismatch", "Expected schema.type '{0}', got '{1}'"),
					FText::FromString(ExpectedType), FText::FromString(SchemaType)));
		}
		if (SchemaVer != ExpectedVersion.ToString())
		{
			Validation.AddError(TEXT("SchemaVersionMismatch"), TEXT("schema.version"),
				FText::Format(NSLOCTEXT("PGXEnvJson", "VersionMismatch", "Expected schema.version '{0}', got '{1}'"),
					FText::FromName(ExpectedVersion), FText::FromString(SchemaVer)));
		}

		const TSharedPtr<FJsonObject>* DataPtr = nullptr;
		if (!RootObj->TryGetObjectField(TEXT("data"), DataPtr) || !DataPtr || !(*DataPtr).IsValid())
		{
			Validation.AddError(TEXT("MissingDataEnvelope"), TEXT("data"),
				NSLOCTEXT("PGXEnvJson", "MissingData", "Missing 'data' object"));
			return Validation;
		}

		if (Validation.bValid)
		{
			OutDataObj = *DataPtr;
		}
		return Validation;
	}

	inline bool ReadFiniteFloat(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, double MinVal, double MaxVal, float& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		double Raw = 0.0;
		if (!DataObj->TryGetNumberField(Field, Raw) || !FMath::IsFinite(Raw))
		{
			OutResult.AddError(TEXT("InvalidNumber"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "InvalidNum", "Field '{0}' must be finite"), FText::FromString(Field)));
			return false;
		}
		if (Raw < MinVal || Raw > MaxVal)
		{
			OutResult.AddError(TEXT("OutOfRange"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "FloatRange", "Field '{0}' out of range"), FText::FromString(Field)));
			return false;
		}
		OutVal = static_cast<float>(Raw);
		return true;
	}

	inline bool ReadIntRange(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, int32 MinVal, int32 MaxVal, int32& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		double Raw = 0.0;
		if (!DataObj->TryGetNumberField(Field, Raw) || !FMath::IsFinite(Raw) || !FMath::IsNearlyEqual(Raw, FMath::RoundToDouble(Raw)))
		{
			OutResult.AddError(TEXT("InvalidInteger"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "InvalidInt", "Field '{0}' must be an integer"), FText::FromString(Field)));
			return false;
		}
		const int64 Rounded = FMath::RoundToInt64(Raw);
		if (Rounded < static_cast<int64>(MinVal) || Rounded > static_cast<int64>(MaxVal))
		{
			OutResult.AddError(TEXT("OutOfRange"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "IntRange", "Field '{0}' out of range"), FText::FromString(Field)));
			return false;
		}
		OutVal = static_cast<int32>(Rounded);
		return true;
	}

	inline bool ReadBool(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, bool& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		bool bVal = false;
		if (!DataObj->TryGetBoolField(Field, bVal))
		{
			OutResult.AddError(TEXT("InvalidBoolean"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "InvalidBool", "Field '{0}' must be a boolean"), FText::FromString(Field)));
			return false;
		}
		OutVal = bVal;
		return true;
	}

	inline bool ReadOptionalString(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, FString& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		if (!DataObj->TryGetStringField(Field, OutVal))
		{
			OutResult.AddError(TEXT("InvalidString"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "InvalidStr", "Field '{0}' must be a string"), FText::FromString(Field)));
			return false;
		}
		return true;
	}

	inline bool ReadOptionalTag(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, FGameplayTag& OutVal, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		FString Str;
		if (!DataObj->TryGetStringField(Field, Str))
		{
			OutResult.AddError(TEXT("InvalidString"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "InvalidTagStr", "Field '{0}' must be a tag string"), FText::FromString(Field)));
			return false;
		}
		if (Str.IsEmpty())
		{
			OutVal = FGameplayTag();
			return true;
		}
		const FGameplayTag Resolved = FGameplayTag::RequestGameplayTag(FName(*Str), false);
		if (!Resolved.IsValid())
		{
			OutResult.AddError(TEXT("UnknownGameplayTag"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "UnknownTag", "Tag '{0}' is not registered"), FText::FromString(Str)));
			return false;
		}
		OutVal = Resolved;
		return true;
	}

	inline bool ParseSoftObjectPathValue(const FString& RawPath, const FString& FieldPath, FSoftObjectPath& OutPath, FPGXValidationResult& OutResult)
	{
		if (RawPath.IsEmpty())
		{
			OutPath.Reset();
			return true;
		}
		const FSoftObjectPath Candidate(RawPath);
		if (!Candidate.IsValid())
		{
			OutResult.AddError(TEXT("InvalidSoftPath"), FieldPath,
				FText::Format(NSLOCTEXT("PGXEnvJson", "BadSoftPath", "Invalid soft object path '{0}'"), FText::FromString(RawPath)));
			return false;
		}
		OutPath = Candidate;
		return true;
	}

	inline bool ReadOptionalSoftPath(const TSharedPtr<FJsonObject>& DataObj, const TCHAR* Field, FSoftObjectPath& OutPath, FPGXValidationResult& OutResult)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		FString RawPath;
		if (!DataObj->TryGetStringField(Field, RawPath))
		{
			OutResult.AddError(TEXT("InvalidString"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvJson", "InvalidSoftPathStr", "Field '{0}' must be a string"), FText::FromString(Field)));
			return false;
		}
		return ParseSoftObjectPathValue(RawPath, FString::Printf(TEXT("data.%s"), Field), OutPath, OutResult);
	}
}

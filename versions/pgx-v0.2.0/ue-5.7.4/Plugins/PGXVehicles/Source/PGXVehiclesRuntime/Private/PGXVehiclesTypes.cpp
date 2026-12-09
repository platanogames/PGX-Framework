// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXVehiclesTypes.h"
#include "PGXVehiclesObservability.h"
#include "Dom/JsonObject.h"
#include "GameplayTagsManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Class.h"

FPGXVehicleHandle FPGXVehicleHandle::NewHandle()
{
	FPGXVehicleHandle Handle;
	Handle.Id = FGuid::NewGuid();
	return Handle;
}

bool FPGXVehicleDefinition::IsValid() const
{
	return DefinitionTag.IsValid()
		&& VehicleTypeTag.IsValid()
		&& FMath::IsFinite(MaxFuel)
		&& MaxFuel >= 0.0f
		&& FMath::IsFinite(MaxCondition)
		&& MaxCondition > 0.0f
		&& PassengerCapacity >= 0;
}

FPGXVehicleResult FPGXVehicleResult::Success(FPGXVehicleHandle InHandle, FGameplayTag InDefinitionTag, EPGXVehicleOperationState InOperationState, FString InMessage)
{
	FPGXVehicleResult Result;
	Result.bSuccess = true;
	Result.Code = EPGXVehicleResultCode::Success;
	Result.OperationState = InOperationState;
	Result.Handle = InHandle;
	Result.DefinitionTag = InDefinitionTag;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXVehicleResult FPGXVehicleResult::Failure(EPGXVehicleResultCode InCode, EPGXVehicleOperationState InOperationState, FString InMessage, FPGXVehicleHandle InHandle, FGameplayTag InDefinitionTag)
{
	FPGXVehicleResult Result;
	Result.bSuccess = false;
	Result.Code = InCode;
	Result.OperationState = InOperationState;
	Result.Handle = InHandle;
	Result.DefinitionTag = InDefinitionTag;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

const FName UPGXVehicleDefinitionAsset::SchemaVersion(TEXT("1.0"));

FPGXJsonValue UPGXVehicleDefinitionAsset::ToJson() const
{
	const float SafeMaxFuel = FMath::IsFinite(Definition.MaxFuel) ? Definition.MaxFuel : 0.0f;
	const float SafeMaxCondition = FMath::IsFinite(Definition.MaxCondition) ? Definition.MaxCondition : 100.0f;

	FPGXJsonValue Out;
	Out.JsonString = FString::Printf(
		TEXT("{\"schema\":{\"type\":\"%s\",\"version\":\"%s\",\"plugin\":\"%s\"},\"data\":{\"DefinitionTag\":\"%s\",\"VehicleTypeTag\":\"%s\",\"DisplayName\":\"%s\",\"MaxFuel\":%.6f,\"MaxCondition\":%.6f,\"PassengerCapacity\":%d}}"),
		*PGXVehiclesObservability::EscapeJsonString(GetClass()->GetName()),
		*PGXVehiclesObservability::EscapeJsonString(GetSchemaVersion().ToString()),
		*PGXVehiclesObservability::EscapeJsonString(PGXVehiclesObservability::GetOwningPluginName(this, TEXT("PGXVehiclesRuntime")).ToString()),
		*PGXVehiclesObservability::EscapeJsonString(Definition.DefinitionTag.ToString()),
		*PGXVehiclesObservability::EscapeJsonString(Definition.VehicleTypeTag.ToString()),
		*PGXVehiclesObservability::EscapeJsonString(Definition.DisplayName.ToString()),
		SafeMaxFuel,
		SafeMaxCondition,
		Definition.PassengerCapacity);
	return Out;
}

FPGXValidationResult UPGXVehicleDefinitionAsset::FromJson(const FPGXJsonValue& Json)
{
	FPGXValidationResult Validation = PGXVehiclesObservability::ValidateJsonEnvelope(
		Json,
		NSLOCTEXT("PGXVehicles", "ObservableEmptyPayload", "UPGXVehicleDefinitionAsset FromJson received an empty payload."));
	if (!Validation.bValid)
	{
		return Validation;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("InvalidJson"), TEXT(""),
			NSLOCTEXT("PGXVehicles", "ObservableInvalidJson", "UPGXVehicleDefinitionAsset FromJson failed to parse JSON payload."));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingSchema"), TEXT("schema"),
			NSLOCTEXT("PGXVehicles", "ObservableMissingSchema", "UPGXVehicleDefinitionAsset FromJson missing schema object."));
	}

	FString ParsedType;
	FString ParsedVersion;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	(*SchemaObj)->TryGetStringField(TEXT("version"), ParsedVersion);
	if (ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaTypeMismatch"), TEXT("schema.type"),
			FText::FromString(FString::Printf(TEXT("Expected schema.type '%s' but got '%s'."), *GetClass()->GetName(), *ParsedType)));
	}
	if (ParsedVersion != GetSchemaVersion().ToString())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaVersionMismatch"), TEXT("schema.version"),
			FText::FromString(FString::Printf(TEXT("Expected schema.version '%s' but got '%s'."), *GetSchemaVersion().ToString(), *ParsedVersion)));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataObj) || !DataObj || !DataObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingData"), TEXT("data"),
			NSLOCTEXT("PGXVehicles", "ObservableMissingData", "UPGXVehicleDefinitionAsset FromJson missing data object."));
	}

	FPGXVehicleDefinition ParsedDefinition = Definition;

	FString TagString;
	if ((*DataObj)->TryGetStringField(TEXT("DefinitionTag"), TagString))
	{
		const FGameplayTag Tag = TagString.IsEmpty()
			? FGameplayTag()
			: UGameplayTagsManager::Get().RequestGameplayTag(FName(*TagString), false);
		if (!TagString.IsEmpty() && !Tag.IsValid())
		{
			return FPGXValidationResult::MakeFailure(TEXT("UnknownTag"), TEXT("data.DefinitionTag"),
				FText::FromString(FString::Printf(TEXT("Unregistered gameplay tag '%s'."), *TagString)));
		}
		ParsedDefinition.DefinitionTag = Tag;
	}

	if ((*DataObj)->TryGetStringField(TEXT("VehicleTypeTag"), TagString))
	{
		const FGameplayTag Tag = TagString.IsEmpty()
			? FGameplayTag()
			: UGameplayTagsManager::Get().RequestGameplayTag(FName(*TagString), false);
		if (!TagString.IsEmpty() && !Tag.IsValid())
		{
			return FPGXValidationResult::MakeFailure(TEXT("UnknownTag"), TEXT("data.VehicleTypeTag"),
				FText::FromString(FString::Printf(TEXT("Unregistered gameplay tag '%s'."), *TagString)));
		}
		ParsedDefinition.VehicleTypeTag = Tag;
	}

	FString DisplayNameString;
	if ((*DataObj)->TryGetStringField(TEXT("DisplayName"), DisplayNameString))
	{
		ParsedDefinition.DisplayName = FText::FromString(DisplayNameString);
	}

	double NumericValue = 0.0;
	if ((*DataObj)->HasField(TEXT("MaxFuel")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("MaxFuel"), NumericValue) || !FMath::IsFinite(NumericValue) || NumericValue < 0.0)
		{
			return FPGXValidationResult::MakeFailure(TEXT("InvalidRange"), TEXT("data.MaxFuel"),
				NSLOCTEXT("PGXVehicles", "ObservableInvalidMaxFuel", "MaxFuel must be finite and >= 0."));
		}
		ParsedDefinition.MaxFuel = static_cast<float>(NumericValue);
	}

	if ((*DataObj)->HasField(TEXT("MaxCondition")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("MaxCondition"), NumericValue) || !FMath::IsFinite(NumericValue) || NumericValue <= 0.0)
		{
			return FPGXValidationResult::MakeFailure(TEXT("InvalidRange"), TEXT("data.MaxCondition"),
				NSLOCTEXT("PGXVehicles", "ObservableInvalidMaxCondition", "MaxCondition must be finite and > 0."));
		}
		ParsedDefinition.MaxCondition = static_cast<float>(NumericValue);
	}

	if ((*DataObj)->HasField(TEXT("PassengerCapacity")))
	{
		if (!(*DataObj)->TryGetNumberField(TEXT("PassengerCapacity"), NumericValue)
			|| !FMath::IsFinite(NumericValue)
			|| FMath::FloorToDouble(NumericValue) != NumericValue
			|| NumericValue < 0.0)
		{
			return FPGXValidationResult::MakeFailure(TEXT("InvalidRange"), TEXT("data.PassengerCapacity"),
				NSLOCTEXT("PGXVehicles", "ObservableInvalidPassengerCapacity", "PassengerCapacity must be an integer >= 0."));
		}
		ParsedDefinition.PassengerCapacity = static_cast<int32>(NumericValue);
	}

	if (!ParsedDefinition.IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("InvalidDefinition"), TEXT("data"),
			NSLOCTEXT("PGXVehicles", "ObservableInvalidDefinition", "Parsed vehicle definition failed validation."));
	}

	Definition = MoveTemp(ParsedDefinition);
	return FPGXValidationResult::MakeValid();
}

FName UPGXVehicleDefinitionAsset::GetSchemaVersion() const
{
	return SchemaVersion;
}

FPGXSchemaDescriptor UPGXVehicleDefinitionAsset::GetSchemaDescriptor() const
{
	return PGXVehiclesObservability::MakeSchemaDescriptor(this, GetSchemaVersion(), TEXT("PGXVehiclesRuntime"));
}

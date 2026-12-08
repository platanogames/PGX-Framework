// Copyright PGX Framework. All Rights Reserved.

#include "PGXItemDefinition.h"

#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "PGXInventoryObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

const FName UPGXItemDefinition::SchemaVersion(TEXT("1.0"));

namespace PGXItemDefinitionPrivate
{
	double SanitizeFiniteDouble(float Value)
	{
		return FMath::IsFinite(Value) ? static_cast<double>(Value) : 0.0;
	}
}

FPrimaryAssetId UPGXItemDefinition::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(FPrimaryAssetType(TEXT("PGXItemDefinition")), !AssetId.IsNone() ? AssetId : GetFName());
}

FPGXJsonValue UPGXItemDefinition::ToJson() const
{
	FPGXJsonValue Out;
	const UClass* Class = GetClass();
	if (!Class)
	{
		return Out;
	}

	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), Class->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), PGXInventoryObservability::GetOwningPluginName(this, TEXT("PGXInventoryRuntime")).ToString());
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	PopulateJsonData(DataObj);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

void UPGXItemDefinition::PopulateJsonData(const TSharedRef<FJsonObject>& DataObj) const
{
	DataObj->SetStringField(TEXT("AssetId"), AssetId.ToString());
	DataObj->SetNumberField(TEXT("Version"), Version);
	DataObj->SetStringField(TEXT("ItemTag"), ItemTag.ToString());
	DataObj->SetStringField(TEXT("CategoryTags"), CategoryTags.ToStringSimple());
	DataObj->SetStringField(TEXT("ItemName"), ItemName.ToString());
	DataObj->SetStringField(TEXT("DisplayName"), DisplayName.ToString());
	DataObj->SetStringField(TEXT("Description"), Description.ToString());
	DataObj->SetStringField(TEXT("Icon"), Icon.ToSoftObjectPath().ToString());
	DataObj->SetNumberField(TEXT("MaxStackSize"), MaxStackSize);
	DataObj->SetNumberField(TEXT("Weight"), PGXItemDefinitionPrivate::SanitizeFiniteDouble(Weight));
	DataObj->SetBoolField(TEXT("bRequiresInstigatorForUse"), bRequiresInstigatorForUse);
}

void UPGXItemDefinition::ValidateJsonData(const TSharedPtr<FJsonObject>& DataObj, FPGXValidationResult& OutResult) const
{
	if (!DataObj.IsValid())
	{
		return;
	}

	double ParsedMaxStack = 0.0;
	if (DataObj->HasField(TEXT("MaxStackSize")))
	{
		if (!DataObj->TryGetNumberField(TEXT("MaxStackSize"), ParsedMaxStack) || !FMath::IsFinite(ParsedMaxStack) || ParsedMaxStack < 1.0)
		{
			OutResult.AddError(
				TEXT("InvalidFieldValue"),
				TEXT("data.MaxStackSize"),
				NSLOCTEXT("PGXInventory", "InvalidMaxStackSize", "data.MaxStackSize must be an integer >= 1."));
		}
	}

	double ParsedWeight = 0.0;
	if (DataObj->HasField(TEXT("Weight")))
	{
		if (!DataObj->TryGetNumberField(TEXT("Weight"), ParsedWeight) || !FMath::IsFinite(ParsedWeight) || ParsedWeight < 0.0)
		{
			OutResult.AddError(
				TEXT("InvalidFieldValue"),
				TEXT("data.Weight"),
				NSLOCTEXT("PGXInventory", "InvalidWeight", "data.Weight must be a finite number >= 0."));
		}
	}
}

FPGXValidationResult UPGXItemDefinition::FromJson(const FPGXJsonValue& Json)
{
	FPGXValidationResult Result = PGXInventoryObservability::ValidateJsonEnvelope(
		Json,
		NSLOCTEXT("PGXInventory", "ObservableEmptyPayload", "UPGXItemDefinition FromJson received an empty payload."));
	if (!Result.bValid)
	{
		return Result;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("InvalidJson"),
			TEXT(""),
			NSLOCTEXT("PGXInventory", "InvalidJson", "UPGXItemDefinition FromJson failed to parse JSON payload."));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !(*SchemaObj).IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchemaEnvelope"),
			TEXT("schema"),
			NSLOCTEXT("PGXInventory", "MissingSchema", "Missing schema object in JSON payload."));
	}

	FString SchemaType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), SchemaType);
	if (SchemaType != GetClass()->GetName())
	{
		Result.AddError(
			TEXT("SchemaTypeMismatch"),
			TEXT("schema.type"),
			FText::Format(
				NSLOCTEXT("PGXInventory", "TypeMismatch", "Expected schema type '{0}' but received '{1}'."),
				FText::FromString(GetClass()->GetName()),
				FText::FromString(SchemaType)));
	}

	FString SchemaVer;
	(*SchemaObj)->TryGetStringField(TEXT("version"), SchemaVer);
	if (SchemaVer != GetSchemaVersion().ToString())
	{
		Result.AddError(
			TEXT("SchemaVersionMismatch"),
			TEXT("schema.version"),
			FText::Format(
				NSLOCTEXT("PGXInventory", "VersionMismatch", "Expected schema version '{0}' but received '{1}'."),
				FText::FromName(GetSchemaVersion()),
				FText::FromString(SchemaVer)));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (RootObj->TryGetObjectField(TEXT("data"), DataObj) && DataObj && (*DataObj).IsValid())
	{
		ValidateJsonData(*DataObj, Result);
	}

	return Result;
}

FName UPGXItemDefinition::GetSchemaVersion() const
{
	return SchemaVersion;
}

FPGXSchemaDescriptor UPGXItemDefinition::GetSchemaDescriptor() const
{
	return PGXInventoryObservability::MakeSchemaDescriptor(this, GetSchemaVersion(), TEXT("PGXInventoryRuntime"));
}

bool UPGXItemDefinition::OnUse_Implementation(AActor* Instigator) const
{
	return !bRequiresInstigatorForUse || IsValid(Instigator);
}

void UPGXWeaponItemDefinition::PopulateJsonData(const TSharedRef<FJsonObject>& DataObj) const
{
	Super::PopulateJsonData(DataObj);
	DataObj->SetStringField(TEXT("WeaponTag"), WeaponTag.ToString());
	DataObj->SetNumberField(TEXT("BaseDamage"), PGXItemDefinitionPrivate::SanitizeFiniteDouble(BaseDamage));
	DataObj->SetNumberField(TEXT("EffectiveRange"), PGXItemDefinitionPrivate::SanitizeFiniteDouble(EffectiveRange));
}

void UPGXWeaponItemDefinition::ValidateJsonData(const TSharedPtr<FJsonObject>& DataObj, FPGXValidationResult& OutResult) const
{
	Super::ValidateJsonData(DataObj, OutResult);
	if (!DataObj.IsValid())
	{
		return;
	}

	double ParsedDamage = 0.0;
	if (DataObj->HasField(TEXT("BaseDamage")))
	{
		if (!DataObj->TryGetNumberField(TEXT("BaseDamage"), ParsedDamage) || !FMath::IsFinite(ParsedDamage) || ParsedDamage < 0.0)
		{
			OutResult.AddError(TEXT("InvalidFieldValue"), TEXT("data.BaseDamage"),
				NSLOCTEXT("PGXInventory", "InvalidBaseDamage", "data.BaseDamage must be a finite number >= 0."));
		}
	}

	double ParsedRange = 0.0;
	if (DataObj->HasField(TEXT("EffectiveRange")))
	{
		if (!DataObj->TryGetNumberField(TEXT("EffectiveRange"), ParsedRange) || !FMath::IsFinite(ParsedRange) || ParsedRange < 0.0)
		{
			OutResult.AddError(TEXT("InvalidFieldValue"), TEXT("data.EffectiveRange"),
				NSLOCTEXT("PGXInventory", "InvalidEffectiveRange", "data.EffectiveRange must be a finite number >= 0."));
		}
	}
}

void UPGXConsumableItemDefinition::PopulateJsonData(const TSharedRef<FJsonObject>& DataObj) const
{
	Super::PopulateJsonData(DataObj);
	DataObj->SetStringField(TEXT("UseEffectTag"), UseEffectTag.ToString());
	DataObj->SetBoolField(TEXT("bConsumeOnUse"), bConsumeOnUse);
	DataObj->SetNumberField(TEXT("CooldownSeconds"), PGXItemDefinitionPrivate::SanitizeFiniteDouble(CooldownSeconds));
}

void UPGXConsumableItemDefinition::ValidateJsonData(const TSharedPtr<FJsonObject>& DataObj, FPGXValidationResult& OutResult) const
{
	Super::ValidateJsonData(DataObj, OutResult);
	if (!DataObj.IsValid())
	{
		return;
	}

	double ParsedCooldown = 0.0;
	if (DataObj->HasField(TEXT("CooldownSeconds")))
	{
		if (!DataObj->TryGetNumberField(TEXT("CooldownSeconds"), ParsedCooldown) || !FMath::IsFinite(ParsedCooldown) || ParsedCooldown < 0.0)
		{
			OutResult.AddError(TEXT("InvalidFieldValue"), TEXT("data.CooldownSeconds"),
				NSLOCTEXT("PGXInventory", "InvalidCooldownSeconds", "data.CooldownSeconds must be a finite number >= 0."));
		}
	}
}

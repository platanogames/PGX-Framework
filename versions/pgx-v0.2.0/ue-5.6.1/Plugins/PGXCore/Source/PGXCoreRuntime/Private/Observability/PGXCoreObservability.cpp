// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Observability/PGXCoreObservability.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Class.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

namespace
{
	FName GetOwningPluginName(const UObject* Object)
	{
		const UClass* Class = Object ? Object->GetClass() : nullptr;
		const UPackage* Package = Class ? Class->GetOuterUPackage() : nullptr;
		if (!Package)
		{
			return TEXT("PGXCoreRuntime");
		}

		const FString PackageName = Package->GetName();
		int32 LastSlashIndex = INDEX_NONE;
		if (PackageName.FindLastChar(TEXT('/'), LastSlashIndex))
		{
			return FName(*PackageName.RightChop(LastSlashIndex + 1));
		}

		return FName(*PackageName);
	}

	bool IsSensitiveProperty(const FProperty* Property)
	{
		if (!Property)
		{
			return false;
		}
#if WITH_METADATA
		if (Property->HasMetaData(TEXT("PasswordField")) || Property->HasMetaData(TEXT("PGXSecret")))
		{
			return true;
		}
#endif
		return false;
	}
}

FPGXJsonValue PGXCoreObservability::MakeJsonEnvelope(const UObject* Object, FName SchemaVersion)
{
	FPGXJsonValue Out;
	if (!Object)
	{
		return Out;
	}

	const UClass* Class = Object->GetClass();
	if (!Class)
	{
		return Out;
	}

	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), Class->GetName());
	SchemaObj->SetStringField(TEXT("version"), SchemaVersion.ToString());
	SchemaObj->SetStringField(TEXT("plugin"), GetOwningPluginName(Object).ToString());
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);
	RootObj->SetObjectField(TEXT("data"), MakeShared<FJsonObject>());

	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult PGXCoreObservability::ValidateJsonEnvelope(const FPGXJsonValue& Json)
{
	if (Json.IsEmpty())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("EmptyPayload"),
			TEXT(""),
			NSLOCTEXT("PGXCoreObservability", "EmptyPayload", "FromJson called with empty FPGXJsonValue payload"));
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("InvalidJson"),
			TEXT(""),
			NSLOCTEXT("PGXCoreObservability", "InvalidJson", "FromJson payload is not a valid JSON object"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !(*SchemaObj).IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchemaEnvelope"),
			TEXT("schema"),
			NSLOCTEXT("PGXCoreObservability", "MissingSchemaEnvelope", "FromJson payload is missing a valid 'schema' object"));
	}

	FString SchemaType;
	FString SchemaVer;
	if (!(*SchemaObj)->TryGetStringField(TEXT("type"), SchemaType) || SchemaType.IsEmpty() ||
		!(*SchemaObj)->TryGetStringField(TEXT("version"), SchemaVer) || SchemaVer.IsEmpty())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("InvalidSchemaFields"),
			TEXT("schema"),
			NSLOCTEXT("PGXCoreObservability", "InvalidSchemaFields", "FromJson schema envelope requires non-empty 'type' and 'version' strings"));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataObj) || !DataObj || !(*DataObj).IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingDataEnvelope"),
			TEXT("data"),
			NSLOCTEXT("PGXCoreObservability", "MissingDataEnvelope", "FromJson payload is missing a valid 'data' object"));
	}

	return FPGXValidationResult::MakeValid();
}

FPGXSchemaDescriptor PGXCoreObservability::MakeSchemaDescriptor(const UObject* Object, FName SchemaVersion)
{
	FPGXSchemaDescriptor Descriptor;
	const UClass* Class = Object ? Object->GetClass() : nullptr;
	if (!Class)
	{
		return Descriptor;
	}

	Descriptor.TypeName = Class->GetFName();
	Descriptor.SchemaVersion = SchemaVersion;
	Descriptor.OwningPlugin = GetOwningPluginName(Object);

	for (TFieldIterator<FProperty> PropertyIt(Class); PropertyIt; ++PropertyIt)
	{
		FProperty* Property = *PropertyIt;
		if (!Property || IsSensitiveProperty(Property))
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

		Field.Constraints = FText::FromString(ConstraintBuffer.TrimEnd());
		Descriptor.Fields.Add(Field);
	}

	return Descriptor;
}

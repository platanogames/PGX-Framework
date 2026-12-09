// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXVehiclesObservability.h"

#include "Observability/PGXCoreObservability.h"
#include "Observability/PGXJsonValue.h"
#include "UObject/Class.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

FString PGXVehiclesObservability::EscapeJsonString(const FString& Value)
{
	FString Escaped;
	Escaped.Reserve(Value.Len() + 8);
	for (const TCHAR Ch : Value)
	{
		switch (Ch)
		{
		case TEXT('"'):  Escaped += TEXT("\\\""); break;
		case TEXT('\\'): Escaped += TEXT("\\\\"); break;
		case TEXT('\b'): Escaped += TEXT("\\b"); break;
		case TEXT('\f'): Escaped += TEXT("\\f"); break;
		case TEXT('\n'): Escaped += TEXT("\\n"); break;
		case TEXT('\r'): Escaped += TEXT("\\r"); break;
		case TEXT('\t'): Escaped += TEXT("\\t"); break;
		default:
			if (Ch < 0x20)
			{
				Escaped += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(Ch));
			}
			else
			{
				Escaped.AppendChar(Ch);
			}
			break;
		}
	}
	return Escaped;
}

FName PGXVehiclesObservability::GetOwningPluginName(const UObject* Object, FName FallbackPluginName)
{
	const UClass* Class = Object ? Object->GetClass() : nullptr;
	const UPackage* Package = Class ? Class->GetOuterUPackage() : nullptr;
	if (!Package)
	{
		return FallbackPluginName;
	}

	const FString PackageName = Package->GetName();
	if (PackageName.StartsWith(TEXT("/Script/")))
	{
		int32 LastSlashIndex = INDEX_NONE;
		if (PackageName.FindLastChar(TEXT('/'), LastSlashIndex))
		{
			return FName(*PackageName.RightChop(LastSlashIndex + 1));
		}
	}

	return FallbackPluginName;
}

FPGXValidationResult PGXVehiclesObservability::ValidateJsonEnvelope(const FPGXJsonValue& Json, const FText& EmptyPayloadMessage)
{
	if (Json.IsEmpty())
	{
		return FPGXValidationResult::MakeFailure(TEXT("EmptyPayload"), TEXT(""), EmptyPayloadMessage);
	}

	return PGXCoreObservability::ValidateJsonEnvelope(Json);
}

FPGXSchemaDescriptor PGXVehiclesObservability::MakeSchemaDescriptor(const UObject* Object, FName SchemaVersion, FName FallbackPluginName)
{
	FPGXSchemaDescriptor Descriptor;
	const UClass* Class = Object ? Object->GetClass() : nullptr;
	if (!Class)
	{
		return Descriptor;
	}

	Descriptor.TypeName = Class->GetFName();
	Descriptor.SchemaVersion = SchemaVersion;
	Descriptor.OwningPlugin = GetOwningPluginName(Object, FallbackPluginName);

	for (TFieldIterator<FProperty> PropertyIt(Class); PropertyIt; ++PropertyIt)
	{
		FProperty* Property = *PropertyIt;
		if (!Property)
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

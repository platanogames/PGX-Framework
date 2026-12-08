// Copyright PGX Framework. All Rights Reserved.

#include "PGXInventoryObservability.h"

#include "Base/PGXDataAsset.h"
#include "Observability/PGXCoreObservability.h"
#include "Observability/PGXJsonValue.h"
#include "UObject/Class.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

FString PGXInventoryObservability::EscapeJsonString(const FString& Value)
{
	FString Escaped;
	Escaped.Reserve(Value.Len() + 16);
	for (const TCHAR Ch : Value)
	{
		switch (Ch)
		{
		case TEXT('\\'): Escaped += TEXT("\\\\"); break;
		case TEXT('\"'): Escaped += TEXT("\\\""); break;
		case TEXT('\b'): Escaped += TEXT("\\b"); break;
		case TEXT('\f'): Escaped += TEXT("\\f"); break;
		case TEXT('\n'): Escaped += TEXT("\\n"); break;
		case TEXT('\r'): Escaped += TEXT("\\r"); break;
		case TEXT('\t'): Escaped += TEXT("\\t"); break;
		default:
			if (static_cast<uint32>(Ch) < 0x20u)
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

FName PGXInventoryObservability::GetOwningPluginName(const UObject* Object, FName FallbackPluginName)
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
		return FName(*PackageName.RightChop(8));
	}

	return FallbackPluginName;
}

FPGXValidationResult PGXInventoryObservability::ValidateJsonEnvelope(const FPGXJsonValue& Json, const FText& /*EmptyPayloadMessage*/)
{
	return PGXCoreObservability::ValidateJsonEnvelope(Json);
}

FPGXSchemaDescriptor PGXInventoryObservability::MakeSchemaDescriptor(const UObject* Object, FName SchemaVersion, FName FallbackPluginName)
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
		if (!Property || Property->HasAnyPropertyFlags(CPF_Transient))
		{
			continue;
		}

		const UClass* OwnerClass = Property->GetOwnerClass();
		if (!OwnerClass || !OwnerClass->IsChildOf(UPGXDataAsset::StaticClass()))
		{
			// EN: Exclude internal UPrimaryDataAsset fields such as AssetBundleData.
			// ES: Excluir campos internos de UPrimaryDataAsset como AssetBundleData.
			continue;
		}

		FPGXSchemaField Field;
		Field.FieldName = Property->GetFName();
		Field.FieldType = FName(*Property->GetCPPType());
		Field.bRequired = (Field.FieldName == TEXT("ItemTag") || Field.FieldName == TEXT("ItemName"));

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

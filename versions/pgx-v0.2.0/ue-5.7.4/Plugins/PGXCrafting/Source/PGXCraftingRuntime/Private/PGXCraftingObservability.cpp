// Copyright PGX Framework. All Rights Reserved.

#include "PGXCraftingObservability.h"

#include "Base/PGXDataAsset.h"
#include "Observability/PGXCoreObservability.h"
#include "Observability/PGXJsonValue.h"
#include "UObject/Class.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

namespace
{
	FString BuildPropertyConstraints(const FProperty* Property)
	{
		FString ConstraintBuffer;
#if WITH_METADATA
		if (Property)
		{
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
		}
#endif
		return ConstraintBuffer.TrimEnd();
	}
}

FString PGXCraftingObservability::EscapeJsonString(const FString& Value)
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

FName PGXCraftingObservability::GetOwningPluginName(const UObject* Object, FName FallbackPluginName)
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

FPGXValidationResult PGXCraftingObservability::ValidateJsonEnvelope(const FPGXJsonValue& Json, const FText& /*EmptyPayloadMessage*/)
{
	return PGXCoreObservability::ValidateJsonEnvelope(Json);
}

FPGXSchemaDescriptor PGXCraftingObservability::MakeSchemaDescriptor(const UObject* Object, FName SchemaVersion, FName FallbackPluginName)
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
			continue;
		}

		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property); StructProp && StructProp->Struct)
		{
			for (TFieldIterator<FProperty> SubIt(StructProp->Struct); SubIt; ++SubIt)
			{
				FProperty* SubProp = *SubIt;
				if (!SubProp || SubProp->HasAnyPropertyFlags(CPF_Transient))
				{
					continue;
				}
				FPGXSchemaField Field;
				Field.FieldName = SubProp->GetFName();
				Field.FieldType = FName(*SubProp->GetCPPType());
				Field.bRequired = (Field.FieldName == TEXT("RecipeTag") || Field.FieldName == TEXT("Outputs"));
				Field.Constraints = FText::FromString(BuildPropertyConstraints(SubProp));
				Descriptor.Fields.Add(Field);
			}
			continue;
		}

		FPGXSchemaField Field;
		Field.FieldName = Property->GetFName();
		Field.FieldType = FName(*Property->GetCPPType());
		Field.bRequired = false;
		Field.Constraints = FText::FromString(BuildPropertyConstraints(Property));
		Descriptor.Fields.Add(Field);
	}

	return Descriptor;
}

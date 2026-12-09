// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnObservability.h"
#include "UObject/Class.h"
#include "UObject/Package.h"

namespace
{
	FName GetOwningPluginName(const UObject* Object)
	{
		const UClass* Class = Object ? Object->GetClass() : nullptr;
		const UPackage* Package = Class ? Class->GetOuterUPackage() : nullptr;
		if (!Package)
		{
			return TEXT("PGXSpawnRuntime");
		}

		const FString PackageName = Package->GetName();
		if (PackageName.StartsWith(TEXT("/Script/")))
		{
			return FName(*PackageName.RightChop(8));
		}

		return FName(*PackageName);
	}
}

FString PGXSpawnObservability::EscapeJsonString(const FString& Value)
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

FPGXJsonValue PGXSpawnObservability::MakeJsonEnvelope(const UObject* Object, FName SchemaVersion, const FString& DataJson)
{
	FPGXJsonValue Out;
	const UClass* Class = Object ? Object->GetClass() : nullptr;
	if (!Class)
	{
		return Out;
	}

	Out.JsonString = FString::Printf(
		TEXT("{\"schema\":{\"type\":\"%s\",\"version\":\"%s\",\"plugin\":\"%s\"},\"data\":%s}"),
		*PGXSpawnObservability::EscapeJsonString(Class->GetName()),
		*PGXSpawnObservability::EscapeJsonString(SchemaVersion.ToString()),
		*PGXSpawnObservability::EscapeJsonString(GetOwningPluginName(Object).ToString()),
		DataJson.IsEmpty() ? TEXT("{}") : *DataJson);
	return Out;
}

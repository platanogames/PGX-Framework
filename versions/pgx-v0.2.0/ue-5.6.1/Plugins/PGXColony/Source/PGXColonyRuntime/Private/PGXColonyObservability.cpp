// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXColonyObservability.h"
#include "UObject/Class.h"
#include "UObject/Package.h"

namespace
{
	FString EscapeColonyJsonString(const FString& In)
	{
		FString Out;
		Out.Reserve(In.Len() + 8);
		for (const TCHAR Ch : In)
		{
			switch (Ch)
			{
			case TEXT('"'):  Out += TEXT("\\\""); break;
			case TEXT('\\'): Out += TEXT("\\\\"); break;
			case TEXT('\b'): Out += TEXT("\\b"); break;
			case TEXT('\f'): Out += TEXT("\\f"); break;
			case TEXT('\n'): Out += TEXT("\\n"); break;
			case TEXT('\r'): Out += TEXT("\\r"); break;
			case TEXT('\t'): Out += TEXT("\\t"); break;
			default:
				if (Ch < 0x20)
				{
					Out += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(Ch));
				}
				else
				{
					Out.AppendChar(Ch);
				}
				break;
			}
		}
		return Out;
	}

	FName GetOwningPluginName(const UObject* Object)
	{
		const UClass* Class = Object ? Object->GetClass() : nullptr;
		const UPackage* Package = Class ? Class->GetOuterUPackage() : nullptr;
		if (!Package)
		{
			return TEXT("PGXColonyRuntime");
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

		return TEXT("PGXColonyRuntime");
	}
}

FPGXJsonValue PGXColonyObservability::MakeJsonEnvelope(const UObject* Object, FName SchemaVersion, const FString& DataJson)
{
	FPGXJsonValue Out;
	const UClass* Class = Object ? Object->GetClass() : nullptr;
	if (!Class)
	{
		return Out;
	}

	Out.JsonString = FString::Printf(
		TEXT("{\"schema\":{\"type\":\"%s\",\"version\":\"%s\",\"plugin\":\"%s\"},\"data\":%s}"),
		*EscapeColonyJsonString(Class->GetName()),
		*EscapeColonyJsonString(SchemaVersion.ToString()),
		*EscapeColonyJsonString(GetOwningPluginName(Object).ToString()),
		DataJson.IsEmpty() ? TEXT("{}") : *DataJson);
	return Out;
}

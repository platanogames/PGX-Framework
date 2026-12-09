// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Observability/PGXObservableBase.h"

#include "Dom/JsonObject.h"
#include "Logging/LogMacros.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Class.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogPGXObservable, Log, All);

// ============================================================================
// EN: UPGXObservableBase — abstract default implementations for IPGXObservable.
//     Provides canonical JSON envelope serialization, JSON schema envelope
//     validation, and reflection-driven schema descriptor extraction.
// ES: Implementaciones default abstractas para IPGXObservable. Provee
//     serializacion de sobre JSON canonico, validacion JSON y descriptor reflejado.
// ============================================================================

FPGXJsonValue UPGXObservableBase::ToJson() const
{
	FPGXJsonValue Out;

	const UClass* ThisClass = GetClass();
	if (!ThisClass)
	{
		UE_LOG(LogPGXObservable, Warning, TEXT("UPGXObservableBase::ToJson: GetClass() returned null"));
		return Out;
	}

	const FName TypeName = ThisClass->GetFName();
	const FName SchemaVersion = GetDeclaredSchemaVersion();
	const FName OwningPlugin = GetOwningPluginName();

	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), TypeName.ToString());
	SchemaObj->SetStringField(TEXT("version"), SchemaVersion.ToString());
	SchemaObj->SetStringField(TEXT("plugin"), OwningPlugin.ToString());
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);
	RootObj->SetObjectField(TEXT("data"), MakeShared<FJsonObject>());

	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);

	return Out;
}

FPGXValidationResult UPGXObservableBase::FromJson(const FPGXJsonValue& Json)
{
	FPGXValidationResult Result = PGXCoreObservability::ValidateJsonEnvelope(Json);
	if (!Result.bValid)
	{
		return Result;
	}

	UE_LOG(LogPGXObservable, Verbose,
		TEXT("UPGXObservableBase::FromJson — envelope validated; per-field UPROPERTY assignment is overridden by concrete subclasses. Payload size: %d chars"),
		Json.JsonString.Len());

	return Result;
}

FName UPGXObservableBase::GetSchemaVersion() const
{
	return GetDeclaredSchemaVersion();
}

FPGXSchemaDescriptor UPGXObservableBase::GetSchemaDescriptor() const
{
	FPGXSchemaDescriptor Descriptor;

	const UClass* ThisClass = GetClass();
	if (!ThisClass)
	{
		UE_LOG(LogPGXObservable, Warning, TEXT("UPGXObservableBase::GetSchemaDescriptor: GetClass() returned null"));
		return Descriptor;
	}

	Descriptor = PGXCoreObservability::MakeSchemaDescriptor(this, GetDeclaredSchemaVersion());
	Descriptor.OwningPlugin = GetOwningPluginName();

	return Descriptor;
}

FName UPGXObservableBase::GetOwningPluginName() const
{
	const UClass* ThisClass = GetClass();
	if (!ThisClass)
	{
		return NAME_None;
	}

	// EN: Derive the owning plugin (module) name from the class's package. Subclasses may
	//     override to provide a different attribution.
	const UPackage* Package = ThisClass->GetOuterUPackage();
	if (!Package)
	{
		return NAME_None;
	}

	const FString PackageName = Package->GetName();
	int32 LastSlashIndex = INDEX_NONE;
	if (PackageName.FindLastChar(TEXT('/'), LastSlashIndex))
	{
		return FName(*PackageName.RightChop(LastSlashIndex + 1));
	}

	return FName(*PackageName);
}

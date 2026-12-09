// Copyright PGX Framework. All Rights Reserved.

#include "PGXInteractionPrompt.h"

#include "Dom/JsonObject.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// EN: Interaction prompt widget implementation
// ES: Implementacion del widget de prompt de interaccion

void UPGXInteractionPrompt::SetPromptText_Implementation(const FText& Text)
{
	LastPromptText = Text;
}

void UPGXInteractionPrompt::ApplyPromptSnapshot_Implementation(const FPGXInteractionPromptSnapshot& Snapshot)
{
	SetPromptText(Snapshot.bHasPrompt ? Snapshot.PromptText : FText::GetEmpty());
}

FPGXJsonValue UPGXInteractionPrompt::ToJson() const
{
	return PGXCoreObservability::MakeJsonEnvelope(this, GetSchemaVersion());
}

FPGXValidationResult UPGXInteractionPrompt::FromJson(const FPGXJsonValue& Json)
{
	const FPGXValidationResult EnvelopeCheck = PGXCoreObservability::ValidateJsonEnvelope(Json);
	if (!EnvelopeCheck.bValid)
	{
		return EnvelopeCheck;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MalformedJson"),
			TEXT("JsonString"),
			NSLOCTEXT("PGXInteraction", "PromptMalformedJson", "Malformed JSON payload for UPGXInteractionPrompt"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchema"),
			TEXT("schema"),
			NSLOCTEXT("PGXInteraction", "PromptMissingSchema", "Missing schema object"));
	}

	FString ParsedType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	if (!ParsedType.IsEmpty() && ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("SchemaTypeMismatch"),
			TEXT("schema.type"),
			FText::Format(NSLOCTEXT("PGXInteraction", "PromptTypeMismatch", "Schema type mismatch: expected {0}"), FText::FromString(GetClass()->GetName())));
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXInteractionPrompt::GetSchemaVersion() const
{
	return FName(TEXT("1.0.0"));
}

FPGXSchemaDescriptor UPGXInteractionPrompt::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

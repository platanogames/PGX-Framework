// Copyright PGX Framework. All Rights Reserved.

#include "PGXInteractionCondition.h"

#include "Components/ActorComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Observability/PGXCoreObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// EN: Interaction condition base implementation
// ES: Implementacion base de condicion de interaccion

bool UPGXInteractionCondition::EvaluateCondition_Implementation(AActor* Interactor) const
{
	// EN: Base implementation always returns true when no failure logic is overridden.
	// ES: La implementacion base retorna true cuando no se sobreescribe logica de fallo.
	return IsValid(Interactor) && !Interactor->HasAnyFlags(RF_ClassDefaultObject);
}

bool UPGXInteractionCondition::EvaluateConditionForTarget_Implementation(AActor* Interactor, AActor* TargetActor, FGameplayTag ActionTag) const
{
	return EvaluateCondition(Interactor);
}

UWorld* UPGXInteractionCondition::GetWorld() const
{
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		return nullptr;
	}

	if (const AActor* OwnerActor = GetTypedOuter<AActor>())
	{
		return OwnerActor->GetWorld();
	}

	if (const UActorComponent* OwnerComp = GetTypedOuter<UActorComponent>())
	{
		return OwnerComp->GetWorld();
	}

	if (const UObject* Outer = GetOuter())
	{
		return Outer->GetWorld();
	}

	return nullptr;
}

FPGXJsonValue UPGXInteractionCondition::ToJson() const
{
	return PGXCoreObservability::MakeJsonEnvelope(this, GetSchemaVersion());
}

FPGXValidationResult UPGXInteractionCondition::FromJson(const FPGXJsonValue& Json)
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
			NSLOCTEXT("PGXInteraction", "ConditionMalformedJson", "Malformed JSON payload for UPGXInteractionCondition"));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("MissingSchema"),
			TEXT("schema"),
			NSLOCTEXT("PGXInteraction", "ConditionMissingSchema", "Missing schema object"));
	}

	FString ParsedType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	if (!ParsedType.IsEmpty() && ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(
			TEXT("SchemaTypeMismatch"),
			TEXT("schema.type"),
			FText::Format(NSLOCTEXT("PGXInteraction", "ConditionTypeMismatch", "Schema type mismatch: expected {0}"), FText::FromString(GetClass()->GetName())));
	}

	return FPGXValidationResult::MakeValid();
}

FName UPGXInteractionCondition::GetSchemaVersion() const
{
	return FName(TEXT("1.0.0"));
}

FPGXSchemaDescriptor UPGXInteractionCondition::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Observability/PGXObservable.h"
#include "PGXInteractionTypes.h"
#include "PGXInteractionPrompt.generated.h"

/**
 * EN: Widget displaying contextual interaction prompt (e.g., "Press E to open").
 *     Subclass in Blueprints to customize the visual presentation.
 *
 * ES: Widget que muestra prompt de interaccion contextual (ej., "Presiona E para abrir").
 *     Crear subclase en Blueprints para personalizar la presentacion visual.
 */
UCLASS(Abstract, Blueprintable)
class PGXINTERACTIONRUNTIME_API UPGXInteractionPrompt : public UUserWidget, public IPGXObservable
{
	GENERATED_BODY()

public:
	/** EN: Set the prompt text to display / ES: Establecer el texto de prompt a mostrar */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "PGX|Interaction")
	void SetPromptText(const FText& Text);
	virtual void SetPromptText_Implementation(const FText& Text);

	/** EN: Apply a presentation-only prompt snapshot to this widget / ES: Aplicar un snapshot solo-presentacion a este widget */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "PGX|Interaction|Prompt")
	void ApplyPromptSnapshot(const FPGXInteractionPromptSnapshot& Snapshot);
	virtual void ApplyPromptSnapshot_Implementation(const FPGXInteractionPromptSnapshot& Snapshot);

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction|Prompt")
	FText GetLastPromptText() const { return LastPromptText; }

	// IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;

protected:
	UPROPERTY(Transient, BlueprintReadOnly, Category = "PGX|Interaction|Prompt")
	FText LastPromptText;
};

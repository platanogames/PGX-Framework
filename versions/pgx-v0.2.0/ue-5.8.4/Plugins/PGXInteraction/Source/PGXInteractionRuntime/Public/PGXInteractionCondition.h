// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Observability/PGXObservable.h"
#include "PGXInteractionCondition.generated.h"

class AActor;
class UWorld;

/**
 * EN: Base class for interaction conditions (requires key, level, game state, etc.).
 *     Subclass to define custom conditions for interaction availability.
 *
 * ES: Clase base para condiciones de interaccion (requiere llave, nivel, estado de juego, etc.).
 *     Crear subclase para definir condiciones personalizadas de disponibilidad de interaccion.
 */
UCLASS(Abstract, Blueprintable, EditInlineNew)
class PGXINTERACTIONRUNTIME_API UPGXInteractionCondition : public UObject, public IPGXObservable
{
	GENERATED_BODY()

public:
	/** EN: Evaluate whether the condition is met / ES: Evaluar si la condicion se cumple */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "PGX|Interaction")
	bool EvaluateCondition(AActor* Interactor) const;
	virtual bool EvaluateCondition_Implementation(AActor* Interactor) const;

	/**
	 * EN: Evaluate condition with full target and action context (defaults to EvaluateCondition).
	 * ES: Evaluar condicion con contexto completo de target y accion (por defecto delega a EvaluateCondition).
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "PGX|Interaction")
	bool EvaluateConditionForTarget(AActor* Interactor, AActor* TargetActor, FGameplayTag ActionTag) const;
	virtual bool EvaluateConditionForTarget_Implementation(AActor* Interactor, AActor* TargetActor, FGameplayTag ActionTag) const;

	virtual UWorld* GetWorld() const override;

	// IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;
};

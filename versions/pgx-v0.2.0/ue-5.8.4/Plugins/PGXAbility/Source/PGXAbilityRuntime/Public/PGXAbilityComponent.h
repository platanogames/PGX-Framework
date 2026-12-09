// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "PGXAbilityComponent.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UPGXAbilityFacade;
class UPGXAttributeFacade;
class UPGXEffectFacade;

/**
 * EN: PGX wrapper component over UAbilitySystemComponent.
 *     Resolves an existing ASC via IAbilitySystemInterface (Owner or Pawn->PlayerState),
 *     Owner->FindComponentByClass, or creates and initializes a local ASC lazily.
 *
 * ES: Componente wrapper PGX sobre UAbilitySystemComponent.
 *     Resuelve un ASC existente via IAbilitySystemInterface (Owner o PlayerState), componente
 *     del owner, o crea e inicializa uno perezosamente.
 */
UCLASS(ClassGroup=(PGX), meta=(BlueprintSpawnableComponent))
class PGXABILITYRUNTIME_API UPGXAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPGXAbilityComponent();

	//~ Begin UActorComponent Interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	//~ End UActorComponent Interface

	/** EN: Returns the owned ability facade (or nullptr after EndPlay). / ES: Retorna la facade de ability. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	UPGXAbilityFacade* GetAbilityFacade();

	/** EN: Returns the owned attribute facade (or nullptr after EndPlay). / ES: Retorna la facade de atributos. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	UPGXAttributeFacade* GetAttributeFacade();

	/** EN: Returns the owned effect facade (or nullptr after EndPlay). / ES: Retorna la facade de efectos. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	UPGXEffectFacade* GetEffectFacade();

	/** EN: Whether the internal UAbilitySystemComponent is resolved and ready. / ES: Si el UAbilitySystemComponent interno esta listo. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "PGX|Ability")
	bool IsAbilitySystemReady() const;

	/** EN: True once EndPlay has torn down this component. / ES: True tras EndPlay. */
	bool HasEndedPlay() const { return bHasEndedPlay; }

	/** EN: Internal accessor for facades inside PGXAbilityRuntime. / ES: Accessor interno del ASC real. */
	UAbilitySystemComponent* GetAbilitySystemComponentInternal() const { return AbilitySystemComponent; }

	/** EN: Number of currently-active abilities owned by this component. / ES: Numero de abilities activas. */
	int32 GetActiveAbilityCount() const;

	/** EN: Used by UPGXAbilityFacade to avoid double-broadcasting if ASC callback already fired. */
	bool ConsumeActivationCallbackObserved()
	{
		const bool bWasObserved = bObservedActivationCallback;
		bObservedActivationCallback = false;
		return bWasObserved;
	}
	void BeginActivationCallbackProbe() { bObservedActivationCallback = false; }

private:
	void ResolveAbilitySystemComponent();
	void TeardownComponent();
	void BindASCCallbacks();
	void UnbindASCCallbacks();
	void HandleASCAbilityActivated(UGameplayAbility* ActivatedAbility);

	UPROPERTY(Transient)
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(Transient)
	TObjectPtr<UPGXAbilityFacade> AbilityFacade;

	UPROPERTY(Transient)
	TObjectPtr<UPGXAttributeFacade> AttributeFacade;

	UPROPERTY(Transient)
	TObjectPtr<UPGXEffectFacade> EffectFacade;

	FDelegateHandle AbilityActivatedDelegateHandle;
	bool bOwnsCreatedASC = false;
	bool bHasEndedPlay = false;
	bool bObservedActivationCallback = false;
};

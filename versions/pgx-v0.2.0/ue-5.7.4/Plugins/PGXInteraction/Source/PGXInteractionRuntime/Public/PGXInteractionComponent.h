// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "GameplayTagContainer.h"
#include "Observability/PGXObservable.h"
#include "PGXInteractionTypes.h"
#include "PGXInteractionComponent.generated.h"

class AActor;
class UPGXInteractionCondition;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXInteractionFocusChangedDelegate, const FPGXInteractionPromptSnapshot&, FocusPrompt);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPGXInteractionRecordEventDelegate, const FPGXInteractionRecord&, Record);

DECLARE_MULTICAST_DELEGATE_OneParam(FPGXInteractionFocusChangedNative, const FPGXInteractionPromptSnapshot&);
DECLARE_MULTICAST_DELEGATE_OneParam(FPGXInteractionLifecycleNative, const FPGXInteractionRecord&);

/**
 * EN: Component that owns interaction target registration, spatial/condition validation,
 *     hold-timer lifecycle, and message-bus event broadcasting.
 *
 * ES: Componente que posee el registro de targets de interaccion, validacion espacial/condiciones,
 *     ciclo de vida con holds por timer y emision de eventos en el bus de mensajes.
 */
UCLASS(ClassGroup=(PGX), BlueprintType, meta=(BlueprintSpawnableComponent))
class PGXINTERACTIONRUNTIME_API UPGXInteractionComponent : public UActorComponent, public IPGXObservable
{
	GENERATED_BODY()

public:
	UPGXInteractionComponent();

	/** EN: Maximum distance for interaction detection / ES: Distancia maxima para deteccion de interaccion */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "PGX|Interaction", meta = (ClampMin = "0.0"))
	float InteractionRange = 200.0f;

	/** EN: Whether queries verify line of sight when a world is available / ES: Si las consultas verifican linea de vision cuando hay mundo */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Interaction|Detection")
	bool bCheckLineOfSight = false;

	/** EN: Optional facing cone limit in degrees (180 = omnidirectional) / ES: Limite opcional de cono de vision en grados (180 = omnidireccional) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Interaction|Detection", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxFacingAngleDegrees = 180.0f;

	/** EN: Whether hold interactions require target to remain within range at completion / ES: Si las interacciones sostenidas exigen permanecer en rango al completarse */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Interaction|Detection")
	bool bCancelActiveHoldOnRangeExit = true;

	/** EN: Whether BeginInteraction rejects actors without IPGXInteractable / ES: Si BeginInteraction rechaza actores sin IPGXInteractable */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Interaction|Detection")
	bool bRequireInteractableForBegin = false;

	/** EN: Maximum resolved historical records retained in memory / ES: Maximo de registros historicos resueltos retenidos en memoria */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PGX|Interaction|History", meta = (ClampMin = "1", ClampMax = "4096"))
	int32 MaxResolvedRecordHistory = 128;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Interaction|Events")
	FPGXInteractionFocusChangedDelegate OnFocusChanged;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Interaction|Events")
	FPGXInteractionRecordEventDelegate OnInteractionStarted;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Interaction|Events")
	FPGXInteractionRecordEventDelegate OnInteractionCompleted;

	UPROPERTY(BlueprintAssignable, Category = "PGX|Interaction|Events")
	FPGXInteractionRecordEventDelegate OnInteractionCancelled;

	FPGXInteractionFocusChangedNative OnFocusChangedNative;
	FPGXInteractionLifecycleNative OnInteractionStartedNative;
	FPGXInteractionLifecycleNative OnInteractionCompletedNative;
	FPGXInteractionLifecycleNative OnInteractionCancelledNative;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult RegisterTarget(
		AActor* TargetActor,
		UPARAM(meta = (Categories = "PGX.Interaction.Target")) FGameplayTag TargetTag,
		FText PromptText,
		int32 Priority = 0);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult RegisterTargetConfigured(
		AActor* TargetActor,
		UPARAM(meta = (Categories = "PGX.Interaction.Target")) FGameplayTag TargetTag,
		FText PromptText,
		int32 Priority = 0,
		const UPGXInteractionCondition* Condition = nullptr,
		UPARAM(meta = (Categories = "PGX.Interaction.Action")) FGameplayTag DefaultActionTag = FGameplayTag(),
		float HoldDurationSeconds = 0.0f);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult UnregisterTarget(FPGXInteractionHandle TargetHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult ValidateTarget(FPGXInteractionHandle TargetHandle) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult BeginInteraction(
		FPGXInteractionHandle TargetHandle,
		UPARAM(meta = (Categories = "PGX.Interaction.Action")) FGameplayTag ActionTag);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult BeginInteractionRequest(const FPGXInteractionActionRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult CompleteInteraction(FPGXInteractionHandle ActionHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult CancelInteraction(FPGXInteractionHandle ActionHandle);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	int32 CleanupResolvedInteractions();

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult EvaluateConditionTyped(const UPGXInteractionCondition* Condition, AActor* Interactor) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction")
	FPGXInteractionResult EvaluateConditionForTargetTyped(
		const UPGXInteractionCondition* Condition,
		AActor* Interactor,
		AActor* TargetActor,
		UPARAM(meta = (Categories = "PGX.Interaction.Action")) FGameplayTag ActionTag) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction|Query")
	FPGXInteractionQueryResult QueryBestTargetFromOwner(float MaxRange = -1.0f, bool bRequireInteractableInterface = true) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction|Query")
	FPGXInteractionQueryResult QueryBestTargetFromLocation(AActor* Interactor, FVector Origin, float MaxRange = -1.0f, bool bRequireInteractableInterface = true) const;

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction|Query")
	FPGXInteractionQueryResult UpdateFocus(float MaxRange = -1.0f, bool bRequireInteractableInterface = true);

	UFUNCTION(BlueprintCallable, Category = "PGX|Interaction|Prompt")
	FPGXInteractionQueryResult BuildPromptSnapshot(
		FPGXInteractionHandle TargetHandle,
		UPARAM(meta = (Categories = "PGX.Interaction.Action")) FGameplayTag ActionTag,
		float Distance = 0.0f) const;

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction")
	bool HasTarget(FPGXInteractionHandle TargetHandle) const;

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction")
	FPGXInteractionHandle GetFocusedTargetHandle() const { return FocusedTargetHandle; }

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction")
	int32 GetRegisteredTargetCount() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction")
	int32 GetActiveInteractionCount() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction")
	int32 GetInteractionRecordCount() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction")
	TArray<FPGXInteractableTarget> GetTargetsSnapshot() const;

	UFUNCTION(BlueprintPure, Category = "PGX|Interaction")
	TArray<FPGXInteractionRecord> GetInteractionRecordsSnapshot() const;

	// IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;

private:
	UFUNCTION()
	void HandleTargetActorDestroyed(AActor* DestroyedActor);

	void HandleHoldTimerExpired(FPGXInteractionHandle ActionHandle);
	void ClearHoldTimer(FPGXInteractionHandle ActionHandle);
	void CleanupComponentState(bool bBroadcastEvents);
	void EnforceResolvedHistoryLimit();
	bool HasMutationAuthority() const;
	bool HasSameWorldContext(const AActor* Interactor, const AActor* TargetActor) const;
	bool PassesSpatialChecks(const AActor* Interactor, const AActor* TargetActor, FVector Origin, double EffectiveRangeSq, double& OutDistanceSq, EPGXInteractionResultCode& OutFailCode) const;
	double GetCurrentTimeSeconds() const;
	void BroadcastLifecycleEvent(const FPGXInteractionRecord& Record, EPGXInteractionActionState EventState, AActor* Interactor, AActor* TargetActor, FGameplayTag TargetTag);
	void BroadcastFocusEvent(const FPGXInteractionPromptSnapshot& Snapshot);

	FPGXInteractableTarget* FindTargetMutable(FPGXInteractionHandle TargetHandle);
	const FPGXInteractableTarget* FindTarget(FPGXInteractionHandle TargetHandle) const;
	const FPGXInteractableTarget* FindTargetByActor(const AActor* TargetActor) const;
	FPGXInteractionRecord* FindRecordMutable(FPGXInteractionHandle ActionHandle);
	const FPGXInteractionRecord* FindRecord(FPGXInteractionHandle ActionHandle) const;
	bool IsRecordActive(const FPGXInteractionRecord& Record) const;

	UPROPERTY(Transient, Replicated)
	TArray<FPGXInteractableTarget> RegisteredTargets;

	UPROPERTY(Transient, Replicated)
	TArray<FPGXInteractionRecord> InteractionRecords;

	UPROPERTY(Transient)
	FPGXInteractionHandle FocusedTargetHandle;

	TMap<FPGXInteractionHandle, FTimerHandle> ActiveHoldTimers;
};

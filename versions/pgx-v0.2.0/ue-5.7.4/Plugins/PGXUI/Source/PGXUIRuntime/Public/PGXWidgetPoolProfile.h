// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Observability/PGXObservable.h"
#include "PGXWidgetPoolProfile.generated.h"

class UUserWidget;

/**
 * EN: Authored Widget Pool Profile Object DA. Declares the pool type identity,
 *     widget class binding, capacity policy, and reset/release policy.
 *
 * ES: Object DA autorada de Perfil de Pool de Widgets. Declara la identidad
 *     del tipo de pool, binding de clase de widget, politica de capacidad y reset/release.
 */
UCLASS(BlueprintType, meta = (DisplayName = "PGX Widget Pool Profile"))
class PGXUIRUNTIME_API UPGXWidgetPoolProfile : public UPrimaryDataAsset, public IPGXObservable
{
	GENERATED_BODY()

public:
	//~ Begin IPGXObservable
	virtual FPGXJsonValue ToJson() const override;
	virtual FPGXValidationResult FromJson(const FPGXJsonValue& Json) override;
	virtual FName GetSchemaVersion() const override;
	virtual FPGXSchemaDescriptor GetSchemaDescriptor() const override;
	//~ End IPGXObservable

	// ========================================================================
	// EN: Identity (validation: PoolTypeTag resolves under PGX.UI.WidgetPool.Type.*)
	// ES: Identidad
	// ========================================================================

	/** EN: Pool type tag — must resolve under `PGX.UI.WidgetPool.Type.*`. Authoring identity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Identity",
		meta = (Categories = "PGX.UI.WidgetPool.Type"))
	FGameplayTag PoolTypeTag;

	/** EN: Editor-friendly display name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Identity")
	FText DisplayName;

	// ========================================================================
	// EN: Widget binding (validation: WidgetClass present OR bIsAbstractPool)
	// ES: Binding del widget
	// ========================================================================

	/**
	 * EN: Soft reference to the UUserWidget subclass managed by this pool. May be null if bIsAbstractPool is true.
	 * ES: Soft reference a la clase UUserWidget gestionada. Puede ser null si bIsAbstractPool=true.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Widget")
	TSoftClassPtr<UUserWidget> WidgetClass;

	/**
	 * EN: When true, this is an abstract pool (e.g., a parent shape projects subclass). `WidgetClass`
	 *     may be null in this case; concrete child profiles bind real classes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Widget")
	bool bIsAbstractPool = false;

	// ========================================================================
	// EN: Capacity policy
	// ES: Politica de capacidad
	// ========================================================================

	/** EN: Initial pool capacity at subsystem warm-up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Capacity",
		meta = (ClampMin = "0", ClampMax = "1024"))
	int32 InitialCapacity = 16;

	/** EN: Maximum capacity (hard cap). When pool is full, AcquireWidget returns PoolExhausted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Capacity",
		meta = (ClampMin = "1", ClampMax = "4096"))
	int32 MaxCapacity = 64;

	// ========================================================================
	// EN: Reset / release validator policy (validation: explicit by the documented validation rules)
	// ES: Politica de reset y release
	// ========================================================================

	/** EN: When true, released entries clear cached widget state before returning to the available pool. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Reset")
	bool bResetOnRelease = true;

	/** EN: Maximum number of reuses for a single pooled instance before forced re-creation. 0 = unlimited. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PGX|UI|Reset",
		meta = (ClampMin = "0", ClampMax = "10000"))
	int32 MaxReuseCount = 0;
};

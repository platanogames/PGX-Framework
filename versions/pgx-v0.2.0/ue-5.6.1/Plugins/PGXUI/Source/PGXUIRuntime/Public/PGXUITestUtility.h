// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PGXUITestUtility.generated.h"

class UPGXScreenDefinition;
class UPGXNotificationProfile;
class UPGXWidgetPoolProfile;

/**
 * EN: Validation and diagnostic test utility for PGXUI DataAssets, tag boundaries, and settings.
 *     Uses the shared bool + OutIssues contract for runtime and automation callers.
 *
 * ES: Utilidad de validacion y diagnostico para DataAssets, limites de tags y settings de PGXUI.
 */
UCLASS()
class PGXUIRUNTIME_API UPGXUITestUtility : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Test")
	static bool ValidateScreenDefinition(const UPGXScreenDefinition* Definition, TArray<FString>& OutIssues);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Test")
	static bool ValidateNotificationProfile(const UPGXNotificationProfile* Profile, TArray<FString>& OutIssues);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Test")
	static bool ValidateWidgetPoolProfile(const UPGXWidgetPoolProfile* Profile, TArray<FString>& OutIssues);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Test")
	static bool ValidateTagInNamespace(FGameplayTag Tag, FGameplayTag NamespaceRoot, TArray<FString>& OutIssues);

	UFUNCTION(BlueprintCallable, Category = "PGX|UI|Test")
	static bool ValidateSettingsAccessor(TArray<FString>& OutIssues);

private:
	static void RecordResult(TArray<FString>& OutIssues, const FString& TestName, bool bPassed, const FString& Details = TEXT(""));
};

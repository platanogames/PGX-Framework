// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXNotificationProfile.h"
#include "PGXUIJsonHelpers.h"

FPGXJsonValue UPGXNotificationProfile::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("CategoryTag"), CategoryTag.IsValid() ? CategoryTag.ToString() : FString());
	DataObj->SetStringField(TEXT("DisplayName"), DisplayName.ToString());
	DataObj->SetStringField(TEXT("PriorityTag"), PriorityTag.IsValid() ? PriorityTag.ToString() : FString());
	DataObj->SetNumberField(TEXT("PriorityNumeric"), static_cast<double>(PriorityNumeric));
	DataObj->SetNumberField(TEXT("DefaultDisplayTimeSeconds"), static_cast<double>(DefaultDisplayTimeSeconds));
	DataObj->SetBoolField(TEXT("bAllowCoalescing"), bAllowCoalescing);
	DataObj->SetNumberField(TEXT("MaxQueueDepth"), static_cast<double>(MaxQueueDepth));
	DataObj->SetBoolField(TEXT("bDismissOnHide"), bDismissOnHide);

	const TSharedPtr<FJsonObject> RootObj = PGXUIJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj);
	return PGXUIJsonHelpers::SerializeEnvelope(RootObj);
}

FPGXValidationResult UPGXNotificationProfile::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXUIJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	FGameplayTag NewCategoryTag = CategoryTag;
	FText NewDisplayName = DisplayName;
	FGameplayTag NewPriorityTag = PriorityTag;
	int32 NewPriorityNumeric = PriorityNumeric;
	float NewDisplayTime = DefaultDisplayTimeSeconds;
	bool bNewAllowCoalescing = bAllowCoalescing;
	int32 NewMaxQueueDepth = MaxQueueDepth;
	bool bNewDismissOnHide = bDismissOnHide;

	PGXUIJsonHelpers::ReadOptionalTag(DataObj, TEXT("CategoryTag"), NewCategoryTag, Validation);
	PGXUIJsonHelpers::ReadOptionalText(DataObj, TEXT("DisplayName"), NewDisplayName, Validation);
	PGXUIJsonHelpers::ReadOptionalTag(DataObj, TEXT("PriorityTag"), NewPriorityTag, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("PriorityNumeric"), 0, 100, NewPriorityNumeric, Validation);
	PGXUIJsonHelpers::ReadFiniteFloat(DataObj, TEXT("DefaultDisplayTimeSeconds"), 0.0f, 60.0f, NewDisplayTime, Validation);
	PGXUIJsonHelpers::ReadBool(DataObj, TEXT("bAllowCoalescing"), bNewAllowCoalescing, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("MaxQueueDepth"), 0, 32, NewMaxQueueDepth, Validation);
	PGXUIJsonHelpers::ReadBool(DataObj, TEXT("bDismissOnHide"), bNewDismissOnHide, Validation);

	if (Validation.bValid)
	{
		CategoryTag = NewCategoryTag;
		DisplayName = NewDisplayName;
		PriorityTag = NewPriorityTag;
		PriorityNumeric = NewPriorityNumeric;
		DefaultDisplayTimeSeconds = NewDisplayTime;
		bAllowCoalescing = bNewAllowCoalescing;
		MaxQueueDepth = NewMaxQueueDepth;
		bDismissOnHide = bNewDismissOnHide;
	}

	return Validation;
}

FName UPGXNotificationProfile::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXNotificationProfile::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

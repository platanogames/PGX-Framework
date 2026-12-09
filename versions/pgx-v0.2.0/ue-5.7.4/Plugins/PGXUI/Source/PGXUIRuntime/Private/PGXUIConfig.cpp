// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXUIConfig.h"
#include "PGXUIJsonHelpers.h"

FPGXJsonValue UPGXUIConfig::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetNumberField(TEXT("DefaultTransitionDuration"), static_cast<double>(DefaultTransitionDuration));
	DataObj->SetNumberField(TEXT("MaxScreenStackDepth"), static_cast<double>(MaxScreenStackDepth));
	DataObj->SetBoolField(TEXT("bShowLoadingScreenOnLevelChange"), bShowLoadingScreenOnLevelChange);
	DataObj->SetNumberField(TEXT("NotificationDisplayTime"), static_cast<double>(NotificationDisplayTime));
	DataObj->SetNumberField(TEXT("WidgetPoolInitialSize"), static_cast<double>(WidgetPoolInitialSize));
	DataObj->SetNumberField(TEXT("WidgetPoolMaxCapacity"), static_cast<double>(WidgetPoolMaxCapacity));

	const TSharedPtr<FJsonObject> RootObj = PGXUIJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj);
	return PGXUIJsonHelpers::SerializeEnvelope(RootObj);
}

FPGXValidationResult UPGXUIConfig::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXUIJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	float NewTransition = DefaultTransitionDuration;
	int32 NewMaxDepth = MaxScreenStackDepth;
	bool bNewLoading = bShowLoadingScreenOnLevelChange;
	float NewNotifTime = NotificationDisplayTime;
	int32 NewPoolInitial = WidgetPoolInitialSize;
	int32 NewPoolMax = WidgetPoolMaxCapacity;

	PGXUIJsonHelpers::ReadFiniteFloat(DataObj, TEXT("DefaultTransitionDuration"), 0.0f, 300.0f, NewTransition, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("MaxScreenStackDepth"), 1, 32, NewMaxDepth, Validation);
	PGXUIJsonHelpers::ReadBool(DataObj, TEXT("bShowLoadingScreenOnLevelChange"), bNewLoading, Validation);
	PGXUIJsonHelpers::ReadFiniteFloat(DataObj, TEXT("NotificationDisplayTime"), 0.5f, 3600.0f, NewNotifTime, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("WidgetPoolInitialSize"), 0, 4096, NewPoolInitial, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("WidgetPoolMaxCapacity"), 1, 4096, NewPoolMax, Validation);

	if (Validation.bValid)
	{
		DefaultTransitionDuration = NewTransition;
		MaxScreenStackDepth = NewMaxDepth;
		bShowLoadingScreenOnLevelChange = bNewLoading;
		NotificationDisplayTime = NewNotifTime;
		WidgetPoolInitialSize = NewPoolInitial;
		WidgetPoolMaxCapacity = NewPoolMax;
	}

	return Validation;
}

FName UPGXUIConfig::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXUIConfig::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

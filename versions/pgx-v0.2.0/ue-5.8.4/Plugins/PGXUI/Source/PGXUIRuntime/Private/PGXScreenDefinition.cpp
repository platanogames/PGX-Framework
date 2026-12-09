// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXScreenDefinition.h"
#include "PGXUIJsonHelpers.h"

FPGXJsonValue UPGXScreenDefinition::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("ScreenTag"), ScreenTag.IsValid() ? ScreenTag.ToString() : FString());
	DataObj->SetStringField(TEXT("DisplayName"), DisplayName.ToString());
	const FSoftObjectPath WidgetPath = WidgetClass.ToSoftObjectPath();
	DataObj->SetStringField(TEXT("WidgetClass"), WidgetPath.IsNull() ? FString() : WidgetPath.ToString());
	DataObj->SetStringField(TEXT("LayerTag"), LayerTag.IsValid() ? LayerTag.ToString() : FString());
	DataObj->SetNumberField(TEXT("LayerOrder"), static_cast<double>(LayerOrder));
	DataObj->SetStringField(TEXT("TransitionProfileTag"), TransitionProfileTag.IsValid() ? TransitionProfileTag.ToString() : FString());
	DataObj->SetBoolField(TEXT("bIsModal"), bIsModal);
	DataObj->SetBoolField(TEXT("bPausesGameplay"), bPausesGameplay);

	const TSharedPtr<FJsonObject> RootObj = PGXUIJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj);
	return PGXUIJsonHelpers::SerializeEnvelope(RootObj);
}

FPGXValidationResult UPGXScreenDefinition::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXUIJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	FGameplayTag NewScreenTag = ScreenTag;
	FText NewDisplayName = DisplayName;
	FSoftObjectPath NewWidgetPath = WidgetClass.ToSoftObjectPath();
	FGameplayTag NewLayerTag = LayerTag;
	int32 NewLayerOrder = LayerOrder;
	FGameplayTag NewTransitionTag = TransitionProfileTag;
	bool bNewIsModal = bIsModal;
	bool bNewPausesGameplay = bPausesGameplay;

	PGXUIJsonHelpers::ReadOptionalTag(DataObj, TEXT("ScreenTag"), NewScreenTag, Validation);
	PGXUIJsonHelpers::ReadOptionalText(DataObj, TEXT("DisplayName"), NewDisplayName, Validation);
	PGXUIJsonHelpers::ReadOptionalSoftPath(DataObj, TEXT("WidgetClass"), NewWidgetPath, Validation);
	PGXUIJsonHelpers::ReadOptionalTag(DataObj, TEXT("LayerTag"), NewLayerTag, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("LayerOrder"), 0, 100, NewLayerOrder, Validation);
	PGXUIJsonHelpers::ReadOptionalTag(DataObj, TEXT("TransitionProfileTag"), NewTransitionTag, Validation);
	PGXUIJsonHelpers::ReadBool(DataObj, TEXT("bIsModal"), bNewIsModal, Validation);
	PGXUIJsonHelpers::ReadBool(DataObj, TEXT("bPausesGameplay"), bNewPausesGameplay, Validation);

	if (Validation.bValid)
	{
		ScreenTag = NewScreenTag;
		DisplayName = NewDisplayName;
		WidgetClass = TSoftClassPtr<UUserWidget>(NewWidgetPath);
		LayerTag = NewLayerTag;
		LayerOrder = NewLayerOrder;
		TransitionProfileTag = NewTransitionTag;
		bIsModal = bNewIsModal;
		bPausesGameplay = bNewPausesGameplay;
	}

	return Validation;
}

FName UPGXScreenDefinition::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXScreenDefinition::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

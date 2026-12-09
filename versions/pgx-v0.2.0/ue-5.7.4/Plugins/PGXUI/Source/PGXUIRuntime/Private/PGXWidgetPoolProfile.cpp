// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXWidgetPoolProfile.h"
#include "PGXUIJsonHelpers.h"

FPGXJsonValue UPGXWidgetPoolProfile::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("PoolTypeTag"), PoolTypeTag.IsValid() ? PoolTypeTag.ToString() : FString());
	DataObj->SetStringField(TEXT("DisplayName"), DisplayName.ToString());
	const FSoftObjectPath WidgetPath = WidgetClass.ToSoftObjectPath();
	DataObj->SetStringField(TEXT("WidgetClass"), WidgetPath.IsNull() ? FString() : WidgetPath.ToString());
	DataObj->SetBoolField(TEXT("bIsAbstractPool"), bIsAbstractPool);
	DataObj->SetNumberField(TEXT("InitialCapacity"), static_cast<double>(InitialCapacity));
	DataObj->SetNumberField(TEXT("MaxCapacity"), static_cast<double>(MaxCapacity));
	DataObj->SetBoolField(TEXT("bResetOnRelease"), bResetOnRelease);
	DataObj->SetNumberField(TEXT("MaxReuseCount"), static_cast<double>(MaxReuseCount));

	const TSharedPtr<FJsonObject> RootObj = PGXUIJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj);
	return PGXUIJsonHelpers::SerializeEnvelope(RootObj);
}

FPGXValidationResult UPGXWidgetPoolProfile::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXUIJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	FGameplayTag NewPoolTypeTag = PoolTypeTag;
	FText NewDisplayName = DisplayName;
	FSoftObjectPath NewWidgetPath = WidgetClass.ToSoftObjectPath();
	bool bNewIsAbstract = bIsAbstractPool;
	int32 NewInitial = InitialCapacity;
	int32 NewMax = MaxCapacity;
	bool bNewReset = bResetOnRelease;
	int32 NewMaxReuse = MaxReuseCount;

	PGXUIJsonHelpers::ReadOptionalTag(DataObj, TEXT("PoolTypeTag"), NewPoolTypeTag, Validation);
	PGXUIJsonHelpers::ReadOptionalText(DataObj, TEXT("DisplayName"), NewDisplayName, Validation);
	PGXUIJsonHelpers::ReadOptionalSoftPath(DataObj, TEXT("WidgetClass"), NewWidgetPath, Validation);
	PGXUIJsonHelpers::ReadBool(DataObj, TEXT("bIsAbstractPool"), bNewIsAbstract, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("InitialCapacity"), 0, 1024, NewInitial, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("MaxCapacity"), 1, 4096, NewMax, Validation);
	PGXUIJsonHelpers::ReadBool(DataObj, TEXT("bResetOnRelease"), bNewReset, Validation);
	PGXUIJsonHelpers::ReadIntRange(DataObj, TEXT("MaxReuseCount"), 0, 10000, NewMaxReuse, Validation);

	if (Validation.bValid && NewInitial > NewMax)
	{
		Validation.AddError(TEXT("InvalidCapacityRange"), TEXT("data.InitialCapacity"),
			NSLOCTEXT("PGXWidgetPoolProfile", "InvalidCapRange", "InitialCapacity cannot exceed MaxCapacity"));
	}

	if (Validation.bValid)
	{
		PoolTypeTag = NewPoolTypeTag;
		DisplayName = NewDisplayName;
		WidgetClass = TSoftClassPtr<UUserWidget>(NewWidgetPath);
		bIsAbstractPool = bNewIsAbstract;
		InitialCapacity = NewInitial;
		MaxCapacity = NewMax;
		bResetOnRelease = bNewReset;
		MaxReuseCount = NewMaxReuse;
	}

	return Validation;
}

FName UPGXWidgetPoolProfile::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXWidgetPoolProfile::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

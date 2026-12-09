// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentConfig.h"

#include "Observability/PGXCoreObservability.h"
#include "PGXEnvironmentJsonHelpers.h"
#include "PGXEnvironmentTickProfile.h"
#include "PGXEnvironmentVariable.h"
#include "PGXEnvironmentZoneDefinition.h"

namespace
{
	template <typename TAsset>
	bool ReadSoftAssetArray(
		const TSharedPtr<FJsonObject>& DataObj,
		const TCHAR* Field,
		TArray<TSoftObjectPtr<TAsset>>& OutArray,
		FPGXValidationResult& Validation)
	{
		if (!DataObj->HasField(Field))
		{
			return true;
		}
		const TArray<TSharedPtr<FJsonValue>>* ArrPtr = nullptr;
		if (!DataObj->TryGetArrayField(Field, ArrPtr) || !ArrPtr)
		{
			Validation.AddError(TEXT("InvalidArray"), FString::Printf(TEXT("data.%s"), Field),
				FText::Format(NSLOCTEXT("PGXEnvConfig", "InvalidArr", "Field '{0}' must be an array"), FText::FromString(Field)));
			return false;
		}

		OutArray.Reset();
		for (int32 Idx = 0; Idx < ArrPtr->Num(); ++Idx)
		{
			FString PathStr;
			if (!(*ArrPtr)[Idx].IsValid() || !(*ArrPtr)[Idx]->TryGetString(PathStr))
			{
				Validation.AddError(TEXT("InvalidString"), FString::Printf(TEXT("data.%s[%d]"), Field, Idx),
					NSLOCTEXT("PGXEnvConfig", "BadArrItem", "Array element must be a path string"));
				return false;
			}
			FSoftObjectPath ParsedPath;
			if (!PGXEnvironmentJsonHelpers::ParseSoftObjectPathValue(
				PathStr, FString::Printf(TEXT("data.%s[%d]"), Field, Idx), ParsedPath, Validation))
			{
				return false;
			}
			OutArray.Add(TSoftObjectPtr<TAsset>(ParsedPath));
		}
		return true;
	}
}

FPGXJsonValue UPGXEnvironmentConfig::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();

	TArray<TSharedPtr<FJsonValue>> VarArr;
	VarArr.Reserve(Variables.Num());
	for (const TSoftObjectPtr<UPGXEnvironmentVariable>& Var : Variables)
	{
		VarArr.Add(MakeShared<FJsonValueString>(Var.ToSoftObjectPath().ToString()));
	}
	DataObj->SetArrayField(TEXT("Variables"), VarArr);

	TArray<TSharedPtr<FJsonValue>> ZoneArr;
	ZoneArr.Reserve(ZoneDefinitions.Num());
	for (const TSoftObjectPtr<UPGXEnvironmentZoneDefinition>& Zone : ZoneDefinitions)
	{
		ZoneArr.Add(MakeShared<FJsonValueString>(Zone.ToSoftObjectPath().ToString()));
	}
	DataObj->SetArrayField(TEXT("ZoneDefinitions"), ZoneArr);

	DataObj->SetStringField(TEXT("DefaultTickProfile"), DefaultTickProfile.ToSoftObjectPath().ToString());

	return PGXEnvironmentJsonHelpers::SerializeEnvelope(
		PGXEnvironmentJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj));
}

FPGXValidationResult UPGXEnvironmentConfig::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXEnvironmentJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	TArray<TSoftObjectPtr<UPGXEnvironmentVariable>> NewVariables = Variables;
	TArray<TSoftObjectPtr<UPGXEnvironmentZoneDefinition>> NewZones = ZoneDefinitions;
	FSoftObjectPath NewTickPath = DefaultTickProfile.ToSoftObjectPath();

	ReadSoftAssetArray(DataObj, TEXT("Variables"), NewVariables, Validation);
	ReadSoftAssetArray(DataObj, TEXT("ZoneDefinitions"), NewZones, Validation);
	PGXEnvironmentJsonHelpers::ReadOptionalSoftPath(DataObj, TEXT("DefaultTickProfile"), NewTickPath, Validation);

	if (Validation.bValid)
	{
		Variables = MoveTemp(NewVariables);
		ZoneDefinitions = MoveTemp(NewZones);
		DefaultTickProfile = TSoftObjectPtr<UPGXEnvironmentTickProfile>(NewTickPath);
	}

	return Validation;
}

FName UPGXEnvironmentConfig::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXEnvironmentConfig::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

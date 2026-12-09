// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentSettings.h"

#include "Observability/PGXCoreObservability.h"
#include "PGXEnvironmentConfig.h"
#include "PGXEnvironmentJsonHelpers.h"

FPGXJsonValue UPGXEnvironmentSettings::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("ActiveConfig"), ActiveConfig.ToSoftObjectPath().ToString());
	DataObj->SetBoolField(TEXT("bVerboseEnvironmentDebug"), bVerboseEnvironmentDebug);
	return PGXEnvironmentJsonHelpers::SerializeEnvelope(
		PGXEnvironmentJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj));
}

FPGXValidationResult UPGXEnvironmentSettings::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXEnvironmentJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	FSoftObjectPath NewConfigPath = ActiveConfig.ToSoftObjectPath();
	bool bNewVerbose = bVerboseEnvironmentDebug;

	PGXEnvironmentJsonHelpers::ReadOptionalSoftPath(DataObj, TEXT("ActiveConfig"), NewConfigPath, Validation);
	PGXEnvironmentJsonHelpers::ReadBool(DataObj, TEXT("bVerboseEnvironmentDebug"), bNewVerbose, Validation);

	if (Validation.bValid)
	{
		ActiveConfig = TSoftObjectPtr<UPGXEnvironmentConfig>(NewConfigPath);
		bVerboseEnvironmentDebug = bNewVerbose;
	}

	return Validation;
}

FName UPGXEnvironmentSettings::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXEnvironmentSettings::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

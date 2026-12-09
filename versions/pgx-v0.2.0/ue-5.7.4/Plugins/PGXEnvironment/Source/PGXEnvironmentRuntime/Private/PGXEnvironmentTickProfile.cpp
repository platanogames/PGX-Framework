// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentTickProfile.h"

#include "Observability/PGXCoreObservability.h"
#include "PGXEnvironmentJsonHelpers.h"

FPGXJsonValue UPGXEnvironmentTickProfile::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetNumberField(TEXT("ActiveTickHz"), static_cast<double>(ActiveTickHz));
	DataObj->SetNumberField(TEXT("DormantTickHz"), static_cast<double>(DormantTickHz));
	DataObj->SetNumberField(TEXT("DormancyAfterSeconds"), static_cast<double>(DormancyAfterSeconds));
	DataObj->SetNumberField(TEXT("MaxCatchUpSeconds"), static_cast<double>(MaxCatchUpSeconds));

	return PGXEnvironmentJsonHelpers::SerializeEnvelope(
		PGXEnvironmentJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj));
}

FPGXValidationResult UPGXEnvironmentTickProfile::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXEnvironmentJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	float NewActiveHz = ActiveTickHz;
	float NewDormantHz = DormantTickHz;
	float NewDormancySec = DormancyAfterSeconds;
	float NewCatchUpSec = MaxCatchUpSeconds;

	PGXEnvironmentJsonHelpers::ReadFiniteFloat(DataObj, TEXT("ActiveTickHz"), 0.1, 120.0, NewActiveHz, Validation);
	PGXEnvironmentJsonHelpers::ReadFiniteFloat(DataObj, TEXT("DormantTickHz"), 0.0, 120.0, NewDormantHz, Validation);
	PGXEnvironmentJsonHelpers::ReadFiniteFloat(DataObj, TEXT("DormancyAfterSeconds"), 0.0, 3600.0, NewDormancySec, Validation);
	PGXEnvironmentJsonHelpers::ReadFiniteFloat(DataObj, TEXT("MaxCatchUpSeconds"), 0.0, 60.0, NewCatchUpSec, Validation);

	if (Validation.bValid)
	{
		ActiveTickHz = NewActiveHz;
		DormantTickHz = NewDormantHz;
		DormancyAfterSeconds = NewDormancySec;
		MaxCatchUpSeconds = NewCatchUpSec;
	}

	return Validation;
}

FName UPGXEnvironmentTickProfile::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXEnvironmentTickProfile::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

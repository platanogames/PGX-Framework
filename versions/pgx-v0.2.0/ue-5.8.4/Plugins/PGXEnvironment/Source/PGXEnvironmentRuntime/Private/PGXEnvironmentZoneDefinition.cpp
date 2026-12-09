// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentZoneDefinition.h"

#include "Observability/PGXCoreObservability.h"
#include "PGXEnvironmentJsonHelpers.h"
#include "PGXEnvironmentVariable.h"

FPGXJsonValue UPGXEnvironmentZoneDefinition::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("ZoneTag"), ZoneTag.IsValid() ? ZoneTag.ToString() : FString());
	DataObj->SetNumberField(TEXT("DefaultSeverity"), static_cast<int32>(DefaultSeverity));

	TArray<TSharedPtr<FJsonValue>> SeedArray;
	SeedArray.Reserve(VariableSeeds.Num());
	for (const FPGXEnvironmentVariableSeed& Seed : VariableSeeds)
	{
		TSharedRef<FJsonObject> SeedObj = MakeShared<FJsonObject>();
		SeedObj->SetStringField(TEXT("Variable"), Seed.Variable.ToSoftObjectPath().ToString());
		SeedObj->SetNumberField(TEXT("InitialValueOverride"), static_cast<double>(Seed.InitialValueOverride));
		SeedObj->SetBoolField(TEXT("bUseInitialValueOverride"), Seed.bUseInitialValueOverride);
		SeedArray.Add(MakeShared<FJsonValueObject>(SeedObj));
	}
	DataObj->SetArrayField(TEXT("VariableSeeds"), SeedArray);

	return PGXEnvironmentJsonHelpers::SerializeEnvelope(
		PGXEnvironmentJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj));
}

FPGXValidationResult UPGXEnvironmentZoneDefinition::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXEnvironmentJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	FGameplayTag NewZoneTag = ZoneTag;
	int32 NewDefaultSeverityInt = static_cast<int32>(DefaultSeverity);
	TArray<FPGXEnvironmentVariableSeed> NewSeeds = VariableSeeds;

	PGXEnvironmentJsonHelpers::ReadOptionalTag(DataObj, TEXT("ZoneTag"), NewZoneTag, Validation);
	PGXEnvironmentJsonHelpers::ReadIntRange(
		DataObj, TEXT("DefaultSeverity"), 0, static_cast<int32>(EPGXEnvironmentSeverity::Critical), NewDefaultSeverityInt, Validation);

	if (DataObj->HasField(TEXT("VariableSeeds")))
	{
		const TArray<TSharedPtr<FJsonValue>>* SeedArrayPtr = nullptr;
		if (!DataObj->TryGetArrayField(TEXT("VariableSeeds"), SeedArrayPtr) || !SeedArrayPtr)
		{
			Validation.AddError(TEXT("InvalidArray"), TEXT("data.VariableSeeds"),
				NSLOCTEXT("PGXEnvZone", "BadSeeds", "VariableSeeds must be an array"));
		}
		else
		{
			NewSeeds.Reset();
			constexpr double HugeLimit = 1e9;
			for (int32 Idx = 0; Idx < SeedArrayPtr->Num(); ++Idx)
			{
				const TSharedPtr<FJsonValue>& Elem = (*SeedArrayPtr)[Idx];
				const TSharedPtr<FJsonObject>* SeedObjPtr = nullptr;
				if (!Elem.IsValid() || !Elem->TryGetObject(SeedObjPtr) || !SeedObjPtr || !(*SeedObjPtr).IsValid())
				{
					Validation.AddError(TEXT("InvalidSeedEntry"), FString::Printf(TEXT("data.VariableSeeds[%d]"), Idx),
						NSLOCTEXT("PGXEnvZone", "BadSeedObj", "VariableSeed entry must be an object"));
					continue;
				}
				const TSharedPtr<FJsonObject>& SeedObj = *SeedObjPtr;
				FPGXEnvironmentVariableSeed ParsedSeed;
				FSoftObjectPath VarPath;
				if (PGXEnvironmentJsonHelpers::ReadOptionalSoftPath(SeedObj, TEXT("Variable"), VarPath, Validation))
				{
					ParsedSeed.Variable = TSoftObjectPtr<UPGXEnvironmentVariable>(VarPath);
				}
				PGXEnvironmentJsonHelpers::ReadFiniteFloat(
					SeedObj, TEXT("InitialValueOverride"), -HugeLimit, HugeLimit, ParsedSeed.InitialValueOverride, Validation);
				PGXEnvironmentJsonHelpers::ReadBool(
					SeedObj, TEXT("bUseInitialValueOverride"), ParsedSeed.bUseInitialValueOverride, Validation);
				NewSeeds.Add(ParsedSeed);
			}
		}
	}

	if (Validation.bValid)
	{
		ZoneTag = NewZoneTag;
		DefaultSeverity = static_cast<EPGXEnvironmentSeverity>(NewDefaultSeverityInt);
		VariableSeeds = MoveTemp(NewSeeds);
	}

	return Validation;
}

FName UPGXEnvironmentZoneDefinition::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXEnvironmentZoneDefinition::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

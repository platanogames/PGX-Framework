// Copyright PGX Framework. All Rights Reserved.

#include "PGXEnvironmentVariable.h"

#include "Observability/PGXCoreObservability.h"
#include "PGXEnvironmentJsonHelpers.h"

FPGXJsonValue UPGXEnvironmentVariable::ToJson() const
{
	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("VariableTag"), VariableTag.IsValid() ? VariableTag.ToString() : FString());
	DataObj->SetNumberField(TEXT("Kind"), static_cast<int32>(Kind));
	DataObj->SetStringField(TEXT("DisplayUnit"), DisplayUnit);
	DataObj->SetNumberField(TEXT("InitialValue"), static_cast<double>(InitialValue));
	DataObj->SetNumberField(TEXT("ClampMin"), static_cast<double>(ClampMin));
	DataObj->SetNumberField(TEXT("ClampMax"), static_cast<double>(ClampMax));

	TArray<TSharedPtr<FJsonValue>> BandArray;
	BandArray.Reserve(ThresholdBands.Num());
	for (const FPGXEnvironmentThresholdBand& Band : ThresholdBands)
	{
		TSharedRef<FJsonObject> BandObj = MakeShared<FJsonObject>();
		BandObj->SetNumberField(TEXT("Severity"), static_cast<int32>(Band.Severity));
		BandObj->SetNumberField(TEXT("LowerBoundInclusive"), static_cast<double>(Band.LowerBoundInclusive));
		BandObj->SetNumberField(TEXT("UpperBoundExclusive"), static_cast<double>(Band.UpperBoundExclusive));
		BandArray.Add(MakeShared<FJsonValueObject>(BandObj));
	}
	DataObj->SetArrayField(TEXT("ThresholdBands"), BandArray);

	return PGXEnvironmentJsonHelpers::SerializeEnvelope(
		PGXEnvironmentJsonHelpers::MakeEnvelope(this, GetSchemaVersion(), DataObj));
}

FPGXValidationResult UPGXEnvironmentVariable::FromJson(const FPGXJsonValue& Json)
{
	TSharedPtr<FJsonObject> DataObj;
	FPGXValidationResult Validation = PGXEnvironmentJsonHelpers::ValidateAndExtractData(this, Json, GetSchemaVersion(), DataObj);
	if (!Validation.bValid || !DataObj.IsValid())
	{
		return Validation;
	}

	FGameplayTag NewTag = VariableTag;
	int32 NewKindInt = static_cast<int32>(Kind);
	FString NewDisplayUnit = DisplayUnit;
	float NewInitial = InitialValue;
	float NewClampMin = ClampMin;
	float NewClampMax = ClampMax;
	TArray<FPGXEnvironmentThresholdBand> NewBands = ThresholdBands;

	constexpr double HugeLimit = 1e9;
	PGXEnvironmentJsonHelpers::ReadOptionalTag(DataObj, TEXT("VariableTag"), NewTag, Validation);
	PGXEnvironmentJsonHelpers::ReadIntRange(DataObj, TEXT("Kind"), 0, static_cast<int32>(EPGXEnvironmentVariableKind::Boolean), NewKindInt, Validation);
	PGXEnvironmentJsonHelpers::ReadOptionalString(DataObj, TEXT("DisplayUnit"), NewDisplayUnit, Validation);
	PGXEnvironmentJsonHelpers::ReadFiniteFloat(DataObj, TEXT("InitialValue"), -HugeLimit, HugeLimit, NewInitial, Validation);
	PGXEnvironmentJsonHelpers::ReadFiniteFloat(DataObj, TEXT("ClampMin"), -HugeLimit, HugeLimit, NewClampMin, Validation);
	PGXEnvironmentJsonHelpers::ReadFiniteFloat(DataObj, TEXT("ClampMax"), -HugeLimit, HugeLimit, NewClampMax, Validation);

	if (DataObj->HasField(TEXT("ThresholdBands")))
	{
		const TArray<TSharedPtr<FJsonValue>>* BandArrayPtr = nullptr;
		if (!DataObj->TryGetArrayField(TEXT("ThresholdBands"), BandArrayPtr) || !BandArrayPtr)
		{
			Validation.AddError(TEXT("InvalidArray"), TEXT("data.ThresholdBands"),
				NSLOCTEXT("PGXEnvVar", "BadBands", "ThresholdBands must be an array"));
		}
		else
		{
			NewBands.Reset();
			for (int32 Idx = 0; Idx < BandArrayPtr->Num(); ++Idx)
			{
				const TSharedPtr<FJsonValue>& Elem = (*BandArrayPtr)[Idx];
				const TSharedPtr<FJsonObject>* BandObjPtr = nullptr;
				if (!Elem.IsValid() || !Elem->TryGetObject(BandObjPtr) || !BandObjPtr || !(*BandObjPtr).IsValid())
				{
					Validation.AddError(TEXT("InvalidBandEntry"), FString::Printf(TEXT("data.ThresholdBands[%d]"), Idx),
						NSLOCTEXT("PGXEnvVar", "BadBandObj", "ThresholdBand entry must be an object"));
					continue;
				}
				const TSharedPtr<FJsonObject>& BandObj = *BandObjPtr;
				FPGXEnvironmentThresholdBand ParsedBand;
				int32 SevInt = 0;
				if (PGXEnvironmentJsonHelpers::ReadIntRange(BandObj, TEXT("Severity"), 0, static_cast<int32>(EPGXEnvironmentSeverity::Critical), SevInt, Validation))
				{
					ParsedBand.Severity = static_cast<EPGXEnvironmentSeverity>(SevInt);
				}
				PGXEnvironmentJsonHelpers::ReadFiniteFloat(BandObj, TEXT("LowerBoundInclusive"), -HugeLimit, HugeLimit, ParsedBand.LowerBoundInclusive, Validation);
				PGXEnvironmentJsonHelpers::ReadFiniteFloat(BandObj, TEXT("UpperBoundExclusive"), -HugeLimit, HugeLimit, ParsedBand.UpperBoundExclusive, Validation);
				if (ParsedBand.LowerBoundInclusive >= ParsedBand.UpperBoundExclusive)
				{
					Validation.AddError(TEXT("InvalidThresholdBand"), FString::Printf(TEXT("data.ThresholdBands[%d]"), Idx),
						NSLOCTEXT("PGXEnvVar", "BadBandRange", "LowerBoundInclusive must be < UpperBoundExclusive"));
				}
				NewBands.Add(ParsedBand);
			}
		}
	}

	if (Validation.bValid && NewClampMin > NewClampMax)
	{
		Validation.AddError(TEXT("InvalidClampRange"), TEXT("data.ClampMin"),
			NSLOCTEXT("PGXEnvVar", "BadClamp", "ClampMin cannot exceed ClampMax"));
	}

	if (Validation.bValid)
	{
		VariableTag = NewTag;
		Kind = static_cast<EPGXEnvironmentVariableKind>(NewKindInt);
		DisplayUnit = MoveTemp(NewDisplayUnit);
		InitialValue = NewInitial;
		ClampMin = NewClampMin;
		ClampMax = NewClampMax;
		ThresholdBands = MoveTemp(NewBands);
	}

	return Validation;
}

FName UPGXEnvironmentVariable::GetSchemaVersion() const
{
	return TEXT("1.0");
}

FPGXSchemaDescriptor UPGXEnvironmentVariable::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}

// Copyright PGX Framework. All Rights Reserved.

#include "PGXCraftingTypes.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GameplayTagsManager.h"
#include "PGXCraftingObservability.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FPGXCraftJobHandle FPGXCraftJobHandle::NewHandle()
{
	FPGXCraftJobHandle Handle;
	Handle.Id = FGuid::NewGuid();
	return Handle;
}

bool FPGXCraftingRecipeDefinition::IsValid() const
{
	if (!RecipeTag.IsValid()
		|| Outputs.Num() <= 0
		|| !FMath::IsFinite(CraftDurationSeconds)
		|| CraftDurationSeconds < 0.0f)
	{
		return false;
	}

	TSet<FGameplayTag> SeenInputs;
	SeenInputs.Reserve(Inputs.Num());
	for (const FPGXCraftingResourceQuantity& Input : Inputs)
	{
		if (!Input.IsValid() || SeenInputs.Contains(Input.ResourceTag))
		{
			return false;
		}
		SeenInputs.Add(Input.ResourceTag);
	}

	TSet<FGameplayTag> SeenOutputs;
	SeenOutputs.Reserve(Outputs.Num());
	for (const FPGXCraftingResourceQuantity& Output : Outputs)
	{
		if (!Output.IsValid() || SeenOutputs.Contains(Output.ResourceTag))
		{
			return false;
		}
		SeenOutputs.Add(Output.ResourceTag);
	}

	return true;
}

bool FPGXCraftingRecipeDefinition::CanScaleByQuantity(int32 BatchQuantity) const
{
	if (BatchQuantity <= 0 || !IsValid())
	{
		return false;
	}

	const int64 Batch = static_cast<int64>(BatchQuantity);
	for (const FPGXCraftingResourceQuantity& Input : Inputs)
	{
		if ((Batch * static_cast<int64>(Input.Quantity)) > static_cast<int64>(MAX_int32))
		{
			return false;
		}
	}
	for (const FPGXCraftingResourceQuantity& Output : Outputs)
	{
		if ((Batch * static_cast<int64>(Output.Quantity)) > static_cast<int64>(MAX_int32))
		{
			return false;
		}
	}
	return true;
}

FPGXCraftingResult FPGXCraftingResult::Success(FGameplayTag InRecipeTag, FPGXCraftJobHandle InHandle, EPGXCraftJobState InState, FString InMessage)
{
	FPGXCraftingResult Result;
	Result.bSuccess = true;
	Result.Code = EPGXCraftingResultCode::Success;
	Result.State = InState;
	Result.Handle = InHandle;
	Result.RecipeTag = InRecipeTag;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXCraftingResult FPGXCraftingResult::Failure(EPGXCraftingResultCode InCode, EPGXCraftJobState InState, FString InMessage, FGameplayTag InRecipeTag, FPGXCraftJobHandle InHandle)
{
	FPGXCraftingResult Result;
	Result.bSuccess = false;
	Result.Code = InCode;
	Result.State = InState;
	Result.Handle = InHandle;
	Result.RecipeTag = InRecipeTag;
	Result.Message = MoveTemp(InMessage);
	return Result;
}

FPGXValidationResult FPGXCraftingResult::ToValidationResult() const
{
	if (bSuccess)
	{
		return FPGXValidationResult::MakeValid();
	}

	const UEnum* EnumPtr = StaticEnum<EPGXCraftingResultCode>();
	const FString CodeName = EnumPtr
		? EnumPtr->GetNameStringByValue(static_cast<int64>(Code))
		: FString::Printf(TEXT("%d"), static_cast<int32>(Code));
	return FPGXValidationResult::MakeFailure(FName(*CodeName), TEXT("Crafting"), FText::FromString(Message));
}

const FName UPGXRecipeDefinition::SchemaVersion(TEXT("1.0"));

FPGXJsonValue UPGXRecipeDefinition::ToJson() const
{
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> SchemaObj = MakeShared<FJsonObject>();
	SchemaObj->SetStringField(TEXT("type"), GetClass()->GetName());
	SchemaObj->SetStringField(TEXT("version"), GetSchemaVersion().ToString());
	SchemaObj->SetStringField(TEXT("plugin"), PGXCraftingObservability::GetOwningPluginName(this, TEXT("PGXCraftingRuntime")).ToString());
	RootObj->SetObjectField(TEXT("schema"), SchemaObj);

	TSharedRef<FJsonObject> DataObj = MakeShared<FJsonObject>();
	DataObj->SetStringField(TEXT("RecipeTag"), Recipe.RecipeTag.ToString());
	DataObj->SetStringField(TEXT("CategoryTag"), Recipe.CategoryTag.ToString());
	DataObj->SetStringField(TEXT("DisplayName"), Recipe.DisplayName.ToString());
	DataObj->SetNumberField(TEXT("InputCount"), Recipe.Inputs.Num());
	DataObj->SetNumberField(TEXT("OutputCount"), Recipe.Outputs.Num());

	auto SerializeResourceArray = [](const TArray<FPGXCraftingResourceQuantity>& Items)
	{
		TArray<TSharedPtr<FJsonValue>> Arr;
		Arr.Reserve(Items.Num());
		for (const FPGXCraftingResourceQuantity& Entry : Items)
		{
			TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("ResourceTag"), Entry.ResourceTag.ToString());
			Obj->SetNumberField(TEXT("Quantity"), Entry.Quantity);
			Arr.Add(MakeShared<FJsonValueObject>(Obj));
		}
		return Arr;
	};

	DataObj->SetArrayField(TEXT("Inputs"), SerializeResourceArray(Recipe.Inputs));
	DataObj->SetArrayField(TEXT("Outputs"), SerializeResourceArray(Recipe.Outputs));
	DataObj->SetNumberField(TEXT("CraftDurationSeconds"), FMath::IsFinite(Recipe.CraftDurationSeconds) ? Recipe.CraftDurationSeconds : 0.0f);
	DataObj->SetBoolField(TEXT("bIsSupportedByBaseline"), Recipe.bIsSupportedByBaseline);
	RootObj->SetObjectField(TEXT("data"), DataObj);

	FPGXJsonValue Out;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.JsonString);
	FJsonSerializer::Serialize(RootObj, Writer);
	return Out;
}

FPGXValidationResult UPGXRecipeDefinition::FromJson(const FPGXJsonValue& Json)
{
	const FPGXValidationResult EnvelopeCheck = PGXCraftingObservability::ValidateJsonEnvelope(
		Json,
		NSLOCTEXT("PGXCrafting", "ObservableEmptyPayload", "UPGXRecipeDefinition FromJson received an empty payload."));
	if (!EnvelopeCheck.bValid)
	{
		return EnvelopeCheck;
	}

	TSharedPtr<FJsonObject> RootObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json.JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MalformedJson"), TEXT("JsonString"), NSLOCTEXT("PGXCrafting", "MalformedJson", "UPGXRecipeDefinition FromJson received malformed JSON."));
	}

	const TSharedPtr<FJsonObject>* SchemaObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("schema"), SchemaObj) || !SchemaObj || !SchemaObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingSchema"), TEXT("schema"), NSLOCTEXT("PGXCrafting", "MissingSchema", "Missing schema object."));
	}

	FString ParsedType;
	(*SchemaObj)->TryGetStringField(TEXT("type"), ParsedType);
	if (!ParsedType.IsEmpty() && ParsedType != GetClass()->GetName())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaTypeMismatch"), TEXT("schema.type"), NSLOCTEXT("PGXCrafting", "TypeMismatch", "Schema type mismatch."));
	}

	FString ParsedVersion;
	if ((*SchemaObj)->TryGetStringField(TEXT("version"), ParsedVersion) && !ParsedVersion.IsEmpty() && ParsedVersion != SchemaVersion.ToString())
	{
		return FPGXValidationResult::MakeFailure(TEXT("SchemaVersionMismatch"), TEXT("schema.version"), NSLOCTEXT("PGXCrafting", "VersionMismatch", "Unsupported schema version."));
	}

	const TSharedPtr<FJsonObject>* DataObj = nullptr;
	if (!RootObj->TryGetObjectField(TEXT("data"), DataObj) || !DataObj || !DataObj->IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("MissingData"), TEXT("data"), NSLOCTEXT("PGXCrafting", "MissingData", "Missing data object."));
	}

	FPGXCraftingRecipeDefinition NextRecipe = Recipe;

	FString StrVal;
	if ((*DataObj)->TryGetStringField(TEXT("RecipeTag"), StrVal))
	{
		NextRecipe.RecipeTag = StrVal.IsEmpty() ? FGameplayTag() : UGameplayTagsManager::Get().RequestGameplayTag(FName(*StrVal), false);
	}
	if ((*DataObj)->TryGetStringField(TEXT("CategoryTag"), StrVal))
	{
		NextRecipe.CategoryTag = StrVal.IsEmpty() ? FGameplayTag() : UGameplayTagsManager::Get().RequestGameplayTag(FName(*StrVal), false);
	}
	if ((*DataObj)->TryGetStringField(TEXT("DisplayName"), StrVal))
	{
		NextRecipe.DisplayName = FText::FromString(StrVal);
	}

	double NumVal = 0.0;
	if ((*DataObj)->TryGetNumberField(TEXT("CraftDurationSeconds"), NumVal))
	{
		if (!FMath::IsFinite(NumVal) || NumVal < 0.0)
		{
			return FPGXValidationResult::MakeFailure(TEXT("InvalidDuration"), TEXT("CraftDurationSeconds"), NSLOCTEXT("PGXCrafting", "InvalidDuration", "CraftDurationSeconds must be finite >= 0."));
		}
		NextRecipe.CraftDurationSeconds = static_cast<float>(NumVal);
	}

	bool BoolVal = true;
	if ((*DataObj)->TryGetBoolField(TEXT("bIsSupportedByBaseline"), BoolVal))
	{
		NextRecipe.bIsSupportedByBaseline = BoolVal;
	}

	auto ParseResourceArray = [](const TSharedPtr<FJsonObject>& Obj, const TCHAR* FieldName, TArray<FPGXCraftingResourceQuantity>& OutItems, FPGXValidationResult& OutErr) -> bool
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Obj->TryGetArrayField(FieldName, Arr) || !Arr)
		{
			return true; // Optional array field
		}

		TArray<FPGXCraftingResourceQuantity> Parsed;
		TSet<FGameplayTag> SeenTags;
		for (const TSharedPtr<FJsonValue>& Val : *Arr)
		{
			const TSharedPtr<FJsonObject> ItemObj = Val.IsValid() ? Val->AsObject() : nullptr;
			if (!ItemObj.IsValid())
			{
				OutErr.AddError(TEXT("InvalidEntry"), FieldName, NSLOCTEXT("PGXCrafting", "InvalidResObj", "Resource entry must be a JSON object."));
				return false;
			}
			FString TagStr;
			double QtyNum = 0.0;
			if (!ItemObj->TryGetStringField(TEXT("ResourceTag"), TagStr) || !ItemObj->TryGetNumberField(TEXT("Quantity"), QtyNum))
			{
				OutErr.AddError(TEXT("MissingResourceField"), FieldName, NSLOCTEXT("PGXCrafting", "MissingResField", "Resource entry requires ResourceTag and Quantity."));
				return false;
			}
			const FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(FName(*TagStr), false);
			if (!Tag.IsValid() || !FMath::IsFinite(QtyNum) || QtyNum < 1.0 || QtyNum > static_cast<double>(MAX_int32))
			{
				OutErr.AddError(TEXT("InvalidResourceValue"), FieldName, NSLOCTEXT("PGXCrafting", "InvalidResVal", "Resource entry has invalid tag or quantity."));
				return false;
			}
			if (SeenTags.Contains(Tag))
			{
				OutErr.AddError(TEXT("DuplicateResourceTag"), FieldName, NSLOCTEXT("PGXCrafting", "DupResTag", "Duplicate ResourceTag inside recipe array."));
				return false;
			}
			SeenTags.Add(Tag);
			FPGXCraftingResourceQuantity Entry;
			Entry.ResourceTag = Tag;
			Entry.Quantity = FMath::RoundToInt(QtyNum);
			Parsed.Add(Entry);
		}
		OutItems = MoveTemp(Parsed);
		return true;
	};

	FPGXValidationResult ErrResult;
	if (!ParseResourceArray(*DataObj, TEXT("Inputs"), NextRecipe.Inputs, ErrResult)
		|| !ParseResourceArray(*DataObj, TEXT("Outputs"), NextRecipe.Outputs, ErrResult))
	{
		return ErrResult;
	}

	if (!NextRecipe.IsValid())
	{
		return FPGXValidationResult::MakeFailure(TEXT("InvalidRecipe"), TEXT("data"), NSLOCTEXT("PGXCrafting", "InvalidRecipePayload", "Deserialized recipe failed structural validation."));
	}

	Recipe = MoveTemp(NextRecipe);
	return FPGXValidationResult::MakeValid();
}

FName UPGXRecipeDefinition::GetSchemaVersion() const
{
	return SchemaVersion;
}

FPGXSchemaDescriptor UPGXRecipeDefinition::GetSchemaDescriptor() const
{
	return PGXCraftingObservability::MakeSchemaDescriptor(this, GetSchemaVersion(), TEXT("PGXCraftingRuntime"));
}

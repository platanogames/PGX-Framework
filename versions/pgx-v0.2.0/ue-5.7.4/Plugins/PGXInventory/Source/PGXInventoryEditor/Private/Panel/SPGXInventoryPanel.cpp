// Copyright PGX Framework. All Rights Reserved.

#include "Panel/SPGXInventoryPanel.h"

#include "PGXInventoryComponent.h"
#include "PGXInventorySubsystem.h"
#include "PGXItemDefinition.h"
#include "Style/PGXVisualTokens.h"

#include "Observability/PGXObservable.h"
#include "Observability/PGXSchemaDescriptor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UObjectIterator.h"

#include "Brushes/SlateColorBrush.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PGXInventory"

SPGXInventoryPanel::~SPGXInventoryPanel()
{
	if (AssetRegistryFilesLoadedHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")))
	{
		FAssetRegistryModule& AssetRegistryModule = FModuleManager::GetModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		AssetRegistryModule.Get().OnFilesLoaded().Remove(AssetRegistryFilesLoadedHandle);
		AssetRegistryFilesLoadedHandle.Reset();
	}
}

void SPGXInventoryPanel::Construct(const FArguments& InArgs)
{
	SurfaceBaseBrush   = MakeShared<FSlateColorBrush>(PGX::Surface::Base);
	SurfaceRaisedBrush = MakeShared<FSlateColorBrush>(PGX::Surface::Raised);
	AccentBrush        = MakeShared<FSlateColorBrush>(PGX::System::Inventory);

	ChildSlot
	[
		SNew(SBorder).BorderImage(SurfaceBaseBrush.Get()).Padding(FMargin(PGX::Spacing::MD))
		[
			SNew(SVerticalBox)

			// ─── Header ───
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 0.0f, 0.0f, PGX::Spacing::MD))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBorder).BorderImage(AccentBrush.Get()).Padding(FMargin(0.0f))
					[
						SNew(SBox).WidthOverride(PGX::Width::AccentStripe).HeightOverride(PGX::Height::PanelHeader)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(PGX::Spacing::MD, 0.0f, 0.0f, 0.0f)).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("PanelTitle", "PGX Inventory")).Font(PGX::Font::PanelTitle()).ColorAndOpacity(FSlateColor(PGX::Text::Primary))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).OnClicked(this, &SPGXInventoryPanel::OnRefreshClicked)
					[
						SNew(STextBlock).Text(LOCTEXT("RefreshButton", "Refresh")).Font(PGX::Font::Body())
					]
				]
			]

			// ─── Body ───
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SNew(SScrollBox)

				// Section A: ItemDefinition IPGXObservable observable
				+ SScrollBox::Slot().Padding(FMargin(0.0f, 0.0f, 0.0f, PGX::Spacing::SM))
				[
					SNew(SBorder).BorderImage(SurfaceRaisedBrush.Get()).Padding(FMargin(PGX::Spacing::MD))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(LOCTEXT("ItemDefHeader", "UPGXItemDefinition Assets (IPGXObservable)")).Font(PGX::Font::SectionHeader()).ColorAndOpacity(FSlateColor(PGX::Text::Primary))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
						[
							SAssignNew(ItemDefCountText, STextBlock).Font(PGX::Font::KPIValue()).ColorAndOpacity(FSlateColor(PGX::System::Inventory))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
						[
							SNew(STextBlock).Text(LOCTEXT("ItemDefHint", "Observable DataAssets implementing IPGXObservable (base, weapon, and consumable definitions).")).Font(PGX::Font::Hint()).ColorAndOpacity(FSlateColor(PGX::Text::Secondary)).AutoWrapText(true)
						]
					]
				]

				// Section B: Component subclasses
				+ SScrollBox::Slot().Padding(FMargin(0.0f, 0.0f, 0.0f, PGX::Spacing::SM))
				[
					SNew(SBorder).BorderImage(SurfaceRaisedBrush.Get()).Padding(FMargin(PGX::Spacing::MD))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(LOCTEXT("ComponentHeader", "UPGXInventoryComponent Loaded Subclasses")).Font(PGX::Font::SectionHeader()).ColorAndOpacity(FSlateColor(PGX::Text::Primary))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
						[
							SAssignNew(ComponentCountText, STextBlock).Font(PGX::Font::KPIValue()).ColorAndOpacity(FSlateColor(PGX::System::Inventory))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
						[
							SNew(STextBlock).Text(LOCTEXT("ComponentHint", "Concrete UPGXInventoryComponent classes loaded (native and Blueprint subclasses).")).Font(PGX::Font::Hint()).ColorAndOpacity(FSlateColor(PGX::Text::Secondary)).AutoWrapText(true)
						]
					]
				]

				// Section C: Subsystem live state + Schema descriptor
				+ SScrollBox::Slot().Padding(FMargin(0.0f, 0.0f, 0.0f, PGX::Spacing::SM))
				[
					SNew(SBorder).BorderImage(SurfaceRaisedBrush.Get()).Padding(FMargin(PGX::Spacing::MD))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(LOCTEXT("SubsystemHeader", "Inventory Subsystem & Schema Inspector")).Font(PGX::Font::SectionHeader()).ColorAndOpacity(FSlateColor(PGX::Text::Primary))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
						[
							SAssignNew(SubsystemStatusText, STextBlock).Font(PGX::Font::Body()).ColorAndOpacity(FSlateColor(PGX::Text::Secondary)).AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, PGX::Spacing::SM, 0.0f, 0.0f))
						[
							SNew(SButton).OnClicked(this, &SPGXInventoryPanel::OnShowSchemaClicked)
							[
								SNew(STextBlock).Text(LOCTEXT("SchemaButton", "Inspect ItemDefinition Schema JSON")).Font(PGX::Font::Body())
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, PGX::Spacing::SM, 0.0f, 0.0f))
						[
							SAssignNew(SchemaText, STextBlock).Font(PGX::Font::Mono()).ColorAndOpacity(FSlateColor(PGX::Text::Secondary)).AutoWrapText(true)
						]
					]
				]
			]
		]
	];

	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	if (AssetRegistryModule.Get().IsLoadingAssets())
	{
		AssetRegistryFilesLoadedHandle = AssetRegistryModule.Get().OnFilesLoaded().AddRaw(this, &SPGXInventoryPanel::HandleAssetRegistryFilesLoaded);
	}

	RefreshState();
}

void SPGXInventoryPanel::HandleAssetRegistryFilesLoaded()
{
	RefreshState();
}

FReply SPGXInventoryPanel::OnRefreshClicked()
{
	RefreshState();
	return FReply::Handled();
}

void SPGXInventoryPanel::RefreshState()
{
	int32 ItemDefCount = 0;
	{
		FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> Found;
		AssetRegistryModule.Get().GetAssetsByClass(UPGXItemDefinition::StaticClass()->GetClassPathName(), Found, /*bSearchSubClasses=*/true);
		ItemDefCount = Found.Num();
	}

	int32 ComponentDerived = 0;
	for (TObjectIterator<UClass> ClassIt; ClassIt; ++ClassIt)
	{
		UClass* Class = *ClassIt;
		if (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
		{
			continue;
		}
		const FString ClassName = Class->GetName();
		if (ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_")))
		{
			continue;
		}
		if (Class->IsChildOf(UPGXInventoryComponent::StaticClass()))
		{
			++ComponentDerived;
		}
	}

	int32 LiveInventories = 0;
	int32 RegisteredDefinitions = 0;
	bool bHasLiveWorld = false;
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (const UWorld* World = Context.World())
			{
				if (World->WorldType == EWorldType::PIE || World->WorldType == EWorldType::Game)
				{
					if (const UGameInstance* GI = World->GetGameInstance())
					{
						if (const UPGXInventorySubsystem* InvSub = GI->GetSubsystem<UPGXInventorySubsystem>())
						{
							bHasLiveWorld = true;
							LiveInventories += InvSub->GetRegisteredInventoryCount();
							RegisteredDefinitions += InvSub->GetCount();
						}
					}
				}
			}
		}
	}

	if (ItemDefCountText.IsValid())
	{
		ItemDefCountText->SetText(FText::AsNumber(ItemDefCount));
	}
	if (ComponentCountText.IsValid())
	{
		ComponentCountText->SetText(FText::AsNumber(ComponentDerived));
	}
	if (SubsystemStatusText.IsValid())
	{
		if (bHasLiveWorld)
		{
			SubsystemStatusText->SetText(FText::Format(
				LOCTEXT("SubsystemLiveStatus", "Active PIE/Game Subsystem — Registered Inventories: {0} | Tagged Definitions: {1}"),
				FText::AsNumber(LiveInventories),
				FText::AsNumber(RegisteredDefinitions)));
		}
		else
		{
			SubsystemStatusText->SetText(LOCTEXT("SubsystemIdleStatus", "No active PIE/Game world running. Start PIE to inspect live UPGXInventorySubsystem registrations."));
		}
	}
}

FReply SPGXInventoryPanel::OnShowSchemaClicked()
{
	const TArray<const UPGXItemDefinition*> Defaults = {
		GetDefault<UPGXItemDefinition>(),
		GetDefault<UPGXWeaponItemDefinition>(),
		GetDefault<UPGXConsumableItemDefinition>()
	};

	TArray<TSharedPtr<FJsonValue>> ClassSchemas;
	for (const UPGXItemDefinition* DefaultCDO : Defaults)
	{
		if (!DefaultCDO)
		{
			continue;
		}

		const FPGXSchemaDescriptor Descriptor = DefaultCDO->GetSchemaDescriptor();
		TSharedRef<FJsonObject> SchemaEntry = MakeShared<FJsonObject>();
		TSharedRef<FJsonObject> SchemaMeta = MakeShared<FJsonObject>();
		SchemaMeta->SetStringField(TEXT("type"), Descriptor.TypeName.ToString());
		SchemaMeta->SetStringField(TEXT("version"), Descriptor.SchemaVersion.ToString());
		SchemaMeta->SetStringField(TEXT("plugin"), Descriptor.OwningPlugin.ToString());
		SchemaEntry->SetObjectField(TEXT("schema"), SchemaMeta);

		TArray<TSharedPtr<FJsonValue>> FieldValues;
		for (const FPGXSchemaField& Field : Descriptor.Fields)
		{
			TSharedRef<FJsonObject> FieldObj = MakeShared<FJsonObject>();
			FieldObj->SetStringField(TEXT("name"), Field.FieldName.ToString());
			FieldObj->SetStringField(TEXT("type"), Field.FieldType.ToString());
			FieldObj->SetBoolField(TEXT("required"), Field.bRequired);
			const FString ConstraintStr = Field.Constraints.ToString();
			if (!ConstraintStr.IsEmpty())
			{
				FieldObj->SetStringField(TEXT("constraints"), ConstraintStr);
			}
			FieldValues.Add(MakeShared<FJsonValueObject>(FieldObj));
		}
		SchemaEntry->SetArrayField(TEXT("fields"), FieldValues);
		ClassSchemas.Add(MakeShared<FJsonValueObject>(SchemaEntry));
	}

	FString Summary;
	if (ClassSchemas.Num() > 0)
	{
		TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
		RootObj->SetArrayField(TEXT("itemSchemas"), ClassSchemas);
		TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Summary);
		FJsonSerializer::Serialize(RootObj, Writer);
	}
	else
	{
		Summary = TEXT("UPGXItemDefinition defaults unavailable — IPGXObservable inspection failed.");
	}

	if (SchemaText.IsValid())
	{
		SchemaText->SetText(FText::FromString(Summary));
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE

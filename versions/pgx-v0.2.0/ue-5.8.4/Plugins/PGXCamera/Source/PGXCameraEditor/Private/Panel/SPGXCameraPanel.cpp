// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Panel/SPGXCameraPanel.h"

#include "PGXCameraConfig.h"
#include "PGXCameraSubsystem.h"
#include "Style/PGXEditorStyle.h"
#include "Style/PGXVisualTokens.h"
#include "Widgets/SPGXPremiumShell.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Modules/ModuleManager.h"
#include "Styling/CoreStyle.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "PGXCamera"

void SPGXCameraPanel::Construct(const FArguments& InArgs)
{
	const FSlateBrush* CardBrush = FCoreStyle::Get().GetBrush("WhiteBrush");

	ChildSlot
	[
		SNew(SPGXPremiumShell)
		.SystemColor(PGX::System::Camera)
		.Title(LOCTEXT("PanelTitle", "PGX Camera"))
		.Subtitle(LOCTEXT("PanelSubtitle", "Config assets + reflected schema preview"))
		.Icon(FPGXEditorStyle::Get().GetBrush("PGXEditor.Icon.CameraPanel"))
		.bShowFooter(false)
		.TitleRightContent()
		[
			SNew(SButton)
			.OnClicked(this, &SPGXCameraPanel::OnRefreshClicked)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("RefreshButton", "Refresh"))
				.Font(PGX::Font::Body())
			]
		]
		[
			SNew(SScrollBox)

			// Section A: Config DA inventory + schema introspection
			+ SScrollBox::Slot()
			.Padding(FMargin(0.0f, 0.0f, 0.0f, PGX::Spacing::SM))
			[
				SNew(SBorder)
				.BorderImage(CardBrush)
				.BorderBackgroundColor(PGX::Surface::Raised)
				.Padding(FMargin(PGX::Spacing::MD))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("ConfigHeader", "UPGXCameraConfig assets + reflected Fields"))
						.Font(PGX::Font::SectionHeader())
						.ColorAndOpacity(FSlateColor(PGX::Text::Primary))
					]
					+ SVerticalBox::Slot().AutoHeight()
					.Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, PGX::Spacing::MD, 0.0f))
						[
							SAssignNew(ConfigCountText, STextBlock)
							.Font(PGX::Font::KPIValue())
							.ColorAndOpacity(FSlateColor(PGX::System::Camera))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("ConfigCountLabel", " assets"))
							.Font(PGX::Font::KPILabel())
							.ColorAndOpacity(FSlateColor(PGX::Text::Secondary))
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					.Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
					[
						SAssignNew(FieldsCountText, STextBlock)
						.Font(PGX::Font::Body())
						.ColorAndOpacity(FSlateColor(PGX::Text::Secondary))
					]
				]
			]

			// Section B: Subsystem live state - selected mode exposed by UPGXCameraSubsystem.
			+ SScrollBox::Slot()
			.Padding(FMargin(0.0f, 0.0f, 0.0f, PGX::Spacing::SM))
			[
				SNew(SBorder)
				.BorderImage(CardBrush)
				.BorderBackgroundColor(PGX::Surface::Raised)
				.Padding(FMargin(PGX::Spacing::MD))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SubsystemHeader", "Subsystem live state"))
						.Font(PGX::Font::SectionHeader())
						.ColorAndOpacity(FSlateColor(PGX::Text::Primary))
					]
					+ SVerticalBox::Slot().AutoHeight()
					.Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
					[
						SAssignNew(SubsystemStateText, STextBlock)
						.Text(LOCTEXT("SubsystemStatePending", "Camera subsystem state pending refresh."))
						.Font(PGX::Font::Body())
						.ColorAndOpacity(FSlateColor(PGX::Text::Secondary))
						.AutoWrapText(true)
					]
				]
			]

			// Section C: schema descriptor preview + integration status
			+ SScrollBox::Slot()
			.Padding(FMargin(0.0f, 0.0f, 0.0f, PGX::Spacing::SM))
			[
				SNew(SBorder)
				.BorderImage(CardBrush)
				.BorderBackgroundColor(PGX::Surface::Raised)
				.Padding(FMargin(PGX::Spacing::MD))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("EnvelopeHeader", "Schema descriptor preview"))
						.Font(PGX::Font::SectionHeader())
						.ColorAndOpacity(FSlateColor(PGX::Text::Primary))
					]
					+ SVerticalBox::Slot().AutoHeight()
					.Padding(FMargin(0.0f, PGX::Spacing::XS, 0.0f, 0.0f))
					[
						SNew(SButton)
						.OnClicked(this, &SPGXCameraPanel::OnShowEnvelopeClicked)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("EnvelopeButton", "Show schema descriptor"))
							.Font(PGX::Font::Body())
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					.Padding(FMargin(0.0f, PGX::Spacing::SM, 0.0f, 0.0f))
					[
						SAssignNew(EnvelopeText, STextBlock)
						.Font(PGX::Font::Mono())
						.ColorAndOpacity(FSlateColor(PGX::Text::Secondary))
						.AutoWrapText(true)
					]
				]
			]
		]
	];

	RefreshState();
}

FReply SPGXCameraPanel::OnRefreshClicked()
{
	RefreshState();
	return FReply::Handled();
}

void SPGXCameraPanel::RefreshState()
{
	// EN: AssetRegistry inventory of UPGXCameraConfig + reflected UPROPERTY count
	// ES: Inventario AssetRegistry de UPGXCameraConfig + conteo UPROPERTY reflejado
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	IAssetRegistry& Registry = AssetRegistryModule.Get();
	const bool bRegistryLoading = Registry.IsLoadingAssets();
	TArray<FAssetData> Found;
	Registry.GetAssetsByClass(UPGXCameraConfig::StaticClass()->GetClassPathName(), Found, /*bSearchSubClasses=*/true);

	int32 FieldsCount = 0;
	for (TFieldIterator<FProperty> PropertyIt(UPGXCameraConfig::StaticClass()); PropertyIt; ++PropertyIt)
	{
		++FieldsCount;
	}

	if (ConfigCountText.IsValid())
	{
		ConfigCountText->SetText(bRegistryLoading
			? FText::Format(LOCTEXT("ConfigScanningFmt", "{0} (scanning...)"), FText::AsNumber(Found.Num()))
			: FText::AsNumber(Found.Num()));
	}
	if (FieldsCountText.IsValid())
	{
		FieldsCountText->SetText(FText::Format(
			LOCTEXT("FieldsCountFmt", "Schema reflected Fields: {0} (UPROPERTY count of UPGXCameraConfig static class)"),
			FText::AsNumber(FieldsCount)));
	}

	if (SubsystemStateText.IsValid())
	{
		UWorld* TargetWorld = nullptr;
		const TCHAR* WorldLabel = TEXT("None");
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType == EWorldType::PIE && IsValid(Context.World()))
				{
					TargetWorld = Context.World();
					WorldLabel = TEXT("PIE");
					break;
				}
			}
		}

		if (!TargetWorld && GEditor)
		{
			if (const FWorldContext* EditorCtx = GEditor->GetEditorWorldContext(false).World() ? &GEditor->GetEditorWorldContext(false) : nullptr)
			{
				TargetWorld = EditorCtx->World();
				WorldLabel = TEXT("Editor");
			}
		}

		const UPGXCameraSubsystem* CameraSubsystem = IsValid(TargetWorld) ? TargetWorld->GetSubsystem<UPGXCameraSubsystem>() : nullptr;
		if (!CameraSubsystem)
		{
			SubsystemStateText->SetText(LOCTEXT(
				"SubsystemUnavailableFmt",
				"UPGXCameraSubsystem unavailable in current world context (no PIE/Editor world subsystem active)."));
		}
		else
		{
			const FName ActiveModeName = CameraSubsystem->GetActiveCameraModeName();
			SubsystemStateText->SetText(FText::Format(
				LOCTEXT("SubsystemStateFmt", "UPGXCameraSubsystem active ({0}). Active mode: {1}. Note: this surface reports selected mode state; camera blend/transition execution remains a future runtime layer."),
				FText::FromString(WorldLabel),
				FText::FromName(ActiveModeName)));
		}
	}
}

FReply SPGXCameraPanel::OnShowEnvelopeClicked()
{
	// EN: Reflection-based schema descriptor preview (not canonical JSON envelope).
	// ES: Vista previa de descriptor de schema basada en reflection (no es envelope JSON canonico).
	FString Summary = TEXT("[reflection-based schema preview - NOT valid JSON, NOT canonical preview envelope]\n\n");
	Summary += TEXT("Schema source: UPGXCameraConfig (reflection only; IPGXObservable is unavailable)\n");
	Summary += TEXT("Displayed version: 0.0.1   Plugin: PGXCameraRuntime\n\n");
	Summary += TEXT("Reflected UPROPERTY fields (name -> CPP type):\n");
	for (TFieldIterator<FProperty> PropertyIt(UPGXCameraConfig::StaticClass()); PropertyIt; ++PropertyIt)
	{
		FProperty* Property = *PropertyIt;
		if (!Property) { continue; }
		Summary += FString::Printf(TEXT("  - %s : %s\n"), *Property->GetName(), *Property->GetCPPType());
	}
	Summary += TEXT("\n[When IPGXObservable integration is available, this preview is replaced by Config->ToJson() canonical envelope output.]");

	if (EnvelopeText.IsValid())
	{
		EnvelopeText->SetText(FText::FromString(Summary));
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

// ============================================================================
// EN: Registry-driven Content Browser extension. Categories, entries, icons,
//     tooltips and class paths come from FPGXDemoRegistry::GetDemoEntries().
//     A new demo asset needs one registry entry and, when applicable, a
//     matching FPGXDemoPopulator method for educational defaults.
//
// ES: Extension de Content Browser dirigida por registro. Categorias, entradas,
//     iconos, tooltips y paths de clase proceden de
//     FPGXDemoRegistry::GetDemoEntries(). Un nuevo asset demo necesita una
//     entrada de registro y, cuando aplique, un metodo de FPGXDemoPopulator.
// ============================================================================

#include "PGXSimHarnessCBExtension.h"
#include "PGXDemoRegistry.h"
#include "PGXDemoPopulator.h"
#include "PGXSimHarnessEditorModule.h"
#include "Style/PGXEditorStyle.h"
#include "Notifications/PGXEditorNotification.h"
#include "Utils/PGXEditorPathGuard.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserModule.h"
#include "Editor.h"
#include "Engine/DataAsset.h"
#include "IContentBrowserSingleton.h"
#include "Misc/PackageName.h"
#include "Styling/AppStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "PGXSimHarnessCB"

void FPGXSimHarnessCBExtension::Register()
{
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AddNewContextMenu");

	// EN: Create "PGX DEMO" section positioned AFTER the existing "PGX FRAMEWORK" section.
	// ES: Crear seccion "PGX DEMO" posicionada DESPUES de la seccion "PGX FRAMEWORK" existente.
	FToolMenuSection& Section = Menu->AddSection(
		"PGXDemoSection",
		LOCTEXT("PGXDemoHeader", "PGX DEMO"),
		FToolMenuInsert("PGXFrameworkSection", EToolMenuInsertType::After)
	);

	Section.AddSubMenu(
		"PGXDemo",
		LOCTEXT("PGXDemo", "PGX Demo"),
		LOCTEXT("PGXDemoTooltip", "Create pre-configured PGX DataAssets with educational example values"),
		FNewToolMenuDelegate::CreateStatic(&FPGXSimHarnessCBExtension::BuildDemoMenu),
		false,
		FSlateIcon(FPGXEditorStyle::GetStyleSetName(), "PGXEditor.Icon.SimHarness")
	);
}

void FPGXSimHarnessCBExtension::Unregister()
{
	if (UToolMenus* ToolMenus = UToolMenus::TryGet())
	{
		ToolMenus->RemoveSection("ContentBrowser.AddNewContextMenu", "PGXDemoSection");
	}
}

void FPGXSimHarnessCBExtension::BuildDemoMenu(UToolMenu* SubMenu)
{
	// EN: Build 7 numbered category submenus, each with its demo entries.
	// ES: Construir 7 submenus de categorias numeradas, cada uno con sus entradas demo.
	TArray<FString> Categories = FPGXDemoRegistry::GetDemoCategories();

	for (const FString& Category : Categories)
	{
		TArray<FPGXDemoEntry> Entries = FPGXDemoRegistry::GetEntriesForCategory(Category);
		if (Entries.Num() == 0)
		{
			continue;
		}

		FName SectionName = FName(*Category.Replace(TEXT(" "), TEXT("_")).Replace(TEXT("."), TEXT("_")));
		FToolMenuSection& Section = SubMenu->AddSection(SectionName);
		Section.Label = FText::FromString(Category);

		for (const FPGXDemoEntry& Entry : Entries)
		{
			FPGXDemoEntry CapturedEntry = Entry;
			FName EntryName = FName(*Entry.SuggestedName);

			// EN: Determine icon — PGX custom or UE built-in
			// ES: Determinar icono — PGX custom o UE built-in
			FSlateIcon EntryIcon;
			if (Entry.IconStyleName.StartsWith(TEXT("PGXEditor.")))
			{
				EntryIcon = FSlateIcon(FPGXEditorStyle::GetStyleSetName(), FName(*Entry.IconStyleName));
			}
			else
			{
				EntryIcon = FSlateIcon(FAppStyle::GetAppStyleSetName(), FName(*Entry.IconStyleName));
			}

			Section.AddMenuEntry(
				EntryName,
				FText::FromString(Entry.DisplayName),
				FText::FromString(Entry.Tooltip),
				EntryIcon,
				FUIAction(FExecuteAction::CreateLambda([CapturedEntry]()
				{
					FPGXSimHarnessCBExtension::CreateDemoAsset(CapturedEntry);
				}))
			);
		}
	}
}

void FPGXSimHarnessCBExtension::CreateDemoAsset(const FPGXDemoEntry& Entry)
{
	// EN: Resolve the DA class / ES: Resolver la clase DA
	UClass* DataAssetClass = FindObject<UClass>(nullptr, *Entry.ClassPath);
	if (!DataAssetClass)
	{
		DataAssetClass = LoadObject<UClass>(nullptr, *Entry.ClassPath);
	}

	if (!DataAssetClass || !DataAssetClass->IsChildOf(UDataAsset::StaticClass()) || DataAssetClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UPGXEditorNotification::ShowError(
			FText::Format(LOCTEXT("ClassNotFound",
				"PGX Demo: Cannot create {0} — class is invalid or required plugin is not loaded.\nPath: {1}"),
				FText::FromString(Entry.DisplayName),
				FText::FromString(Entry.ClassPath))
		);
		return;
	}

	// EN: Show save dialog with demo-friendly defaults
	// ES: Mostrar dialogo de guardado con defaults amigables para demo
	FContentBrowserModule& ContentBrowserModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	FSaveAssetDialogConfig SaveConfig;
	SaveConfig.DialogTitleOverride = FText::Format(
		LOCTEXT("SaveDemoTitle", "Save Demo: {0}"), FText::FromString(Entry.DisplayName));
	SaveConfig.DefaultPath = TEXT("/Game/PGX_Demo");
	SaveConfig.DefaultAssetName = Entry.SuggestedName;
	SaveConfig.ExistingAssetPolicy = ESaveAssetDialogExistingAssetPolicy::AllowButWarn;

	FString SavePath = ContentBrowserModule.Get().CreateModalSaveAssetDialog(SaveConfig);
	if (SavePath.IsEmpty())
	{
		return; // EN: User cancelled / ES: Usuario cancelo
	}

	FString SavePackageName = FPackageName::ObjectPathToPackageName(SavePath);
	FString PathError;
	if (!FPGXEditorPathGuard::ValidateLongPackagePath(SavePackageName, &PathError))
	{
		UPGXEditorNotification::ShowError(
			FText::Format(LOCTEXT("InvalidSavePath", "PGX Demo: Invalid target package path '{0}' ({1})"),
				FText::FromString(SavePackageName), FText::FromString(PathError))
		);
		return;
	}

	FString AssetName = FPackageName::GetLongPackageAssetName(SavePackageName);
	if (AssetName.IsEmpty())
	{
		UPGXEditorNotification::ShowError(LOCTEXT("EmptyAssetName", "PGX Demo: Target asset name is empty"));
		return;
	}

	// EN: Create the DataAsset / ES: Crear el DataAsset
	UPackage* Package = CreatePackage(*SavePackageName);
	if (!IsValid(Package))
	{
		UPGXEditorNotification::ShowError(
			FText::Format(LOCTEXT("PackageCreateFailed", "PGX Demo: Failed to create package {0}"), FText::FromString(SavePackageName))
		);
		return;
	}

	UObject* ExistingObject = StaticFindObjectFast(UObject::StaticClass(), Package, FName(*AssetName));
	if (IsValid(ExistingObject) && ExistingObject->GetClass() != DataAssetClass)
	{
		UPGXEditorNotification::ShowError(
			FText::Format(LOCTEXT("ClassMismatchOverwrite",
				"PGX Demo: Cannot overwrite '{0}' of class {1} with {2}"),
				FText::FromString(AssetName),
				FText::FromString(ExistingObject->GetClass()->GetName()),
				FText::FromString(DataAssetClass->GetName()))
		);
		return;
	}

	UDataAsset* NewDA = NewObject<UDataAsset>(Package, DataAssetClass, FName(*AssetName), RF_Public | RF_Standalone);
	if (!IsValid(NewDA))
	{
		UPGXEditorNotification::ShowError(
			FText::Format(LOCTEXT("DACreateFailed", "PGX Demo: Failed to create {0}"), FText::FromString(AssetName))
		);
		return;
	}

	// EN: Populate with demo values / ES: Poblar con valores demo
	const EPGXDemoPopulateStatus PopStatus = FPGXDemoPopulator::PopulateDemoWithStatus(NewDA);

	// EN: Register and mark dirty / ES: Registrar y marcar sucio
	FAssetRegistryModule::AssetCreated(NewDA);
	Package->MarkPackageDirty();

	// EN: Open in editor / ES: Abrir en editor
	if (GEditor)
	{
		if (UAssetEditorSubsystem* AssetEditorSS = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
		{
			AssetEditorSS->OpenEditorForAsset(NewDA);
		}
	}

	FString StatusText;
	switch (PopStatus)
	{
	case EPGXDemoPopulateStatus::Populated:
		StatusText = FString::Printf(TEXT("PGX Demo: Created and populated %s"), *AssetName);
		break;
	case EPGXDemoPopulateStatus::DefaultsOnly:
		StatusText = FString::Printf(TEXT("PGX Demo: Created %s (container initialized with class defaults)"), *AssetName);
		break;
	default:
		StatusText = FString::Printf(TEXT("PGX Demo: Created %s (no population template for this type)"), *AssetName);
		break;
	}

	UPGXEditorNotification::ShowInfo(FText::FromString(StatusText));
}

#undef LOCTEXT_NAMESPACE

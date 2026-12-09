// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXCoreEditor.h"

// Toolbar
#include "Toolbar/PGXMenuCommands.h"
#include "Toolbar/PGXToolbarBuilder.h"

// Asset Tools
#include "AssetTools/PGXAssetTypeActions.h"
#include "AssetTools/PGXAssetCreationRegistry.h"  // EN: For FPGXCreatableAssetEntry / ES: Para FPGXCreatableAssetEntry
#include "AssetTools/PGXContentBrowserExtension.h"

// Details
#include "Details/FPGXDataAssetCustomization.h"
#include "Details/FPGXActorCustomization.h"

// Status Bar
#include "StatusBar/SPGXStatusBarWidget.h"

// Style
#include "Style/PGXEditorStyle.h"

// Workspace Menu
#include "Workspace/PGXWorkspaceMenu.h"

// Inspector NomadTab spawners (PGXMessage + PGXSave Inspectors)
#include "Inspector/FPGXMessageInspectorTabSpawner.h"

// Module APIs
#include "IAssetTools.h"
#include "AssetToolsModule.h"
#include "PropertyEditorModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/CoreDelegates.h"
#include "Engine/Engine.h"

// Core runtime types
#include "Data/PGXConfigDataAsset.h"
#include "Data/PGXObjectDataAsset.h"
#include "Base/PGXActorBase.h"
#include "Base/PGXCharacterBase.h"

// Core DataAsset types
#include "Profile/PGXProjectProfileConfig.h"

// Construction DataAsset types + startup validator
#include "Construction/PGXConstructionStartupValidator.h"
#include "Construction/PGXGameModeConstruction.h"
#include "Construction/PGXPlayerControllerConstruction.h"
#include "Construction/PGXGameStateConstruction.h"
#include "Construction/PGXPlayerStateConstruction.h"
#include "Construction/PGXCharacterConstruction.h"
#include "Construction/PGXPawnConstruction.h"
#include "Construction/PGXHUDConstruction.h"

DEFINE_LOG_CATEGORY(LogPGXCoreEditor);

#define LOCTEXT_NAMESPACE "FPGXCoreEditorModule"

void FPGXCoreEditorModule::StartupModule()
{
	UE_LOG(LogPGXCoreEditor, Log, TEXT("PGXCoreEditor: Module starting..."));

	const bool bCanInitializeUI = !IsRunningCommandlet() && FSlateApplication::IsInitialized();
	bUIInitialized = bCanInitializeUI;

	if (bCanInitializeUI)
	{
		// === Register Editor Style (custom icons) ===
		FPGXEditorStyle::Initialize();

		// === Register Workspace Menu Groups (must be after Style, before tab spawners) ===
		FPGXWorkspaceMenu::Initialize();

		// === Register Commands ===
		FPGXMenuCommands::Register();

		// === Register Toolbar ===
		FPGXToolbarBuilder::RegisterToolbar();

		// === Register Quick Access Buttons ===
		FPGXToolbarBuilder::RegisterQuickAccessButtons();

		// === Register Content Browser "Add New" Section ===
		FPGXContentBrowserExtension::Register();
	}

	if (GEngine)
	{
		RegisterAssetTypeActions();
	}
	else
	{
		PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddRaw(this, &FPGXCoreEditorModule::HandlePostEngineInit);
	}

	const TArray<FPGXCreatableAssetEntry>& DataAssetEntries = FPGXAssetCreationRegistry::GetDataAssetEntries();

	if (bCanInitializeUI)
	{
		// === Register Detail Customizations ===
		FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

		PropertyModule.RegisterCustomClassLayout(
			FName(TEXT("PGXConfigDataAsset")),
			FOnGetDetailCustomizationInstance::CreateStatic(&FPGXDataAssetCustomization::MakeInstance)
		);
		PropertyModule.RegisterCustomClassLayout(
			FName(TEXT("PGXObjectDataAsset")),
			FOnGetDetailCustomizationInstance::CreateStatic(&FPGXDataAssetCustomization::MakeInstance)
		);
		PropertyModule.RegisterCustomClassLayout(
			FName(TEXT("PGXActorBase")),
			FOnGetDetailCustomizationInstance::CreateStatic(&FPGXActorCustomization::MakeInstance)
		);
		PropertyModule.RegisterCustomClassLayout(
			FName(TEXT("PGXCharacterBase")),
			FOnGetDetailCustomizationInstance::CreateStatic(&FPGXActorCustomization::MakeInstance)
		);

		// === Register Status Bar ===
		SPGXStatusBarWidget::Register();

		// === Schedule Construction Workflow Validation ===
		FPGXConstructionStartupValidator::ScheduleValidation();
	}

	// EN: Derive counts from the real registry / ES: Derivar conteos del registry real
	const TArray<FPGXCreatableAssetEntry>& BPEntries = FPGXAssetCreationRegistry::GetBlueprintEntries();
	int32 ConstructionCount = 0;
	for (const FPGXCreatableAssetEntry& Entry : DataAssetEntries)
	{
		if (Entry.Category == TEXT("Construction")) { ConstructionCount++; }
	}
	UE_LOG(LogPGXCoreEditor, Log, TEXT("PGXCoreEditor: Module started (UI=%s) - %d BP Factories, %d DA Types (incl. %d Construction)"),
		bCanInitializeUI ? TEXT("active") : TEXT("headless"),
		BPEntries.Num(), DataAssetEntries.Num(), ConstructionCount);
}

void FPGXCoreEditorModule::ShutdownModule()
{
	if (PostEngineInitHandle.IsValid())
	{
		FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
		PostEngineInitHandle.Reset();
	}

	FPGXConstructionStartupValidator::CancelValidation();

	if (bUIInitialized)
	{
		// Unregister status bar
		SPGXStatusBarWidget::Unregister();

		// Unregister detail customizations using literal FNames (safe during late UObject teardown)
		if (FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
		{
			FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
			PropertyModule.UnregisterCustomClassLayout(FName(TEXT("PGXConfigDataAsset")));
			PropertyModule.UnregisterCustomClassLayout(FName(TEXT("PGXObjectDataAsset")));
			PropertyModule.UnregisterCustomClassLayout(FName(TEXT("PGXActorBase")));
			PropertyModule.UnregisterCustomClassLayout(FName(TEXT("PGXCharacterBase")));
		}
	}

	// Unregister asset type actions
	if (FModuleManager::Get().IsModuleLoaded("AssetTools"))
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		for (auto& Action : RegisteredAssetTypeActions)
		{
			AssetTools.UnregisterAssetTypeActions(Action.ToSharedRef());
		}
	}
	RegisteredAssetTypeActions.Empty();

	if (bUIInitialized)
	{
		// Unregister Content Browser section
		FPGXContentBrowserExtension::Unregister();

		// Unregister toolbar and commands
		FPGXToolbarBuilder::UnregisterToolbar();
		FPGXMenuCommands::Unregister();

		// Release workspace menu handles
		FPGXWorkspaceMenu::Shutdown();

		// Unregister editor style
		FPGXEditorStyle::Shutdown();
		bUIInitialized = false;
	}

	UE_LOG(LogPGXCoreEditor, Log, TEXT("PGXCoreEditor: Module shut down"));
}

void FPGXCoreEditorModule::HandlePostEngineInit()
{
	FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
	PostEngineInitHandle.Reset();
	RegisterAssetTypeActions();
}

void FPGXCoreEditorModule::RegisterAssetTypeActions()
{
	if (RegisteredAssetTypeActions.Num() > 0)
	{
		return;
	}

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	PGXAssetCategory = AssetTools.RegisterAdvancedAssetCategory(
		FName(TEXT("PGX")),
		LOCTEXT("PGXCategory", "PGX Framework")
	);

	const TArray<FPGXCreatableAssetEntry>& DataAssetEntries = FPGXAssetCreationRegistry::GetDataAssetEntries();
	for (const FPGXCreatableAssetEntry& Entry : DataAssetEntries)
	{
		// EN: A soft class load probes the object before loading its /Script module and
		//     emits a misleading missing-class warning. Load the owning provider first.
		// ES: Una carga soft consulta el objeto antes de cargar su modulo /Script y
		//     emite un warning enganoso de clase ausente. Cargar primero el proveedor.
		constexpr int32 ScriptPrefixLength = 8; // "/Script/"
		int32 ClassSeparatorIndex = INDEX_NONE;
		if (Entry.ClassPath.StartsWith(TEXT("/Script/")) && Entry.ClassPath.FindChar(TEXT('.'), ClassSeparatorIndex))
		{
			const FString ProviderModuleName = Entry.ClassPath.Mid(ScriptPrefixLength, ClassSeparatorIndex - ScriptPrefixLength);
			const FName ProviderFName(*ProviderModuleName);
			if (!FModuleManager::Get().ModuleExists(*ProviderModuleName))
			{
				UE_LOG(LogPGXCoreEditor, Verbose, TEXT("PGXCoreEditor: Optional provider module not present for TypeAction: %s"), *ProviderModuleName);
				continue;
			}
			if (!FModuleManager::Get().IsModuleLoaded(ProviderFName)
				&& !FModuleManager::Get().LoadModule(ProviderFName))
			{
				UE_LOG(LogPGXCoreEditor, Verbose, TEXT("PGXCoreEditor: Provider module not loaded for TypeAction: %s"), *ProviderModuleName);
				continue;
			}
		}

		TSoftClassPtr<UObject> SoftClass(Entry.ClassPath);
		UClass* Class = SoftClass.LoadSynchronous();
		if (!Class)
		{
			UE_LOG(LogPGXCoreEditor, Warning, TEXT("PGXCoreEditor: Failed to load class for TypeAction: %s"), *Entry.ClassPath);
			continue;
		}

		TArray<FText> SubMenus;
		if (!Entry.Category.IsEmpty())
		{
			SubMenus.Add(FText::FromString(Entry.Category));
		}

		TSharedPtr<FPGXAssetTypeActions> Actions = MakeShareable(
			new FPGXAssetTypeActions(
				FText::FromString(Entry.DisplayName),
				Entry.TypeActionColor,
				Class,
				PGXAssetCategory,
				MoveTemp(SubMenus)
			)
		);
		AssetTools.RegisterAssetTypeActions(Actions.ToSharedRef());
		RegisteredAssetTypeActions.Add(Actions);
	}

	UE_LOG(LogPGXCoreEditor, Log, TEXT("PGXCoreEditor: Registered %d/%d DataAsset type actions from central registry"),
		RegisteredAssetTypeActions.Num(), DataAssetEntries.Num());
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPGXCoreEditorModule, PGXCoreEditor)

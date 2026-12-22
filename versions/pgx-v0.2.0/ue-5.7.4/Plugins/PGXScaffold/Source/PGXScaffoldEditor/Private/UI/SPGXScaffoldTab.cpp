// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "UI/SPGXScaffoldTab.h"
#include "PGXScaffoldEditor.h"
#include "Core/PGXProjectAnalyzer.h"
#include "Core/PGXScaffoldTemplateRegistry.h"
#include "Core/PGXHierarchyResolver.h"
#include "Core/PGXScaffoldValidator.h"
#include "Core/PGXScaffoldPathUtils.h"
#include "Core/PGXBuildPlanGenerator.h"
#include "Core/PGXScaffoldExecutor.h"
#include "Core/PGXScaffoldLogger.h"
#include "Templates/PGXBuiltInTemplates.h"
#include "UI/SPGXScaffoldHierarchyTree.h"

#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Views/SHeaderRow.h"

#include "Style/PGXVisualTokens.h"
#include "Style/PGXEditorStyle.h"
#include "Widgets/SPGXPremiumShell.h"
#include "Widgets/SPGXSectionDivider.h"
#include "Widgets/SPGXKPIChip.h"
#include "Widgets/SPGXStatusBadge.h"
#include "Notifications/PGXEditorNotification.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "PGXScaffoldTab"

namespace
{
int32 CountCheckedNodesRecursive(
	const TArray<TSharedPtr<FPGXScaffoldTreeNode>>& Nodes,
	TSet<const FPGXScaffoldTreeNode*>& Visited)
{
	int32 Count = 0;
	for (const TSharedPtr<FPGXScaffoldTreeNode>& Node : Nodes)
	{
		if (!Node.IsValid() || Visited.Contains(Node.Get()))
		{
			continue;
		}
		Visited.Add(Node.Get());
		if (Node->bChecked)
		{
			++Count;
		}
		Count += CountCheckedNodesRecursive(Node->Children, Visited);
	}
	return Count;
}
} // namespace

void SPGXScaffoldTab::Construct(const FArguments& /*InArgs*/)
{
	// EN: Initialize pipeline components
	// ES: Inicializar componentes del pipeline
	Analyzer = MakeShared<FPGXProjectAnalyzer>();
	Resolver = MakeShared<FPGXHierarchyResolver>();
	Validator = MakeShared<FPGXScaffoldValidator>();
	PlanGenerator = MakeShared<FPGXBuildPlanGenerator>();
	Executor = MakeShared<FPGXScaffoldExecutor>();
	Logger = MakeShared<FPGXScaffoldLogger>();

	// EN: Register built-in templates if not already done
	// ES: Registrar templates built-in si no se ha hecho
	FPGXScaffoldTemplateRegistry& Registry = FPGXScaffoldTemplateRegistry::Get();
	if (Registry.GetAllTemplates().Num() == 0)
	{
		FPGXBuiltInTemplates::RegisterAll(Registry);
	}

	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PGXScaffold")))
	{
		PluginVersionString = Plugin->GetDescriptor().VersionName;
	}
	if (PluginVersionString.IsEmpty())
	{
		PluginVersionString = TEXT("0.4.0");
	}

	// EN: Analyze project
	// ES: Analizar proyecto
	ProjectInfo = Analyzer->Analyze();

	// EN: Default category selection
	// ES: Seleccion de categoria por defecto
	TArray<FName> Categories = Registry.GetCategories();
	if (Categories.Num() > 0)
	{
		SelectedCategory = Categories[0];
	}

	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());

	ChildSlot
	[
		SNew(SPGXPremiumShell)
		.SystemColor(PGX::System::Scaffold)
		.Title(LOCTEXT("PanelTitle", "PGX Scaffold"))
		.Subtitle(LOCTEXT("PanelSubtitle", "Automated Project Scaffolding"))
		.Icon(FPGXEditorStyle::Get().GetBrush("PGXEditor.Icon.Scaffold"))
		.bShowFooter(true)
		.StatusText_Lambda([WeakSelf]() -> FText
		{
			TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
			if (!Self.IsValid())
			{
				return FText::GetEmpty();
			}

			TSharedPtr<const FPGXScaffoldTemplate> Template = Self->GetSelectedTemplate();
			const FString TemplateName = Template.IsValid() ? Template->DisplayName.ToString() : TEXT("None");

			int32 ItemCount = 0;
			if (Template.IsValid())
			{
				TSet<const FPGXScaffoldTreeNode*> Visited;
				ItemCount = CountCheckedNodesRecursive(Self->TreeRootNodes, Visited);
			}

			return FText::Format(LOCTEXT("Footer", "PGXScaffold v{0} | Template: {1} | Selected: {2}"),
				FText::FromString(Self->PluginVersionString),
				FText::FromString(TemplateName),
				FText::AsNumber(ItemCount));
		})
		.Content()
		[
			SAssignNew(PhaseSwitcher, SWidgetSwitcher)
				.WidgetIndex_Lambda([WeakSelf]() -> int32
				{
					TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
					return Self.IsValid() ? Self->CurrentPhase : 0;
				})

			+ SWidgetSwitcher::Slot() [ BuildPhaseA() ]
			+ SWidgetSwitcher::Slot() [ BuildPhaseB() ]
			+ SWidgetSwitcher::Slot() [ BuildPhaseC() ]
		]
	];
}

SPGXScaffoldTab::~SPGXScaffoldTab()
{
}

TSharedPtr<const FPGXScaffoldTemplate> SPGXScaffoldTab::GetSelectedTemplate() const
{
	if (SelectedTemplateId.IsNone())
	{
		return nullptr;
	}
	return FPGXScaffoldTemplateRegistry::Get().FindTemplateShared(SelectedTemplateId);
}

// ============================================================================
// Phase A: Template Selection
// ============================================================================

TSharedRef<SWidget> SPGXScaffoldTab::BuildPhaseA()
{
	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());

	TSharedRef<SVerticalBox> PhaseAWidget = SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
		[
			SNew(SPGXSectionDivider)
				.Title(LOCTEXT("PhaseATitle", "Phase A: Select Template"))
		]

		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(PGX::Spacing::MD)
		[
			SNew(SHorizontalBox)

			// EN: Category list (left) / ES: Lista de categorias (izquierda)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(180.0f)
				[
					BuildCategoryList()
				]
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM, 0.0f)
			[
				SNew(SSpacer)
			]

			// EN: Template cards (right) / ES: Cards de templates (derecha)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(TemplateCardsBox, SVerticalBox)
				]
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD).HAlign(HAlign_Right)
		[
			SNew(SButton)
				.Text(LOCTEXT("NextA", "Next >"))
				.IsEnabled_Lambda([WeakSelf]() -> bool
				{
					TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
					return Self.IsValid() && Self->GetSelectedTemplate().IsValid();
				})
				.OnClicked_Lambda([WeakSelf]() -> FReply
				{
					if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
					{
						Self->GoToPhase(1);
					}
					return FReply::Handled();
				})
		];

	// EN: Populate template cards after SAssignNew has resolved
	// ES: Poblar cards de templates despues de que SAssignNew se resuelva
	RefreshCategoryList();
	RefreshTemplateCards();

	return PhaseAWidget;
}

TSharedRef<SWidget> SPGXScaffoldTab::BuildCategoryList()
{
	return SAssignNew(CategoryListBox, SVerticalBox);
}

void SPGXScaffoldTab::RefreshCategoryList()
{
	if (!CategoryListBox.IsValid()) { return; }
	CategoryListBox->ClearChildren();

	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());
	const TArray<FName> Categories = FPGXScaffoldTemplateRegistry::Get().GetCategories();

	for (const FName& Cat : Categories)
	{
		CategoryListBox->AddSlot().AutoHeight().Padding(2.0f)
		[
			SNew(SButton)
				.Text(FText::FromName(Cat))
				.OnClicked_Lambda([WeakSelf, Cat]() -> FReply
				{
					if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
					{
						Self->OnCategorySelected(Cat);
					}
					return FReply::Handled();
				})
		];
	}
}

void SPGXScaffoldTab::OnCategorySelected(FName Category)
{
	SelectedCategory = Category;
	RefreshTemplateCards();
}

void SPGXScaffoldTab::OnTemplateSelected(FName TemplateId)
{
	SelectedTemplateId = TemplateId;
	TSharedPtr<const FPGXScaffoldTemplate> Template = GetSelectedTemplate();

	// EN: Initialize variable values from defaults
	// ES: Inicializar valores de variables desde defaults
	VariableValues.Empty();
	TreeRootNodes.Empty();

	if (Template.IsValid())
	{
		for (const auto& Pair : Template->DefaultVariables)
		{
			VariableValues.Add(Pair.Key, Pair.Value);
		}

		// EN: Build tree from template
		// ES: Construir arbol desde template
		if (Resolver.IsValid())
		{
			TreeRootNodes = Resolver->BuildTree(*Template);
		}
	}

	bValidationPassed = false;
	bPlanExecuted = false;
	ValidationResults.Empty();
	CurrentPlan.Reset();
}

void SPGXScaffoldTab::RefreshTemplateCards()
{
	if (!TemplateCardsBox.IsValid()) { return; }
	TemplateCardsBox->ClearChildren();

	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());
	TArray<const FPGXScaffoldTemplate*> Templates = FPGXScaffoldTemplateRegistry::Get().GetTemplatesByCategory(SelectedCategory);

	for (const FPGXScaffoldTemplate* T : Templates)
	{
		if (!T) { continue; }
		const FName CardTemplateId = T->TemplateId;
		const bool bIsSelected = (SelectedTemplateId == CardTemplateId);

		TemplateCardsBox->AddSlot().AutoHeight().Padding(PGX::Spacing::SM)
		[
			SNew(SBorder)
				// Use the shared premium card brush for template entries.
				.BorderImage(FPGXEditorStyle::Get().GetBrush("PGXEditor.Premium.Card"))
				.Padding(PGX::Spacing::MD)
				.BorderBackgroundColor(bIsSelected ? FSlateColor(PGX::System::Scaffold) : FSlateColor(PGX::Surface::Raised))
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)
					[
						SNew(STextBlock)
							.Text(T->DisplayName)
							.Font(PGX::Font::SectionHeader())
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(STextBlock)
							.Text(FText::Format(LOCTEXT("ItemCount", "{0} items"), FText::AsNumber(T->GetItemCount())))
							.Font(PGX::Font::BodySmall())
							.ColorAndOpacity(PGX::Text::Muted)
					]
				]

				+ SVerticalBox::Slot().AutoHeight().Padding(0, PGX::Spacing::SM, 0, 0)
				[
					SNew(STextBlock)
						.Text(T->Description)
						.Font(PGX::Font::Body())
						.AutoWrapText(true)
				]

				+ SVerticalBox::Slot().AutoHeight().Padding(0, PGX::Spacing::MD, 0, 0).HAlign(HAlign_Right)
				[
					SNew(SButton)
						.Text(bIsSelected ? LOCTEXT("Selected", "Selected") : LOCTEXT("Select", "Select"))
						.IsEnabled(!bIsSelected)
						.OnClicked_Lambda([WeakSelf, CardTemplateId]() -> FReply
						{
							if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
							{
								Self->OnTemplateSelected(CardTemplateId);
								Self->RefreshTemplateCards();
							}
							return FReply::Handled();
						})
				]
			]
		];
	}
}

// ============================================================================
// Phase B: Configuration + Validation
// ============================================================================

TSharedRef<SWidget> SPGXScaffoldTab::BuildPhaseB()
{
	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
		[
			SNew(SPGXSectionDivider)
				.Title(LOCTEXT("PhaseBTitle", "Phase B: Configure & Validate"))
		]

		// EN: Variables / ES: Variables
		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
		[
			SAssignNew(VariableFieldsBox, SVerticalBox)
		]

		// EN: Hierarchy tree / ES: Arbol de jerarquia
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(PGX::Spacing::MD)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(TreeBox, SVerticalBox)
			]
		]

		// EN: Validation results / ES: Resultados de validacion
		+ SVerticalBox::Slot().AutoHeight().MaxHeight(150.0f).Padding(PGX::Spacing::MD)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(ValidationBox, SVerticalBox)
			]
		]

		// EN: Navigation buttons / ES: Botones de navegacion
		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
					.Text(LOCTEXT("BackB", "< Back"))
					.OnClicked_Lambda([WeakSelf]() -> FReply
					{
						if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
						{
							Self->GoToPhase(0);
						}
						return FReply::Handled();
					})
			]

			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SSpacer)
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM, 0.0f)
			[
				SNew(SButton)
					.Text(LOCTEXT("Validate", "Validate"))
					.OnClicked_Lambda([WeakSelf]() -> FReply
					{
						if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
						{
							Self->OnValidateClicked();
						}
						return FReply::Handled();
					})
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM, 0.0f)
			[
				SNew(SButton)
					.Text(LOCTEXT("NextB", "Next >"))
					.IsEnabled_Lambda([WeakSelf]() -> bool
					{
						TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
						return Self.IsValid() && Self->bValidationPassed;
					})
					.OnClicked_Lambda([WeakSelf]() -> FReply
					{
						TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
						if (!Self.IsValid())
						{
							return FReply::Handled();
						}

						TSharedPtr<const FPGXScaffoldTemplate> Template = Self->GetSelectedTemplate();
						if (Template.IsValid() && Self->Resolver.IsValid() && Self->PlanGenerator.IsValid())
						{
							TArray<FPGXScaffoldTemplateItem> Items = Self->Resolver->GetSelectedItems(Self->TreeRootNodes);
							FPGXScaffoldBuildPlan Plan = Self->PlanGenerator->Generate(
								Items, Self->VariableValues, Self->ProjectInfo.ContentDir, Template->TemplateId);
							if (Plan.Steps.IsEmpty())
							{
								UPGXEditorNotification::ShowError(LOCTEXT("PlanGenFail", "Failed to build valid execution plan; check validation errors."));
								Self->bValidationPassed = false;
								return FReply::Handled();
							}
							Self->CurrentPlan = MakeShared<FPGXScaffoldBuildPlan>(MoveTemp(Plan));
							Self->bPlanExecuted = false;
							Self->RefreshPlanReview();
						}
						Self->GoToPhase(2);
						return FReply::Handled();
					})
			]
		];
}

void SPGXScaffoldTab::OnValidateClicked()
{
	TSharedPtr<const FPGXScaffoldTemplate> Template = GetSelectedTemplate();
	if (!Template.IsValid() || !Resolver.IsValid() || !Validator.IsValid() || !Analyzer.IsValid())
	{
		return;
	}

	// EN: Refresh project info
	// ES: Refrescar info del proyecto
	Analyzer->InvalidateCache();
	ProjectInfo = Analyzer->Analyze();

	TArray<FPGXScaffoldTemplateItem> Items = Resolver->GetSelectedItems(TreeRootNodes);
	ValidationResults = Validator->Validate(Items, VariableValues, ProjectInfo, Template->TemplateId);
	bValidationPassed = !Validator->HasErrors();

	RefreshValidation();
}

void SPGXScaffoldTab::RefreshVariableFields()
{
	TSharedPtr<const FPGXScaffoldTemplate> Template = GetSelectedTemplate();
	if (!VariableFieldsBox.IsValid() || !Template.IsValid()) { return; }
	VariableFieldsBox->ClearChildren();

	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());

	for (const auto& Pair : Template->DefaultVariables)
	{
		const FString VarName = Pair.Key;
		const FText* DisplayName = Template->VariableDisplayNames.Find(VarName);
		FText Label = DisplayName ? *DisplayName : FText::FromString(VarName);

		VariableFieldsBox->AddSlot().AutoHeight().Padding(PGX::Spacing::SM)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(120.0f)
				[
					SNew(STextBlock)
						.Text(Label)
						.Font(PGX::Font::Body())
				]
			]

			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SEditableTextBox)
					.Text(FText::FromString(VariableValues.FindOrAdd(VarName, Pair.Value)))
					.OnTextChanged_Lambda([WeakSelf, VarName](const FText& NewText)
					{
						if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
						{
							Self->VariableValues.FindOrAdd(VarName) = NewText.ToString();
							Self->bValidationPassed = false;
						}
					})
					.OnTextCommitted_Lambda([WeakSelf, VarName](const FText& NewText, ETextCommit::Type)
					{
						if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
						{
							Self->VariableValues.FindOrAdd(VarName) = NewText.ToString();
							Self->bValidationPassed = false;
						}
					})
			]
		];
	}
}

void SPGXScaffoldTab::RefreshTree()
{
	if (!TreeBox.IsValid()) { return; }
	TreeBox->ClearChildren();

	if (TreeRootNodes.Num() == 0) { return; }

	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());

	TreeBox->AddSlot().AutoHeight()
	[
		SNew(SPGXScaffoldHierarchyTree)
			.RootNodes(TreeRootNodes)
			.OnNodeToggled_Lambda([WeakSelf]()
			{
				if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
				{
					Self->bValidationPassed = false;
				}
			})
	];
}

void SPGXScaffoldTab::RefreshValidation()
{
	if (!ValidationBox.IsValid()) { return; }
	ValidationBox->ClearChildren();

	for (const auto& R : ValidationResults)
	{
		FLinearColor Color;
		FString Prefix;
		switch (R.Severity)
		{
		case EPGXScaffoldSeverity::Info:    Color = PGX::Semantic::Info;  Prefix = TEXT("INFO"); break;
		case EPGXScaffoldSeverity::Warning: Color = PGX::Semantic::Warn;  Prefix = TEXT("WARN"); break;
		case EPGXScaffoldSeverity::Error:   Color = PGX::Semantic::Error; Prefix = TEXT("ERROR"); break;
		case EPGXScaffoldSeverity::Fatal:   Color = PGX::Semantic::Error; Prefix = TEXT("FATAL"); break;
		}

		TSharedRef<SVerticalBox> MessageCol = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
					.Text(R.Message)
					.Font(PGX::Font::BodySmall())
					.AutoWrapText(true)
			];

		if (!R.Suggestion.IsEmpty())
		{
			MessageCol->AddSlot().AutoHeight().Padding(0.0f, 1.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
					.Text(R.Suggestion)
					.Font(PGX::Font::Caption())
					.ColorAndOpacity(PGX::Text::Muted)
					.AutoWrapText(true)
			];
		}

		ValidationBox->AddSlot().AutoHeight().Padding(2.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, PGX::Spacing::SM, 0).VAlign(VAlign_Top)
			[
				SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("[%s]"), *Prefix)))
					.Font(PGX::Font::BodySmall())
					.ColorAndOpacity(Color)
			]

			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				MessageCol
			]
		];
	}
}

// ============================================================================
// Phase C: Review + Execute
// ============================================================================

TSharedRef<SWidget> SPGXScaffoldTab::BuildPhaseC()
{
	TWeakPtr<SPGXScaffoldTab> WeakSelf = StaticCastSharedRef<SPGXScaffoldTab>(AsShared());

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
		[
			SNew(SPGXSectionDivider)
				.Title(LOCTEXT("PhaseCTitle", "Phase C: Review & Execute"))
		]

		// EN: KPI bar / ES: Barra KPI
		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM)
			[
				SNew(SPGXKPIChip)
					.Label(LOCTEXT("KPIFolders", "Folders"))
					.Value_Lambda([WeakSelf]() -> FText
					{
						TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
						return FText::AsNumber((Self.IsValid() && Self->CurrentPlan.IsValid()) ? Self->CurrentPlan->CountByType(EPGXScaffoldActionType::CreateFolder) : 0);
					})
					.AccentColor(PGX::System::Scaffold)
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM)
			[
				SNew(SPGXKPIChip)
					.Label(LOCTEXT("KPIAssets", "Assets"))
					.Value_Lambda([WeakSelf]() -> FText
					{
						TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
						int32 N = 0;
						if (Self.IsValid() && Self->CurrentPlan.IsValid())
						{
							N = Self->CurrentPlan->CountByType(EPGXScaffoldActionType::CreateDataAsset) +
								Self->CurrentPlan->CountByType(EPGXScaffoldActionType::CreateBlueprint);
						}
						return FText::AsNumber(N);
					})
					.AccentColor(PGX::Semantic::Info)
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM)
			[
				SNew(SPGXKPIChip)
					.Label(LOCTEXT("KPITotal", "Total Steps"))
					.Value_Lambda([WeakSelf]() -> FText
					{
						TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
						return FText::AsNumber((Self.IsValid() && Self->CurrentPlan.IsValid()) ? Self->CurrentPlan->Steps.Num() : 0);
					})
					.AccentColor(PGX::Semantic::Good)
			]
		]

		// EN: Plan steps (SListView with color-coded badges) / ES: Pasos del plan (SListView con badges de color)
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(PGX::Spacing::MD)
		[
			SAssignNew(PlanStepsListView, SListView<TSharedPtr<FPGXScaffoldPlanStepRow>>)
				.ListItemsSource(&PlanStepRows)
				.OnGenerateRow(this, &SPGXScaffoldTab::OnGeneratePlanRow)
				.HeaderRow(
					SNew(SHeaderRow)
					+ SHeaderRow::Column("Step").DefaultLabel(LOCTEXT("Col_Step", "#")).FixedWidth(40)
					+ SHeaderRow::Column("Type").DefaultLabel(LOCTEXT("Col_Type", "Type")).FixedWidth(80)
					+ SHeaderRow::Column("Path").DefaultLabel(LOCTEXT("Col_Path", "Path")).FillWidth(1.0f)
					+ SHeaderRow::Column("Status").DefaultLabel(LOCTEXT("Col_Status", "Status")).FixedWidth(80)
				)
		]

		// EN: Navigation buttons / ES: Botones de navegacion
		+ SVerticalBox::Slot().AutoHeight().Padding(PGX::Spacing::MD)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
					.Text(LOCTEXT("BackC", "< Back"))
					.OnClicked_Lambda([WeakSelf]() -> FReply
					{
						if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
						{
							Self->GoToPhase(1);
						}
						return FReply::Handled();
					})
			]

			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SSpacer)
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM, 0.0f)
			[
				SNew(SButton)
					.Text(LOCTEXT("ExportJSON", "Export JSON"))
					.IsEnabled_Lambda([WeakSelf]() -> bool
					{
						TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
						return Self.IsValid() && Self->CurrentPlan.IsValid() && !Self->CurrentPlan->Steps.IsEmpty();
					})
					.OnClicked_Lambda([WeakSelf]() -> FReply
					{
						if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
						{
							Self->OnExportJsonClicked();
						}
						return FReply::Handled();
					})
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(PGX::Spacing::SM, 0.0f)
			[
				SNew(SButton)
					.Text(LOCTEXT("Execute", "Execute"))
					.IsEnabled_Lambda([WeakSelf]() -> bool
					{
						TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin();
						return Self.IsValid()
							&& Self->CurrentPlan.IsValid()
							&& !Self->CurrentPlan->Steps.IsEmpty()
							&& !Self->bPlanExecuted;
					})
					.OnClicked_Lambda([WeakSelf]() -> FReply
					{
						if (TSharedPtr<SPGXScaffoldTab> Self = WeakSelf.Pin())
						{
							Self->OnExecuteClicked();
						}
						return FReply::Handled();
					})
			]
		];
}

void SPGXScaffoldTab::RefreshPlanReview()
{
	PlanStepRows.Empty();

	if (!CurrentPlan.IsValid()) { return; }

	FAssetRegistryModule* ARModule = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry"));
	const FString ContentDir = ProjectInfo.ContentDir.IsEmpty()
		? FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())
		: ProjectInfo.ContentDir;

	for (const auto& Step : CurrentPlan->Steps)
	{
		TSharedPtr<FPGXScaffoldPlanStepRow> Row = MakeShared<FPGXScaffoldPlanStepRow>();
		Row->Step = Step;

		if (Step.Status == EPGXScaffoldStepStatus::Pending)
		{
			if (Step.ActionType == EPGXScaffoldActionType::CreateFolder)
			{
				Row->bWillSkip = IFileManager::Get().DirectoryExists(*Step.AbsolutePath);
			}
			else
			{
				FString NormAbs;
				FString PkgFolder;
				FString AssetName;
				FString LongPkgName;
				if (PGX::Scaffold::PathUtils::TryConvertToSafeContentPackage(
					Step.AbsolutePath, ContentDir, NormAbs, PkgFolder, AssetName, LongPkgName))
				{
					const FString FullAssetPath = FString::Printf(TEXT("%s.%s"), *LongPkgName, *AssetName);
					const bool bInRegistry = ARModule && ARModule->Get().GetAssetByObjectPath(FSoftObjectPath(FullAssetPath)).IsValid();
					Row->bWillSkip = bInRegistry || FPackageName::DoesPackageExist(LongPkgName) || (FindPackage(nullptr, *LongPkgName) != nullptr);
				}
			}
		}

		PlanStepRows.Add(Row);
	}

	if (PlanStepsListView.IsValid())
	{
		PlanStepsListView->RequestListRefresh();
	}
}

TSharedRef<ITableRow> SPGXScaffoldTab::OnGeneratePlanRow(
	TSharedPtr<FPGXScaffoldPlanStepRow> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	// EN: Color by action type / ES: Color por tipo de accion
	FLinearColor TypeColor = PGX::Semantic::Neutral;
	FString TypeStr = TEXT("?");
	switch (Item->Step.ActionType)
	{
	case EPGXScaffoldActionType::CreateFolder:    TypeColor = PGX::System::Scaffold; TypeStr = TEXT("FOLDER"); break;
	case EPGXScaffoldActionType::CreateDataAsset: TypeColor = PGX::Semantic::Info;   TypeStr = TEXT("DA"); break;
	case EPGXScaffoldActionType::CreateBlueprint: TypeColor = PGX::Semantic::Good;   TypeStr = TEXT("BP"); break;
	default: break;
	}

	// EN: Status badge reflects live execution status once executed, or dry-run status while pending
	// ES: El badge de estado refleja el estado real tras ejecutar, o el estado dry-run mientras esta pendiente
	FString StatusStr;
	FLinearColor StatusColor;
	switch (Item->Step.Status)
	{
	case EPGXScaffoldStepStatus::Completed:
		StatusStr = TEXT("OK");
		StatusColor = PGX::Semantic::Good;
		break;
	case EPGXScaffoldStepStatus::Failed:
		StatusStr = TEXT("FAIL");
		StatusColor = PGX::Semantic::Error;
		break;
	case EPGXScaffoldStepStatus::Skipped:
		StatusStr = TEXT("SKIP");
		StatusColor = PGX::Semantic::Warn;
		break;
	case EPGXScaffoldStepStatus::InProgress:
		StatusStr = TEXT("RUN");
		StatusColor = PGX::Semantic::Info;
		break;
	case EPGXScaffoldStepStatus::Pending:
	default:
		if (Item->bWillSkip)
		{
			StatusStr = TEXT("SKIP");
			StatusColor = PGX::Semantic::Warn;
		}
		else
		{
			StatusStr = TEXT("NEW");
			StatusColor = PGX::Semantic::Good;
		}
		break;
	}

	return SNew(STableRow<TSharedPtr<FPGXScaffoldPlanStepRow>>, OwnerTable)
	[
		SNew(SHorizontalBox)

		// EN: Step number / ES: Numero de paso
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(40.0f).VAlign(VAlign_Center).Padding(0, 0, PGX::Spacing::XS, 0)
			[
				SNew(STextBlock)
					.Text(FText::AsNumber(Item->Step.StepIndex + 1))
					.Font(PGX::Font::Mono())
					.ColorAndOpacity(PGX::Text::Muted)
					.Justification(ETextJustify::Right)
			]
		]

		// EN: Type badge / ES: Badge de tipo
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(80.0f).VAlign(VAlign_Center).HAlign(HAlign_Center)
			[
				SNew(SPGXStatusBadge)
					.Shape(EPGXBadgeShape::Pill)
					.Label(FText::FromString(TypeStr))
					.Color(TypeColor)
			]
		]

		// EN: Path / ES: Ruta
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(PGX::Spacing::SM, 0)
		[
			SNew(STextBlock)
				.Text(FText::FromString(Item->Step.AbsolutePath))
				.ToolTipText(FText::FromString(Item->Step.AbsolutePath))
				.Font(PGX::Font::Mono())
				.ColorAndOpacity(PGX::Text::Primary)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		]

		// EN: Status badge / ES: Badge de estado
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(80.0f).VAlign(VAlign_Center).HAlign(HAlign_Center)
			[
				SNew(SPGXStatusBadge)
					.Shape(EPGXBadgeShape::Pill)
					.Label(FText::FromString(StatusStr))
					.Color(StatusColor)
			]
		]
	];
}

void SPGXScaffoldTab::OnExportJsonClicked()
{
	if (!CurrentPlan.IsValid()) { return; }

	const FString JsonStr = CurrentPlan->ToJsonString();
	const FString LogDir = FPaths::ConvertRelativePathToFull(FPGXScaffoldLogger::GetLogDirectory());
	const FString PlanShort = CurrentPlan->PlanId.ToString(EGuidFormats::Digits).Left(8);
	const FString FileName = FString::Printf(TEXT("scaffold_plan_%s_%s.json"),
		*FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")), *PlanShort);

	FString NormalizedFilePath;
	if (!FPGXEditorPathGuard::IsSafeFileName(FileName) ||
		!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
			FPaths::Combine(LogDir, FileName),
			FPaths::ProjectDir(),
			NormalizedFilePath,
			nullptr,
			false))
	{
		UPGXEditorNotification::ShowError(LOCTEXT("ExportGuardFail", "Export path rejected by path guard"));
		return;
	}

	IFileManager::Get().MakeDirectory(*LogDir, true);

	FString RevalidatedFilePath;
	if (!FPGXEditorPathGuard::IsWritePathStrictlyUnderRoot(
		NormalizedFilePath,
		FPaths::ProjectDir(),
		RevalidatedFilePath,
		nullptr,
		false))
	{
		UPGXEditorNotification::ShowError(LOCTEXT("ExportGuardRevalidationFail", "Export path became unsafe before write"));
		return;
	}

	if (FFileHelper::SaveStringToFile(JsonStr, *RevalidatedFilePath))
	{
		UPGXEditorNotification::ShowInfo(
			FText::Format(LOCTEXT("ExportOK", "Plan exported to {0}"), FText::FromString(RevalidatedFilePath)));
	}
	else
	{
		UPGXEditorNotification::ShowError(LOCTEXT("ExportFail", "Failed to export plan"));
	}
}

void SPGXScaffoldTab::OnExecuteClicked()
{
	if (!CurrentPlan.IsValid() || !Executor.IsValid() || !Logger.IsValid() || bPlanExecuted) { return; }

	// EN: Start logger session / ES: Iniciar sesion del logger
	Logger->BeginSession(*CurrentPlan);

	// EN: Execute synchronously inside transaction
	// ES: Ejecutar sincronicamente dentro de transaccion
	const FPGXScaffoldExecutionResult Result = Executor->Execute(*CurrentPlan);

	// EN: Log steps / ES: Loggear pasos
	for (const auto& Entry : Result.LogEntries)
	{
		Logger->LogStep(Entry);
	}

	// EN: End logger session / ES: Terminar sesion del logger
	const FString AuditLogPath = Logger->EndSession(Result);

	*CurrentPlan = Result.Plan;
	bPlanExecuted = true;
	bValidationPassed = false;
	if (Analyzer.IsValid())
	{
		Analyzer->InvalidateCache();
	}
	RefreshPlanReview();

	// EN: Show result notification / ES: Mostrar notificacion de resultado
	if (Result.Status == EPGXScaffoldOperationStatus::Completed)
	{
		UPGXEditorNotification::ShowInfo(
			FText::Format(LOCTEXT("ExecOK", "Scaffold completed: {0} created, {1} skipped ({2}ms)"),
				FText::AsNumber(Result.CompletedSteps),
				FText::AsNumber(Result.SkippedSteps),
				FText::FromString(FString::Printf(TEXT("%.0f"), Result.TotalDurationMs))));
	}
	else
	{
		UPGXEditorNotification::ShowError(
			FText::Format(LOCTEXT("ExecFail", "Scaffold failed ({0} completed, {1} failed). Log: {2}"),
				FText::AsNumber(Result.CompletedSteps),
				FText::AsNumber(Result.FailedSteps),
				FText::FromString(AuditLogPath)));
	}
}

// ============================================================================
// Navigation
// ============================================================================

void SPGXScaffoldTab::GoToPhase(int32 Phase)
{
	CurrentPhase = FMath::Clamp(Phase, 0, 2);

	if (CurrentPhase == 0)
	{
		RefreshCategoryList();
		RefreshTemplateCards();
	}
	else if (CurrentPhase == 1)
	{
		RefreshVariableFields();
		RefreshTree();
		RefreshValidation();
	}
	else if (CurrentPhase == 2)
	{
		RefreshPlanReview();
	}
}

#undef LOCTEXT_NAMESPACE

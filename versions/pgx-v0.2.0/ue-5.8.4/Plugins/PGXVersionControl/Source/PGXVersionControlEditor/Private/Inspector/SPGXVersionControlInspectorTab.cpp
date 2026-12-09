// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Inspector/SPGXVersionControlInspectorTab.h"
#include "PGXSourceControlSubsystem.h"
#include "Logging/PGXLogMacros.h"
#include "PGXVersionControlEditor.h"

#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Views/SListView.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Framework/Docking/TabManager.h"
#include "ISettingsModule.h"
#include "ISourceControlModule.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Modules/ModuleManager.h"
#include "Editor.h"
#include "Utils/PGXEditorUtils.h"
#include "Style/PGXVisualTokens.h"
#include "Style/PGXEditorStyle.h"
#include "Widgets/SPGXPremiumShell.h"
#include "Widgets/SPGXSectionDivider.h"
#include "Widgets/SPGXFooterBar.h"
#include "Widgets/SPGXStatusBadge.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "PGXVersionControlInspector"

// EN: VCS system color uses the shared PGX::System::VersionControl token.
// ES: El color del sistema VCS usa el token compartido PGX::System::VersionControl.

// ============================================================================
// EN: Construct / Destructor / ES: Construccion / Destructor
// ============================================================================

void SPGXVersionControlInspectorTab::Construct(const FArguments& /*InArgs*/)
{
	PGX_LOG_INFO(LogPGXVersionControl, TEXT("[VCS] Construct"));

	const TWeakPtr<SPGXVersionControlInspectorTab> WeakSelf = SharedThis(this);

	// EN: S1: Bind changelists-changed delegate with cached weak subsystem and handle
	// ES: S1: Vincular delegate de changelists-changed con weak subsystem y handle cacheados
	if (UPGXSourceControlSubsystem* Sub = GetSubsystem())
	{
		CachedSubsystem = Sub;
		ChangelistsChangedHandle = Sub->GetOnChangelistsChanged().AddSP(
			SharedThis(this), &SPGXVersionControlInspectorTab::OnChangelistsChanged);
	}

	ChildSlot
	[
		SNew(SPGXPremiumShell)
		.SystemColor(PGX::System::VersionControl)
		.Title(LOCTEXT("VCSTitle", "VERSION CONTROL"))
		.Icon(FPGXEditorStyle::Get().GetBrush("PGXEditor.Icon.VersionControlPanel"))
		.bShowFooter(true)
		.TitleRightContent()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, PGX::Spacing::SM, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Refresh", "Refresh"))
				.ToolTipText(LOCTEXT("RefreshTip", "Refresh provider status and changelists"))
				.OnClicked_Lambda([WeakSelf]()
				{
					if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
					{
						Pinned->RefreshData();
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, PGX::Spacing::SM, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("ValidateAll", "Validate All"))
				.ToolTipText(LOCTEXT("ValidateAllTip", "Run PGX pre-commit validation on all pending files"))
				.OnClicked_Lambda([WeakSelf]()
				{
					if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
					{
						Pinned->OnValidateClicked();
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("OpenUESC", "Open UE Source Control"))
				.ToolTipText(LOCTEXT("OpenUESCTip", "Open Unreal Engine Source Control connection dialog"))
				.OnClicked_Lambda([WeakSelf]()
				{
					if (FModuleManager::Get().IsModuleLoaded(TEXT("SourceControl"))
						|| FModuleManager::Get().ModuleExists(TEXT("SourceControl")))
					{
						FModuleManager::LoadModuleChecked<ISourceControlModule>(TEXT("SourceControl")).ShowLoginDialog(
							FSourceControlLoginClosed(),
							ELoginWindowMode::Modeless,
							EOnLoginWindowStartup::PreserveProvider);
					}
					else if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
					{
						Pinned->SetFooterNotice(LOCTEXT("SCUnavailable", "SourceControl module is unavailable."));
					}
					return FReply::Handled();
				})
			]
		]
		.FooterLeftContent()
		[
			SAssignNew(FooterText, STextBlock)
			.Text(LOCTEXT("FooterReady", "Ready"))
			.Font(PGX::Font::Hint())
			.ColorAndOpacity(FSlateColor(PGX::Text::Muted))
		]
		.Content()
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			.Padding(PGX::Spacing::MD)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					BuildProviderStatusSection()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					BuildChangelistSection()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					BuildWorkflowSection()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildQuickActionsSection()
				]
			]
		]
	];

	RefreshData();
}

SPGXVersionControlInspectorTab::~SPGXVersionControlInspectorTab()
{
	PGX_LOG_INFO(LogPGXVersionControl, TEXT("[VCS] Destructor — cleanup"));

	// EN: S1: Unbind changelists-changed delegate using cached weak subsystem and handle
	// ES: S1: Desvincular delegate usando weak subsystem y handle cacheados
	if (ChangelistsChangedHandle.IsValid() && CachedSubsystem.IsValid())
	{
		CachedSubsystem->GetOnChangelistsChanged().Remove(ChangelistsChangedHandle);
	}
	ChangelistsChangedHandle.Reset();
	CachedSubsystem.Reset();
}

void SPGXVersionControlInspectorTab::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	if (bIsModalOpen)
	{
		return;
	}

	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator >= RefreshInterval)
	{
		RefreshAccumulator = 0.0f;
		RefreshData();
	}
}

UPGXSourceControlSubsystem* SPGXVersionControlInspectorTab::GetSubsystem() const
{
	if (CachedSubsystem.IsValid())
	{
		return CachedSubsystem.Get();
	}
	if (GEditor)
	{
		return GEditor->GetEditorSubsystem<UPGXSourceControlSubsystem>();
	}
	return nullptr;
}

void SPGXVersionControlInspectorTab::SetFooterNotice(const FText& Notice)
{
	if (FooterText.IsValid())
	{
		FooterText->SetText(Notice);
	}
}

// ============================================================================
// EN: Section Builders / ES: Constructores de Seccion
// ============================================================================

TSharedRef<SWidget> SPGXVersionControlInspectorTab::BuildProviderStatusSection()
{
	return SNew(SBorder)
		.BorderImage(FPGXEditorStyle::Get().GetBrush("PGXEditor.Premium.Card"))
		.Padding(6.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[ SNew(SPGXSectionDivider).Title(LOCTEXT("SectionProvider", "PROVIDER STATUS")).AccentColor(PGX::System::VersionControl) ]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(LOCTEXT("ProviderLabel2", "PROVIDER"))
						.Font(PGX::Font::CaptionBold())
						.ColorAndOpacity(FSlateColor(PGX::Text::Muted))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(ProviderNameText, STextBlock).Text(LOCTEXT("ProviderNone", "\x2014"))
						.Font(PGX::Font::SubHeader())
					]
				]

				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(LOCTEXT("BranchLabel2", "BRANCH"))
						.Font(PGX::Font::CaptionBold())
						.ColorAndOpacity(FSlateColor(PGX::Text::Muted))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(BranchText, STextBlock).Text(LOCTEXT("BranchUnknown", "\x2014"))
						.Font(PGX::Font::Mono())
					]
				]

				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(LOCTEXT("StatusLabel2", "STATUS"))
						.Font(PGX::Font::CaptionBold())
						.ColorAndOpacity(FSlateColor(PGX::Text::Muted))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(ConnectionStatusText, STextBlock).Text(LOCTEXT("StatusUnknown", "\x2014"))
						.Font(PGX::Font::SubHeader())
					]
				]
			]
		];
}

TSharedRef<SWidget> SPGXVersionControlInspectorTab::BuildChangelistSection()
{
	const TWeakPtr<SPGXVersionControlInspectorTab> WeakSelf = SharedThis(this);

	return SNew(SBorder)
		.BorderImage(FPGXEditorStyle::Get().GetBrush("PGXEditor.Premium.Card"))
		.Padding(6.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SPGXSectionDivider)
				.Title(LOCTEXT("SectionCL", "CHANGELISTS"))
				.AccentColor(PGX::System::VersionControl)
				.RightContent()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, PGX::Spacing::SM, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("NewCL", "+ New"))
						.ToolTipText(LOCTEXT("NewCLTip", "Create a new changelist"))
						.OnClicked_Lambda([WeakSelf]()
						{
							if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
							{
								Pinned->OnCreateChangelistClicked();
							}
							return FReply::Handled();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, PGX::Spacing::SM, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("DeleteCL", "Delete"))
						.ToolTipText(LOCTEXT("DeleteCLTip", "Delete selected changelist (moves files to Default)"))
						.OnClicked_Lambda([WeakSelf]()
						{
							if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
							{
								Pinned->OnDeleteChangelistClicked();
							}
							return FReply::Handled();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.Text(LOCTEXT("RenameCL", "Rename"))
						.ToolTipText(LOCTEXT("RenameCLTip", "Rename selected changelist"))
						.OnClicked_Lambda([WeakSelf]()
						{
							if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
							{
								Pinned->OnRenameChangelistClicked();
							}
							return FReply::Handled();
						})
					]
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.MinDesiredHeight(120.0f)
				.MaxDesiredHeight(300.0f)
				[
					SAssignNew(ChangelistListView, SListView<TSharedPtr<FPGXChangelist>>)
					.ListItemsSource(&ChangelistItems)
					.OnGenerateRow(this, &SPGXVersionControlInspectorTab::GenerateChangelistRow)
					.OnSelectionChanged_Lambda([WeakSelf](TSharedPtr<FPGXChangelist> InItem, ESelectInfo::Type)
					{
						if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
						{
							if (Pinned->bUpdatingSelection)
							{
								return;
							}
							Pinned->SelectedChangelist = InItem;
							Pinned->SelectedChangelistGuid = InItem.IsValid() ? InItem->Guid : FGuid();
							Pinned->UpdateWorkflowPreview(Pinned->GetSubsystem());
						}
					})
				]
			]
		];
}

TSharedRef<SWidget> SPGXVersionControlInspectorTab::BuildWorkflowSection()
{
	const TWeakPtr<SPGXVersionControlInspectorTab> WeakSelf = SharedThis(this);

	return SNew(SBorder)
		.BorderImage(FPGXEditorStyle::Get().GetBrush("PGXEditor.Premium.Card"))
		.Padding(6.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[ SNew(SPGXSectionDivider).Title(LOCTEXT("SectionWorkflow", "PGX WORKFLOW")).AccentColor(PGX::System::VersionControl) ]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("SystemsDetected", "Systems:"))
					.Font(PGX::Font::Badge())
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SAssignNew(SystemTagsBox, SWrapBox)
					.UseAllottedSize(true)
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(STextBlock).Text(LOCTEXT("SuggestedPrefix", "Suggested prefix:"))
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SAssignNew(SuggestedPrefixText, STextBlock).Text(LOCTEXT("NoPrefix", "(none)"))
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(STextBlock).Text(LOCTEXT("Template", "Template:"))
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SAssignNew(TemplateText, STextBlock)
					.Text(LOCTEXT("NoTemplate", "(none)"))
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(PGX::Semantic::Info))
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 2.0f)
			[
				SNew(SSeparator)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, PGX::Spacing::SM, 0.0f, PGX::Spacing::SM)
			[
				SNew(SPGXSectionDivider)
				.Title(LOCTEXT("SectionValidation", "PRE-COMMIT VALIDATION"))
				.AccentColor(PGX::System::VersionControl)
				.RightContent()
				[
					SNew(SButton)
					.Text(LOCTEXT("Validate", "Validate"))
					.OnClicked_Lambda([WeakSelf]()
					{
						if (const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin())
						{
							Pinned->OnValidateClicked();
						}
						return FReply::Handled();
					})
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SAssignNew(ValidationResultsBox, SVerticalBox)
			]
		];
}

TSharedRef<SWidget> SPGXVersionControlInspectorTab::BuildQuickActionsSection()
{
	const TWeakPtr<SPGXVersionControlInspectorTab> WeakSelf = SharedThis(this);

	return SNew(SBorder)
		.BorderImage(FPGXEditorStyle::Get().GetBrush("PGXEditor.Premium.Card"))
		.Padding(6.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[ SNew(SPGXSectionDivider).Title(LOCTEXT("SectionQuick", "QUICK ACTIONS")).AccentColor(PGX::System::VersionControl) ]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(SWrapBox)
				.UseAllottedSize(true)

				+ SWrapBox::Slot().Padding(0.0f, 0.0f, 4.0f, 4.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("OpenSettings", "Open Settings"))
					.ToolTipText(LOCTEXT("OpenSettingsTip", "Open PGX Version Control project settings"))
					.OnClicked_Lambda([]()
					{
						FModuleManager::LoadModuleChecked<ISettingsModule>("Settings")
							.ShowViewer("Project", "PGX", "VersionControl");
						return FReply::Handled();
					})
				]

				+ SWrapBox::Slot().Padding(0.0f, 0.0f, 4.0f, 4.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("CopyTemplate", "Copy Template"))
					.ToolTipText(LOCTEXT("CopyTemplateTip", "Copy selected changelist commit message template to clipboard"))
					.OnClicked_Lambda([WeakSelf]()
					{
						const TSharedPtr<SPGXVersionControlInspectorTab> Pinned = WeakSelf.Pin();
						if (!Pinned.IsValid())
						{
							return FReply::Handled();
						}

						UPGXSourceControlSubsystem* Sub = Pinned->GetSubsystem();
						if (!Sub)
						{
							return FReply::Handled();
						}

						FGuid TargetGuid = Pinned->SelectedChangelistGuid;
						if (!TargetGuid.IsValid() && Pinned->ChangelistItems.Num() > 0 && Pinned->ChangelistItems[0].IsValid())
						{
							TargetGuid = Pinned->ChangelistItems[0]->Guid;
						}

						if (TargetGuid.IsValid())
						{
							const FString Template = Sub->GetCommitTemplate(TargetGuid);
							if (!Template.IsEmpty())
							{
								FPlatformApplicationMisc::ClipboardCopy(*Template);
								Pinned->SetFooterNotice(LOCTEXT("TemplateCopied", "Commit template copied to clipboard."));
								return FReply::Handled();
							}
						}

						Pinned->SetFooterNotice(LOCTEXT("NoTemplateToCopy", "No changelist template available."));
						return FReply::Handled();
					})
				]
			]
		];
}

// ============================================================================
// EN: List View / ES: Vista de Lista
// ============================================================================

TSharedRef<ITableRow> SPGXVersionControlInspectorTab::GenerateChangelistRow(
	TSharedPtr<FPGXChangelist> InItem,
	const TSharedRef<STableViewBase>& InOwnerTable)
{
	const FString DisplayName = InItem.IsValid() ? InItem->DisplayName : TEXT("(invalid)");
	const bool bIsDefault = InItem.IsValid() && InItem->bIsDefault;
	const int32 FileCount = InItem.IsValid() ? InItem->FilePaths.Num() : 0;

	return SNew(STableRow<TSharedPtr<FPGXChangelist>>, InOwnerTable)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 2.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s%s (%d files)"),
					*DisplayName,
					bIsDefault ? TEXT(" [Default]") : TEXT(""),
					FileCount)))
				.Font(bIsDefault
					? PGX::Font::SubHeader()
					: PGX::Font::Body())
			]
		];
}

// ============================================================================
// EN: Refresh & Actions / ES: Refresco & Acciones
// ============================================================================

void SPGXVersionControlInspectorTab::UpdateWorkflowPreview(UPGXSourceControlSubsystem* InSub)
{
	if (!InSub)
	{
		return;
	}

	FGuid TargetGuid = SelectedChangelistGuid;
	if (!TargetGuid.IsValid() && ChangelistItems.Num() > 0 && ChangelistItems[0].IsValid())
	{
		TargetGuid = ChangelistItems[0]->Guid;
	}

	const TArray<FString> Tags = TargetGuid.IsValid()
		? InSub->GetAutoDetectedSystemTagsForChangelist(TargetGuid)
		: InSub->GetAutoDetectedSystemTags();

	if (SystemTagsBox.IsValid())
	{
		SystemTagsBox->ClearChildren();
		if (Tags.IsEmpty())
		{
			SystemTagsBox->AddSlot().Padding(0, 0, 4, 2)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("NoTagsFound", "(none)"))
				.ColorAndOpacity(FSlateColor(PGX::Text::Muted))
			];
		}
		else
		{
			for (const FString& DetectedTag : Tags)
			{
				SystemTagsBox->AddSlot().Padding(0, 0, 4, 2)
				[
					SNew(SBorder)
					.BorderBackgroundColor([]() { FLinearColor C = PGX::System::VersionControl; C.A = 0.3f; return C; }())
					.Padding(FMargin(6.0f, 2.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(DetectedTag))
						.Font(PGX::Font::CaptionBold())
						.ColorAndOpacity(FSlateColor(PGX::System::VersionControl))
					]
				];
			}
		}
	}

	if (SuggestedPrefixText.IsValid())
	{
		FString Prefix;
		for (const FString& TagName : Tags)
		{
			Prefix += FString::Printf(TEXT("[%s]"), *TagName);
		}
		SuggestedPrefixText->SetText(Prefix.IsEmpty()
			? LOCTEXT("NoPrefixCalc", "(none)")
			: FText::FromString(Prefix));
	}

	if (TemplateText.IsValid())
	{
		const FString PreviewTemplate = TargetGuid.IsValid() ? InSub->GetCommitTemplate(TargetGuid) : FString();
		TemplateText->SetText(PreviewTemplate.IsEmpty()
			? LOCTEXT("NoTemplate", "(none)")
			: FText::FromString(PreviewTemplate));
	}
}

void SPGXVersionControlInspectorTab::RefreshData()
{
	UPGXSourceControlSubsystem* Sub = GetSubsystem();
	if (!Sub)
	{
		return;
	}

	const FString ProviderName = Sub->GetProviderName();
	const FString BranchName = Sub->GetCurrentBranch();
	const bool bConnected = Sub->IsProviderConnected();

	if (ProviderNameText.IsValid())
	{
		ProviderNameText->SetText(FText::FromString(ProviderName));
	}
	if (BranchText.IsValid())
	{
		BranchText->SetText(FText::FromString(BranchName));
	}
	if (ConnectionStatusText.IsValid())
	{
		ConnectionStatusText->SetText(bConnected
			? LOCTEXT("Connected", "Connected")
			: LOCTEXT("Disconnected", "Disconnected"));
		ConnectionStatusText->SetColorAndOpacity(bConnected
			? FSlateColor(PGX::Semantic::Good)
			: FSlateColor(PGX::Semantic::Error));
	}

	// EN: Preserve selected changelist GUID across refresh / ES: Preservar GUID seleccionado entre refrescos
	ChangelistItems.Empty();
	TSharedPtr<FPGXChangelist> RestoredSelection;
	for (const FPGXChangelist& CL : Sub->GetChangelistsSnapshot())
	{
		TSharedPtr<FPGXChangelist> Item = MakeShared<FPGXChangelist>(CL);
		if (SelectedChangelistGuid.IsValid() && CL.Guid == SelectedChangelistGuid)
		{
			RestoredSelection = Item;
		}
		ChangelistItems.Add(MoveTemp(Item));
	}

	if (RestoredSelection.IsValid())
	{
		SelectedChangelist = RestoredSelection;
	}
	else if (ChangelistItems.Num() > 0)
	{
		SelectedChangelist = ChangelistItems[0];
		SelectedChangelistGuid = SelectedChangelist->Guid;
	}
	else
	{
		SelectedChangelist.Reset();
		SelectedChangelistGuid.Invalidate();
	}

	if (ChangelistListView.IsValid())
	{
		TGuardValue<bool> SelectionGuard(bUpdatingSelection, true);
		ChangelistListView->RequestListRefresh();
		if (SelectedChangelist.IsValid())
		{
			ChangelistListView->SetSelection(SelectedChangelist, ESelectInfo::Direct);
		}
	}

	UpdateWorkflowPreview(Sub);

	if (FooterText.IsValid())
	{
		const int32 ActiveTagCount = SelectedChangelistGuid.IsValid()
			? Sub->GetAutoDetectedSystemTagsForChangelist(SelectedChangelistGuid).Num()
			: Sub->GetAutoDetectedSystemTags().Num();
		const FString FooterStr = bConnected
			? FString::Printf(TEXT("%s — %s — %d changelists — %d tags"),
				*ProviderName, *BranchName,
				ChangelistItems.Num(), ActiveTagCount)
			: TEXT("Disconnected");
		FooterText->SetText(FText::FromString(FooterStr));
	}
}

void SPGXVersionControlInspectorTab::OnChangelistsChanged()
{
	RefreshData();
}

void SPGXVersionControlInspectorTab::OnValidateClicked()
{
	PGX_LOG_INFO(LogPGXVersionControl, TEXT("[VCS] Validate clicked"));
	UPGXSourceControlSubsystem* Sub = GetSubsystem();
	if (!Sub || !ValidationResultsBox.IsValid())
	{
		return;
	}

	CachedValidationIssues = Sub->ValidatePending();
	ValidationResultsBox->ClearChildren();

	if (CachedValidationIssues.IsEmpty())
	{
		ValidationResultsBox->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 2.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("AllPassed", "All checks passed."))
				.ColorAndOpacity(FSlateColor(PGX::Semantic::Good))
			];
		SetFooterNotice(LOCTEXT("ValidationPassedNotice", "Pre-commit validation passed (0 issues)."));
		return;
	}

	for (const FPGXValidationIssue& Issue : CachedValidationIssues)
	{
		FLinearColor Color;
		FString Icon;
		switch (Issue.Severity)
		{
		case EPGXValidationSeverity::Error:   Color = PGX::Semantic::Error; Icon = TEXT("X"); break;
		case EPGXValidationSeverity::Warning: Color = PGX::Semantic::Warn;  Icon = TEXT("!"); break;
		default:                              Color = PGX::Semantic::Info;  Icon = TEXT("i"); break;
		}

		const TCHAR* ConfidenceStr = (Issue.Confidence == EPGXValidationConfidence::Operational)
			? TEXT("Operational")
			: TEXT("Heuristic");
		const FString LocationSuffix = (Issue.LineNumber != INDEX_NONE)
			? FString::Printf(TEXT("%s:%d"), *FPaths::GetCleanFilename(Issue.FilePath), Issue.LineNumber)
			: FPaths::GetCleanFilename(Issue.FilePath);

		ValidationResultsBox->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 1.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Icon))
					.ColorAndOpacity(FSlateColor(Color))
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("[%s] %s — %s (%s)"),
						ConfidenceStr, *Issue.RuleId, *Issue.Message, *LocationSuffix)))
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(Color))
				]
			];
	}

	SetFooterNotice(FText::Format(
		LOCTEXT("ValidationIssuesNotice", "Validation completed with {0} issue(s)."),
		FText::AsNumber(CachedValidationIssues.Num())));
}

void SPGXVersionControlInspectorTab::OnCreateChangelistClicked()
{
	UPGXSourceControlSubsystem* Sub = GetSubsystem();
	if (!Sub)
	{
		return;
	}

	TSet<FString> ExistingNames;
	for (const FPGXChangelist& Existing : Sub->GetChangelistsSnapshot())
	{
		ExistingNames.Add(Existing.DisplayName);
	}

	int32 Suffix = 1;
	FString CandidateName;
	do
	{
		CandidateName = FString::Printf(TEXT("Changelist %d"), Suffix++);
	}
	while (ExistingNames.Contains(CandidateName));

	PGX_LOG_INFO(LogPGXVersionControl, TEXT("[VCS] Create changelist '%s'"), *CandidateName);
	const FGuid CreatedGuid = Sub->CreateChangelist(CandidateName, TEXT(""));
	if (CreatedGuid.IsValid())
	{
		SelectedChangelistGuid = CreatedGuid;
		// RefreshData runs automatically via OnChangelistsChanged delegate; select the newly created item explicitly
		RefreshData();
	}
	else
	{
		SetFooterNotice(FText::FromString(Sub->GetLastOperationResult().Message));
	}
}

void SPGXVersionControlInspectorTab::OnDeleteChangelistClicked()
{
	UPGXSourceControlSubsystem* Sub = GetSubsystem();
	if (!Sub || !SelectedChangelist.IsValid())
	{
		return;
	}

	if (SelectedChangelist->bIsDefault)
	{
		PGX_LOG_WARNING(LogPGXVersionControl, TEXT("Cannot delete the default changelist."));
		SetFooterNotice(LOCTEXT("CannotDeleteDefault", "Default changelist cannot be deleted."));
		return;
	}

	const FGuid DeletedGuid = SelectedChangelist->Guid;
	if (Sub->DeleteChangelist(DeletedGuid))
	{
		SelectedChangelist.Reset();
		SelectedChangelistGuid.Invalidate();
	}
	else
	{
		SetFooterNotice(FText::FromString(Sub->GetLastOperationResult().Message));
	}
}

void SPGXVersionControlInspectorTab::OnRenameChangelistClicked()
{
	UPGXSourceControlSubsystem* Sub = GetSubsystem();
	if (!Sub || !SelectedChangelist.IsValid() || !GEditor)
	{
		return;
	}

	if (SelectedChangelist->bIsDefault)
	{
		PGX_LOG_WARNING(LogPGXVersionControl, TEXT("[VCS] Cannot rename the default changelist."));
		SetFooterNotice(LOCTEXT("CannotRenameDefault", "Default changelist cannot be renamed."));
		return;
	}

	TGuardValue<bool> ModalGuard(bIsModalOpen, true);

	TSharedRef<SWindow> RenameWindow = SNew(SWindow)
		.Title(LOCTEXT("RenameCLTitle", "Rename Changelist"))
		.SizingRule(ESizingRule::Autosized)
		.SupportsMaximize(false)
		.SupportsMinimize(false)
		.IsTopmostWindow(true);

	struct FRenameModalState
	{
		TSharedPtr<SEditableTextBox> NameInput;
		TWeakPtr<SWindow> WeakWindow;
		bool bConfirmed = false;
		FString NewName;
	};
	TSharedRef<FRenameModalState> ModalState = MakeShared<FRenameModalState>();
	ModalState->WeakWindow = RenameWindow;

	const FGuid CapturedGuid = SelectedChangelist->Guid;
	const TWeakObjectPtr<UPGXSourceControlSubsystem> WeakSub(Sub);

	auto CommitRename = [ModalState]()
	{
		if (ModalState->NameInput.IsValid())
		{
			ModalState->NewName = ModalState->NameInput->GetText().ToString().TrimStartAndEnd();
		}
		if (!ModalState->NewName.IsEmpty())
		{
			ModalState->bConfirmed = true;
		}
		if (const TSharedPtr<SWindow> Win = ModalState->WeakWindow.Pin())
		{
			Win->RequestDestroyWindow();
		}
	};

	RenameWindow->SetContent(
		SNew(SBox)
		.MinDesiredWidth(300.0f)
		.Padding(16.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("RenameCLPrompt", "Enter new name:"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
			[
				SAssignNew(ModalState->NameInput, SEditableTextBox)
				.Text(FText::FromString(SelectedChangelist->DisplayName))
				.SelectAllTextWhenFocused(true)
				.OnTextCommitted_Lambda([CommitRename](const FText&, ETextCommit::Type CommitType)
				{
					if (CommitType == ETextCommit::OnEnter)
					{
						CommitRename();
					}
				})
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[ SNullWidget::NullWidget ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("RenameOK", "Rename"))
					.OnClicked_Lambda([CommitRename]()
					{
						CommitRename();
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("RenameCancel", "Cancel"))
					.OnClicked_Lambda([ModalState]()
					{
						if (const TSharedPtr<SWindow> Win = ModalState->WeakWindow.Pin())
						{
							Win->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		]
	);

	GEditor->EditorAddModalWindow(RenameWindow);

	if (ModalState->bConfirmed && !ModalState->NewName.IsEmpty() && WeakSub.IsValid())
	{
		PGX_LOG_INFO(LogPGXVersionControl, TEXT("[VCS] Rename changelist -> '%s'"), *ModalState->NewName);
		if (!WeakSub->RenameChangelist(CapturedGuid, ModalState->NewName))
		{
			SetFooterNotice(FText::FromString(WeakSub->GetLastOperationResult().Message));
		}
	}
}

#undef LOCTEXT_NAMESPACE

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Widgets/SDocWindow.h"
#include "Widgets/SDocTreeView.h"
#include "Widgets/SDocContentView.h"
#include "Widgets/SDocSearchPanel.h"
#include "Render/SDocSlateRenderer.h"
#include "PGXDocsModule.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocSystem.h"
#include "PGXDocsSettings.h"
#include "PGXDocsConfig.h"
#include "Utils/PGXEditorPathGuard.h"
#include "Widgets/SPGXPremiumShell.h"
#include "Style/PGXVisualTokens.h"
#include "Style/PGXEditorStyle.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/AppStyle.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "JsonObjectConverter.h"

#define LOCTEXT_NAMESPACE "PGXDocs"

namespace
{
	void SetValidationReportError(FString* OutError, const FString& Message)
	{
		if (OutError)
		{
			*OutError = Message;
		}
	}
}

bool FPGXDocsValidationReportWriter::ResolveReportPath(
	const FString& ConfiguredPath,
	FString& OutReportPath,
	FString* OutError)
{
	OutReportPath.Reset();
	if (OutError)
	{
		OutError->Reset();
	}

	FString RelativePath = ConfiguredPath;
	RelativePath.ReplaceInline(TEXT("\\"), TEXT("/"));

	// Preserve the historical default while treating every configured path as relative to Saved/PGXDocs.
	const FString LegacyPrefix = TEXT("Saved/PGXDocs/");
	if (RelativePath.StartsWith(LegacyPrefix, ESearchCase::IgnoreCase))
	{
		RelativePath.RightChopInline(LegacyPrefix.Len());
	}

	FString SafeRelativePath;
	if (!FPGXEditorPathGuard::SanitizeRelativeSubPath(RelativePath, SafeRelativePath, OutError))
	{
		return false;
	}

	if (!FPaths::GetExtension(SafeRelativePath).Equals(TEXT("json"), ESearchCase::IgnoreCase))
	{
		SetValidationReportError(OutError, TEXT("Validation report path must use a .json extension."));
		return false;
	}

	const FString ReportRoot = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PGXDocs"));
	const FString CandidatePath = FPaths::Combine(ReportRoot, SafeRelativePath);
	if (!FPGXEditorPathGuard::IsPathStrictlyUnderRoot(CandidatePath, ReportRoot, OutReportPath, OutError))
	{
		return false;
	}

	return true;
}

bool FPGXDocsValidationReportWriter::WriteJsonReport(
	const FString& ConfiguredPath,
	const FString& JsonOutput,
	FString& OutReportPath,
	FString* OutError)
{
	if (!ResolveReportPath(ConfiguredPath, OutReportPath, OutError))
	{
		return false;
	}

	IFileManager& FileManager = IFileManager::Get();
	const FString ParentDirectory = FPaths::GetPath(OutReportPath);
	if (!FileManager.MakeDirectory(*ParentDirectory, true) && !FileManager.DirectoryExists(*ParentDirectory))
	{
		SetValidationReportError(OutError, FString::Printf(
			TEXT("Failed to create validation report directory '%s'."), *ParentDirectory));
		return false;
	}

	const FString TempPath = FString::Printf(TEXT("%s.%s.tmp"),
		*OutReportPath, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	if (!FFileHelper::SaveStringToFile(JsonOutput, *TempPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		FileManager.Delete(*TempPath, false, true);
		SetValidationReportError(OutError, TEXT("Failed to write the temporary validation report."));
		return false;
	}

	if (!FileManager.Move(*OutReportPath, *TempPath, true, false))
	{
		FileManager.Delete(*TempPath, false, true);
		SetValidationReportError(OutError, TEXT("Failed to atomically replace the validation report."));
		return false;
	}

	return true;
}

SDocWindow::~SDocWindow()
{
	if (SearchDebounceHandle.IsValid())
	{
		UnRegisterActiveTimer(SearchDebounceHandle.ToSharedRef());
		SearchDebounceHandle.Reset();
	}

	// EN: Unsubscribe from doc system changes only while the runtime module is still loaded
	// ES: Desuscribirse de cambios del sistema de docs solo mientras el modulo siga cargado
	if (DocsChangedHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("PGXDocs")))
	{
		FDocSystem::Get().OnDocsChanged.Remove(DocsChangedHandle);
	}
	DocsChangedHandle.Reset();
}

void SDocWindow::Construct(const FArguments& /*InArgs*/)
{
	// EN: Initialize the documentation system / ES: Inicializar el sistema de documentacion
	FDocSystem& DocSystem = FDocSystem::Get();
	if (!DocSystem.IsInitialized())
	{
		DocSystem.Initialize();
	}

	const TWeakPtr<SDocWindow> WeakSelf = SharedThis(this);

	// EN: Subscribe to doc changes / ES: Suscribirse a cambios de docs
	DocsChangedHandle = DocSystem.OnDocsChanged.AddSP(SharedThis(this), &SDocWindow::OnDocsChanged);

	const FPGXDocsConfigSnapshot& Snapshot = DocSystem.GetConfigSnapshot();
	const float SidebarFraction = FMath::Clamp(Snapshot.SidebarWidthPercent, 0.15f, 0.60f);
	const float ContentFraction = 1.0f - SidebarFraction;

	UpdateStatusBar();

	ChildSlot
	[
		SNew(SPGXPremiumShell)
		.SystemColor(PGX::System::Documentation)
		.Title(LOCTEXT("ShellTitle", "DOCUMENTATION"))
		.Subtitle(LOCTEXT("ShellSubtitle", "PGX integrated docs browser"))
		.Icon(FPGXEditorStyle::Get().GetBrush("PGXEditor.Icon.Docs"))
		.bShowFooter(Snapshot.bShowStatusBar)
		.StatusText_Lambda([WeakSelf]()
		{
			if (const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin())
			{
				return FText::FromString(Pinned->LastStatusMessage);
			}
			return FText::GetEmpty();
		})
		.TitleRightContent()
		[
			BuildTopBar()
		]
		.Content()
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.Visibility_Lambda([WeakSelf]()
				{
					const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin();
					return (Pinned.IsValid() && Pinned->bShowSearchPanel)
						? EVisibility::Visible
						: EVisibility::Collapsed;
				})
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
					.Padding(FMargin(6.0f, 4.0f))
					[
						SAssignNew(SearchPanel, SDocSearchPanel)
						.OnResultSelected_Lambda([WeakSelf](const FString& DocId)
						{
							if (const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin())
							{
								Pinned->OnSearchResultClicked(DocId);
							}
						})
					]
				]
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SNew(SSplitter)
				.Orientation(Orient_Horizontal)

				+ SSplitter::Slot()
				.Value(SidebarFraction)
				[
					SAssignNew(TreeView, SDocTreeView)
					.OnDocSelected_Lambda([WeakSelf](const FString& DocId)
					{
						if (const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin())
						{
							Pinned->OnTreeSelectionChanged(DocId);
						}
					})
				]

				+ SSplitter::Slot()
				.Value(ContentFraction)
				[
					SAssignNew(ContentView, SDocContentView)
					.OnDocLinkNavigated_Lambda([WeakSelf](const FString& DocId)
					{
						if (const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin())
						{
							Pinned->NavigateToDoc(DocId);
						}
					})
				]
			]
		]
	];

	if (Snapshot.bValidateOnOpen)
	{
		RunValidation();
	}
}

TSharedRef<SWidget> SDocWindow::BuildTopBar()
{
	const TWeakPtr<SDocWindow> WeakSelf = SharedThis(this);

	return SNew(SHorizontalBox)

		// EN: Search box / ES: Caja de busqueda
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.Padding(4.0f, 2.0f)
		[
			SNew(SSearchBox)
			.HintText(LOCTEXT("SearchHint", "Search documentation..."))
			.OnTextChanged_Lambda([WeakSelf](const FText& Text)
			{
				const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin();
				if (!Pinned.IsValid())
				{
					return;
				}

				// EN: Debounce search — 250ms delay to avoid per-keystroke queries
				// ES: Debounce de busqueda — 250ms de retraso para evitar consultas por tecla
				Pinned->PendingSearchQuery = Text.ToString();

				if (Pinned->SearchDebounceHandle.IsValid())
				{
					Pinned->UnRegisterActiveTimer(Pinned->SearchDebounceHandle.ToSharedRef());
					Pinned->SearchDebounceHandle.Reset();
				}

				if (Pinned->PendingSearchQuery.Len() >= 2)
				{
					Pinned->SearchDebounceHandle = Pinned->RegisterActiveTimer(0.25f,
						FWidgetActiveTimerDelegate::CreateSP(Pinned.ToSharedRef(), &SDocWindow::OnSearchDebounce));
				}
				else
				{
					Pinned->CloseSearchPanel();
				}
			})
			.OnTextCommitted_Lambda([WeakSelf](const FText& Text, ETextCommit::Type CommitType)
			{
				const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin();
				if (!Pinned.IsValid())
				{
					return;
				}

				if (CommitType == ETextCommit::OnCleared)
				{
					Pinned->CloseSearchPanel();
					return;
				}

				if (CommitType == ETextCommit::OnEnter)
				{
					Pinned->SetSearchQuery(Text.ToString());
				}
			})
		]

		// EN: Bookmark toggle button / ES: Boton toggle de bookmark
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(2.0f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ToolTipText(LOCTEXT("BookmarkToggleTooltip", "Toggle bookmark for current document"))
			.OnClicked(this, &SDocWindow::OnToggleBookmark)
			[
				SAssignNew(BookmarkToggleLabel, STextBlock)
				.Text(FText::FromString(TEXT("\u2606")))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
			]
		]

		// EN: Bookmarks dropdown button / ES: Boton dropdown de bookmarks
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(2.0f)
		[
			SAssignNew(BookmarkMenuAnchor, SMenuAnchor)
			.OnGetMenuContent(this, &SDocWindow::BuildBookmarkDropdownContent)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ToolTipText(LOCTEXT("BookmarksDropdownTooltip", "Show bookmarked documents"))
				.OnClicked_Lambda([WeakSelf]()
				{
					if (const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin())
					{
						if (Pinned->BookmarkMenuAnchor.IsValid())
						{
							Pinned->BookmarkMenuAnchor->SetIsOpen(!Pinned->BookmarkMenuAnchor->IsOpen());
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("\u2630")))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
				]
			]
		]

		// EN: Reload button / ES: Boton de recargar
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(2.0f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ToolTipText(LOCTEXT("ReloadTooltip", "Reload all documentation"))
			.OnClicked(this, &SDocWindow::OnReloadClicked)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("\u21BB")))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
			]
		]

		// EN: Validate button / ES: Boton de validar
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(2.0f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ToolTipText(LOCTEXT("ValidateTooltip", "Validate all documentation links"))
			.OnClicked(this, &SDocWindow::OnValidateClicked)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("\u2713")))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
			]
		];
}

void SDocWindow::SetSearchQuery(const FString& Query)
{
	PendingSearchQuery = Query;
	if (SearchDebounceHandle.IsValid())
	{
		UnRegisterActiveTimer(SearchDebounceHandle.ToSharedRef());
		SearchDebounceHandle.Reset();
	}

	if (PendingSearchQuery.Len() >= 2)
	{
		ExecuteSearch(PendingSearchQuery);
	}
	else
	{
		CloseSearchPanel();
	}
}

void SDocWindow::CloseSearchPanel()
{
	bShowSearchPanel = false;
	if (SearchPanel.IsValid())
	{
		SearchPanel->ClearResults();
	}
	UpdateStatusBar();
}

int32 SDocWindow::GetSearchResultCount() const
{
	return SearchPanel.IsValid() ? SearchPanel->GetResultCount() : 0;
}

void SDocWindow::ExecuteSearch(const FString& Query)
{
	const FDocSearchFilters Filters;
	const TArray<FDocSearchResult> Results = FDocSystem::Get().Search(Query, Filters);

	if (SearchPanel.IsValid())
	{
		SearchPanel->SetResults(Results);
	}

	bShowSearchPanel = (Results.Num() > 0);
	LastStatusMessage = FString::Printf(TEXT("Search \"%s\": %d result(s)"), *Query, Results.Num());
}

void SDocWindow::NavigateToDoc(const FString& DocId)
{
	// EN: Re-entrancy guard — breaks the recursion loop:
	//     SelectDocument → SetSelection → OnSelectionChanged → NavigateToDoc → return
	// ES: Guard de re-entrancia — rompe el loop de recursion:
	//     SelectDocument → SetSelection → OnSelectionChanged → NavigateToDoc → return
	if (bIsNavigating)
	{
		PGX_LOG_VERBOSE(LogPGXDocs, TEXT("PGXDocs: NavigateToDoc SKIPPED (re-entrancy guard) — DocId='%s'"), *DocId);
		return;
	}
	TGuardValue<bool> NavigationGuard(bIsNavigating, true);

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: NavigateToDoc — DocId='%s'"), *DocId);

	// EN: Save scroll position of current document before navigating away
	// ES: Guardar posicion de scroll del documento actual antes de navegar
	if (!CurrentDocId.IsEmpty() && ContentView.IsValid())
	{
		TSharedPtr<SDocSlateRenderer> Renderer = ContentView->GetRenderer();
		if (Renderer.IsValid())
		{
			DocScrollPositions.Add(CurrentDocId, Renderer->GetScrollOffset());
		}
	}

	CurrentDocId = DocId;

	if (ContentView.IsValid())
	{
		ContentView->LoadDocument(DocId);

		// EN: Restore scroll position if we've visited this doc before
		// ES: Restaurar posicion de scroll si ya visitamos este doc antes
		if (const float* SavedScroll = DocScrollPositions.Find(DocId))
		{
			TSharedPtr<SDocSlateRenderer> Renderer = ContentView->GetRenderer();
			if (Renderer.IsValid())
			{
				Renderer->SetScrollOffset(*SavedScroll);
			}
		}
	}

	if (TreeView.IsValid())
	{
		TreeView->SelectDocument(DocId);
	}

	UpdateBookmarkButton();
	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: NavigateToDoc DONE — DocId='%s'"), *DocId);
}

void SDocWindow::ReloadCurrentDoc()
{
	if (!CurrentDocId.IsEmpty() && ContentView.IsValid())
	{
		ContentView->LoadDocument(CurrentDocId);
	}
}

void SDocWindow::OnTreeSelectionChanged(const FString& DocId)
{
	NavigateToDoc(DocId);
}

void SDocWindow::OnSearchResultClicked(const FString& DocId)
{
	bShowSearchPanel = false;
	NavigateToDoc(DocId);
}

void SDocWindow::OnDocsChanged()
{
	// EN: Refresh tree and current document / ES: Refrescar arbol y documento actual
	if (TreeView.IsValid())
	{
		TreeView->RefreshTree();
	}

	if (!CurrentDocId.IsEmpty())
	{
		ReloadCurrentDoc();
	}

	UpdateStatusBar();
}

void SDocWindow::UpdateStatusBar()
{
	const FDocSystem& DocSystem = FDocSystem::Get();
	const UPGXDocsSettings* Settings = UPGXDocsSettings::Get();

	const bool bLive = (Settings != nullptr) && Settings->bEnableLiveReload;
	const FString LiveStatus = bLive ? TEXT("Live") : TEXT("Manual");
	const FString BookmarkInfo = Bookmarks.Num() > 0
		? FString::Printf(TEXT(" | %d bookmarks"), Bookmarks.Num())
		: TEXT("");
	LastStatusMessage = FString::Printf(TEXT("%d docs indexed | %s%s"),
		DocSystem.GetDocCount(), *LiveStatus, *BookmarkInfo);
}

FReply SDocWindow::OnReloadClicked()
{
	FDocSystem::Get().RebuildRegistry();
	UpdateStatusBar();
	return FReply::Handled();
}

FDocValidationReport SDocWindow::RunValidation()
{
	FDocSystem& DocSystem = FDocSystem::Get();
	const FDocValidationReport Report = DocSystem.ValidateAll();

	LastStatusMessage = FString::Printf(TEXT("Validation: %d docs, %d errors, %d warnings"),
		Report.TotalDocs, Report.Errors.Num(), Report.Warnings.Num());

	PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: %s"), *LastStatusMessage);

	// EN: Log individual errors / ES: Loguear errores individuales
	for (const FDocValidationEntry& Error : Report.Errors)
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs [%s]: %s — %s"), *Error.Type, *Error.DocId, *Error.Message);
	}

	// EN: Export JSON report if ValidationReportPath is configured in active config
	// ES: Exportar reporte JSON si ValidationReportPath esta configurado en config activo
	const FPGXDocsConfigSnapshot& Snapshot = DocSystem.GetConfigSnapshot();
	if (!Snapshot.ValidationReportPath.IsEmpty())
	{
		FString JsonOutput;
		if (FJsonObjectConverter::UStructToJsonObjectString(FDocValidationReport::StaticStruct(), &Report, JsonOutput, 0, 0))
		{
			FString ReportPath;
			FString WriteError;
			if (FPGXDocsValidationReportWriter::WriteJsonReport(
				Snapshot.ValidationReportPath, JsonOutput, ReportPath, &WriteError))
			{
				PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Validation report exported to %s"), *ReportPath);
			}
			else
			{
				PGX_LOG_ERROR(LogPGXDocs, TEXT("PGXDocs: Rejected or failed ValidationReportPath '%s': %s"),
					*Snapshot.ValidationReportPath, *WriteError);
			}
		}
		else
		{
			PGX_LOG_ERROR(LogPGXDocs, TEXT("PGXDocs: Failed to serialize validation report to JSON"));
		}
	}

	return Report;
}

FReply SDocWindow::OnValidateClicked()
{
	RunValidation();
	return FReply::Handled();
}

// ============================================================================
// Bookmarks
// ============================================================================

FReply SDocWindow::OnToggleBookmark()
{
	if (CurrentDocId.IsEmpty())
	{
		return FReply::Handled();
	}

	if (Bookmarks.Contains(CurrentDocId))
	{
		Bookmarks.Remove(CurrentDocId);
	}
	else
	{
		Bookmarks.Add(CurrentDocId);
	}

	UpdateBookmarkButton();
	UpdateStatusBar();
	return FReply::Handled();
}

bool SDocWindow::IsCurrentDocBookmarked() const
{
	return !CurrentDocId.IsEmpty() && Bookmarks.Contains(CurrentDocId);
}

void SDocWindow::UpdateBookmarkButton()
{
	if (BookmarkToggleLabel.IsValid())
	{
		// EN: Filled star when bookmarked, empty star when not / ES: Estrella llena cuando bookmarked, vacia cuando no
		const FString StarText = IsCurrentDocBookmarked() ? TEXT("\u2605") : TEXT("\u2606");
		BookmarkToggleLabel->SetText(FText::FromString(StarText));
	}
}

TSharedRef<SWidget> SDocWindow::BuildBookmarkDropdownContent()
{
	if (Bookmarks.Num() == 0)
	{
		return SNew(SBox)
			.Padding(FMargin(12.0f, 8.0f))
			[
				SNew(STextBlock)
				.Text(LOCTEXT("NoBookmarks", "No bookmarked documents"))
				.Font(FCoreStyle::GetDefaultFontStyle("Italic", 10))
				.ColorAndOpacity(FSlateColor(FLinearColor(0.5f, 0.5f, 0.5f)))
			];
	}

	// EN: Build a vertical list of bookmark entries / ES: Construir una lista vertical de entradas de bookmark
	TSharedRef<SVerticalBox> ListBox = SNew(SVerticalBox);
	const TWeakPtr<SDocWindow> WeakSelf = SharedThis(this);

	for (const FString& DocId : Bookmarks)
	{
		// EN: Use the last path component as display name / ES: Usar el ultimo componente del path como nombre de display
		FString DisplayName = FPaths::GetBaseFilename(DocId);
		if (DisplayName.IsEmpty())
		{
			DisplayName = DocId;
		}

		FString CapturedDocId = DocId;
		ListBox->AddSlot()
		.AutoHeight()
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.OnClicked_Lambda([WeakSelf, CapturedDocId]()
			{
				if (const TSharedPtr<SDocWindow> Pinned = WeakSelf.Pin())
				{
					if (Pinned->BookmarkMenuAnchor.IsValid())
					{
						Pinned->BookmarkMenuAnchor->SetIsOpen(false);
					}
					Pinned->NavigateToDoc(CapturedDocId);
				}
				return FReply::Handled();
			})
			[
				SNew(SBox)
				.Padding(FMargin(8.0f, 4.0f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(DisplayName))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
				]
			]
		];
	}

	return SNew(SBox)
		.MinDesiredWidth(200.0f)
		.MaxDesiredHeight(300.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				ListBox
			]
		];
}

EActiveTimerReturnType SDocWindow::OnSearchDebounce(double /*InCurrentTime*/, float /*InDeltaTime*/)
{
	if (PendingSearchQuery.Len() >= 2)
	{
		ExecuteSearch(PendingSearchQuery);
	}
	else
	{
		CloseSearchPanel();
	}

	SearchDebounceHandle.Reset();
	return EActiveTimerReturnType::Stop;
}

#undef LOCTEXT_NAMESPACE

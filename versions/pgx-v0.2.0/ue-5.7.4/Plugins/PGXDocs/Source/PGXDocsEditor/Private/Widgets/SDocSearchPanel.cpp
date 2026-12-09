// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Widgets/SDocSearchPanel.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Style/PGXVisualTokens.h"

#define LOCTEXT_NAMESPACE "PGXDocs"

void SDocSearchPanel::Construct(const FArguments& InArgs)
{
	OnResultSelected = InArgs._OnResultSelected;

	ChildSlot
	[
		SNew(SBox)
		.MaxDesiredHeight(300.0f)
		[
			SAssignNew(ResultsList, SListView<TSharedPtr<FDocSearchResult>>)
			.ListItemsSource(&ResultItems)
			.OnGenerateRow(this, &SDocSearchPanel::OnGenerateResultRow)
			.OnSelectionChanged(this, &SDocSearchPanel::OnSelectionChanged)
			.SelectionMode(ESelectionMode::Single)
		]
	];
}

void SDocSearchPanel::SetResults(const TArray<FDocSearchResult>& Results)
{
	ResultItems.Empty();
	for (const FDocSearchResult& Result : Results)
	{
		ResultItems.Add(MakeShared<FDocSearchResult>(Result));
	}

	if (ResultsList.IsValid())
	{
		ResultsList->ClearSelection();
		ResultsList->RequestListRefresh();
	}
}

void SDocSearchPanel::ClearResults()
{
	ResultItems.Empty();
	if (ResultsList.IsValid())
	{
		ResultsList->ClearSelection();
		ResultsList->RequestListRefresh();
	}
}

bool SDocSearchPanel::SelectResult(int32 Index)
{
	if (!ResultItems.IsValidIndex(Index) || !ResultItems[Index].IsValid() || ResultItems[Index]->DocId.IsEmpty())
	{
		return false;
	}

	if (ResultsList.IsValid())
	{
		ResultsList->SetSelection(ResultItems[Index], ESelectInfo::Direct);
	}
	else
	{
		OnResultSelected.ExecuteIfBound(ResultItems[Index]->DocId);
	}
	return true;
}

TSharedRef<ITableRow> SDocSearchPanel::OnGenerateResultRow(TSharedPtr<FDocSearchResult> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	const FString Title = Item.IsValid() ? Item->Title : FString();
	const int32 Score = Item.IsValid() ? Item->Score : 0;
	const FString MatchContext = Item.IsValid() ? Item->MatchContext : FString();

	return SNew(STableRow<TSharedPtr<FDocSearchResult>>, OwnerTable)
		.Padding(FMargin(4.0f, 2.0f))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Title))
					.Font(PGX::Font::SubHeader())
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("[%d]"), Score)))
					.Font(PGX::Font::BodySmall())
					.ColorAndOpacity(FSlateColor(PGX::Text::Secondary))
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(MatchContext))
				.Font(PGX::Font::BodySmall())
				.ColorAndOpacity(FSlateColor(PGX::Text::Secondary))
				.AutoWrapText(true)
			]
		];
}

void SDocSearchPanel::OnSelectionChanged(TSharedPtr<FDocSearchResult> Item, ESelectInfo::Type /*SelectInfo*/)
{
	if (Item.IsValid() && !Item->DocId.IsEmpty())
	{
		const FString DocId = Item->DocId;
		if (ResultsList.IsValid())
		{
			ResultsList->ClearSelection();
		}
		OnResultSelected.ExecuteIfBound(DocId);
	}
}

#undef LOCTEXT_NAMESPACE

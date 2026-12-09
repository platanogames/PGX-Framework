// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "PGXDocTypes.h"

DECLARE_DELEGATE_OneParam(FOnDocSearchResultSelected, const FString& /* DocId */);

/**
 * EN: Search panel with results list for documentation.
 *     Integrated into the top bar as an expandable panel.
 *
 * ES: Panel de busqueda con lista de resultados para documentacion.
 *     Integrado en la barra superior como panel expandible.
 */
class SDocSearchPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDocSearchPanel) {}
		SLATE_EVENT(FOnDocSearchResultSelected, OnResultSelected)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** EN: Set the search results to display / ES: Establecer los resultados de busqueda a mostrar */
	void SetResults(const TArray<FDocSearchResult>& Results);

	/** EN: Clear results / ES: Limpiar resultados */
	void ClearResults();

	/** EN: Return number of displayed results / ES: Retornar numero de resultados mostrados */
	int32 GetResultCount() const { return ResultItems.Num(); }

	/** EN: Programmatically trigger selection of a result index / ES: Activar seleccion de un resultado por indice */
	bool SelectResult(int32 Index);

private:
	TSharedRef<ITableRow> OnGenerateResultRow(TSharedPtr<FDocSearchResult> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void OnSelectionChanged(TSharedPtr<FDocSearchResult> Item, ESelectInfo::Type SelectInfo);

	FOnDocSearchResultSelected OnResultSelected;
	TArray<TSharedPtr<FDocSearchResult>> ResultItems;
	TSharedPtr<SListView<TSharedPtr<FDocSearchResult>>> ResultsList;
};

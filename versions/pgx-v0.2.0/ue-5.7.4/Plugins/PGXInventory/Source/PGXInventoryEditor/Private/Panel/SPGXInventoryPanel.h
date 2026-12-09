// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;

/**
 * EN: PGX Inventory observability panel.
 *     - Section A: UPGXItemDefinition assets — observable IPGXObservable adopted
 *     - Section B: UPGXInventoryComponent derived classes loaded and live subsystem inventory counts
 *     - Section C: ItemDefinition family schema export via IPGXObservable
 *
 * ES: Panel observabilidad PGX Inventory.
 */
class SPGXInventoryPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPGXInventoryPanel) {}
	SLATE_END_ARGS()

	virtual ~SPGXInventoryPanel() override;

	void Construct(const FArguments& InArgs);

private:
	FReply OnRefreshClicked();
	FReply OnShowSchemaClicked();
	void RefreshState();
	void HandleAssetRegistryFilesLoaded();

	TSharedPtr<STextBlock> ItemDefCountText;
	TSharedPtr<STextBlock> ComponentCountText;
	TSharedPtr<STextBlock> SubsystemStatusText;
	TSharedPtr<STextBlock> SchemaText;

	FDelegateHandle AssetRegistryFilesLoadedHandle;

	// EN: Widget-owned brushes (leak-prevention per the panel ownership policy).
	TSharedPtr<struct FSlateBrush> SurfaceBaseBrush;
	TSharedPtr<struct FSlateBrush> SurfaceRaisedBrush;
	TSharedPtr<struct FSlateBrush> AccentBrush;
};

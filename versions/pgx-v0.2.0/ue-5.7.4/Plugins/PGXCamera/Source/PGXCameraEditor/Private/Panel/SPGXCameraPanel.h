// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;

/**
 * EN: PGX Camera observability panel (Config DataAsset inspector and schema preview).
 *     - Section A: UPGXCameraConfig asset count + reflected Fields count
 *     - Section B: Subsystem live state - selected mode read via UPGXCameraSubsystem API
 *     - Section C: Reflected schema descriptor demo button
 *
 * ES: Panel observabilidad PGX Camera (inspector de Config DataAsset y vista previa del schema).
 */
class SPGXCameraPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPGXCameraPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	FReply OnRefreshClicked();
	FReply OnShowEnvelopeClicked();
	void RefreshState();

	TSharedPtr<STextBlock> ConfigCountText;
	TSharedPtr<STextBlock> FieldsCountText;
	TSharedPtr<STextBlock> SubsystemStateText;
	TSharedPtr<STextBlock> EnvelopeText;
};

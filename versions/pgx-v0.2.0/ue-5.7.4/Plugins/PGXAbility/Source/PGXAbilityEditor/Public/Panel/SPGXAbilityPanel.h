// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;

/**
 * EN: PGX Ability observability panel. Reads snapshots across active game/PIE contexts from
 *     `UPGXAbilitySubsystem` (`GetActiveAbilityCount`, `GetRegisteredComponentCount`,
 *     `GetRecentEffectHistory`) on `Construct` and `Refresh`. `GetAttributeWatcherCount` does
 *     not exist on `UPGXAbilitySubsystem`.
 *
 * ES: Panel de observabilidad PGX Ability. Lee snapshots de los contextos activos en
 *     `UPGXAbilitySubsystem` (`GetActiveAbilityCount`, `GetRegisteredComponentCount`,
 *     `GetRecentEffectHistory`) en `Construct` y `Refresh`.
 */
class PGXABILITYEDITOR_API SPGXAbilityPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPGXAbilityPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	FReply OnRefreshClicked();
	FText GetStatusText() const;

	TSharedPtr<STextBlock> StatusTextBlock;
};

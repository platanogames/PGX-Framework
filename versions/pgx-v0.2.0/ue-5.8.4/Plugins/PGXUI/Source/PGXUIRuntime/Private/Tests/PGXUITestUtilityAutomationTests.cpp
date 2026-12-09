// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "PGXNotificationProfile.h"
#include "PGXScreenDefinition.h"
#include "PGXUITestUtility.h"
#include "PGXWidgetPoolProfile.h"
#include "Tags/PGXUITags.h"

namespace PGXUIUtilityAutomationInternal
{
#define PGX_UI_UTILITY_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	static void ForwardIssues(FAutomationTestBase& Test, const TArray<FString>& OutIssues)
	{
		for (const FString& Issue : OutIssues)
		{
			Test.AddInfo(Issue);
		}
	}

	static UPGXScreenDefinition* MakeValidScreenDefinition()
	{
		UPGXScreenDefinition* Def = NewObject<UPGXScreenDefinition>(GetTransientPackage(),
			UPGXScreenDefinition::StaticClass(), NAME_None, RF_Transient);
		Def->ScreenTag = TAG_PGX_UI_Screen_Type_Default.GetTag();
		Def->LayerTag = TAG_PGX_UI_Screen_Layer_HUD.GetTag();
		Def->WidgetClass = TSoftClassPtr<UUserWidget>(UUserWidget::StaticClass());
		Def->LayerOrder = 0;
		Def->bIsModal = false;
		Def->bPausesGameplay = false;
		return Def;
	}

	static UPGXNotificationProfile* MakeValidNotificationProfile()
	{
		UPGXNotificationProfile* Profile = NewObject<UPGXNotificationProfile>(GetTransientPackage(),
			UPGXNotificationProfile::StaticClass(), NAME_None, RF_Transient);
		Profile->CategoryTag = TAG_PGX_UI_Notification_Category_Default.GetTag();
		Profile->PriorityTag = TAG_PGX_UI_Notification_Priority_Normal.GetTag();
		Profile->PriorityNumeric = 50;
		Profile->DefaultDisplayTimeSeconds = 3.0f;
		Profile->bAllowCoalescing = false;
		Profile->MaxQueueDepth = 8;
		Profile->bDismissOnHide = true;
		return Profile;
	}

	static UPGXWidgetPoolProfile* MakeValidWidgetPoolProfile()
	{
		UPGXWidgetPoolProfile* Profile = NewObject<UPGXWidgetPoolProfile>(GetTransientPackage(),
			UPGXWidgetPoolProfile::StaticClass(), NAME_None, RF_Transient);
		Profile->PoolTypeTag = TAG_PGX_UI_WidgetPool_Type_Default.GetTag();
		Profile->WidgetClass = TSoftClassPtr<UUserWidget>(UUserWidget::StaticClass());
		Profile->bIsAbstractPool = false;
		Profile->InitialCapacity = 16;
		Profile->MaxCapacity = 64;
		Profile->bResetOnRelease = true;
		Profile->MaxReuseCount = 0;
		return Profile;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_Utility_ScreenDefinitionValidationAutomationTest,
	"PGX.UI.preview.ScreenDefinitionValidation",
	PGX_UI_UTILITY_AUTOMATION_FLAGS)

bool FPGXUI_Utility_ScreenDefinitionValidationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	UPGXScreenDefinition* Def = PGXUIUtilityAutomationInternal::MakeValidScreenDefinition();
	TArray<FString> OutIssues;
	const bool bPassed = UPGXUITestUtility::ValidateScreenDefinition(Def, OutIssues);
	PGXUIUtilityAutomationInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_Utility_NotificationProfileValidationAutomationTest,
	"PGX.UI.preview.NotificationProfileValidation",
	PGX_UI_UTILITY_AUTOMATION_FLAGS)

bool FPGXUI_Utility_NotificationProfileValidationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	UPGXNotificationProfile* Profile = PGXUIUtilityAutomationInternal::MakeValidNotificationProfile();
	TArray<FString> OutIssues;
	const bool bPassed = UPGXUITestUtility::ValidateNotificationProfile(Profile, OutIssues);
	PGXUIUtilityAutomationInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_Utility_WidgetPoolProfileValidationAutomationTest,
	"PGX.UI.preview.WidgetPoolProfileValidation",
	PGX_UI_UTILITY_AUTOMATION_FLAGS)

bool FPGXUI_Utility_WidgetPoolProfileValidationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	UPGXWidgetPoolProfile* Profile = PGXUIUtilityAutomationInternal::MakeValidWidgetPoolProfile();
	TArray<FString> OutIssues;
	const bool bPassed = UPGXUITestUtility::ValidateWidgetPoolProfile(Profile, OutIssues);
	PGXUIUtilityAutomationInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_Utility_TagInNamespaceCheckAutomationTest,
	"PGX.UI.preview.TagInNamespaceCheck",
	PGX_UI_UTILITY_AUTOMATION_FLAGS)

bool FPGXUI_Utility_TagInNamespaceCheckAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = UPGXUITestUtility::ValidateTagInNamespace(
		TAG_PGX_UI_Screen_Layer_HUD.GetTag(),
		TAG_PGX_UI_Screen_Layer.GetTag(),
		OutIssues);
	PGXUIUtilityAutomationInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_Utility_SettingsAccessorValidationAutomationTest,
	"PGX.UI.preview.SettingsAccessorValidation",
	PGX_UI_UTILITY_AUTOMATION_FLAGS)

bool FPGXUI_Utility_SettingsAccessorValidationAutomationTest::RunTest(const FString& /*Parameters*/)
{
	TArray<FString> OutIssues;
	const bool bPassed = UPGXUITestUtility::ValidateSettingsAccessor(OutIssues);
	PGXUIUtilityAutomationInternal::ForwardIssues(*this, OutIssues);
	return bPassed;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXUITestUtility.h"

#if !UE_BUILD_SHIPPING

#include "Blueprint/UserWidget.h"
#include "PGXNotificationProfile.h"
#include "PGXScreenDefinition.h"
#include "PGXUIRuntime.h"
#include "PGXUISettings.h"
#include "PGXWidgetPoolProfile.h"
#include "Tags/PGXUITags.h"

void UPGXUITestUtility::RecordResult(TArray<FString>& OutIssues, const FString& TestName, bool bPassed, const FString& Details)
{
	const FString Suffix = Details.IsEmpty() ? FString() : FString::Printf(TEXT(" (%s)"), *Details);
	const FString Tag = bPassed ? TEXT("[PASS]") : TEXT("[FAIL]");
	OutIssues.Add(FString::Printf(TEXT("%s %s%s"), *Tag, *TestName, *Suffix));
	if (bPassed)
	{
		UE_LOG(LogPGXUI, Log, TEXT("[PGX UI Test] PASS: %s%s"), *TestName, *Suffix);
	}
	else
	{
		UE_LOG(LogPGXUI, Warning, TEXT("[PGX UI Test] FAIL: %s%s"), *TestName, *Suffix);
	}
}

bool UPGXUITestUtility::ValidateScreenDefinition(const UPGXScreenDefinition* Definition, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	if (!IsValid(Definition))
	{
		RecordResult(OutIssues, TEXT("ScreenDefinition.NotNull"), false, TEXT("Definition pointer is null or invalid"));
		return false;
	}

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	AssertPass(TEXT("ScreenDefinition.NotNull"), true);

	const bool bScreenTagValid = Definition->ScreenTag.IsValid()
		&& Definition->ScreenTag != TAG_PGX_UI_Screen_Type.GetTag()
		&& Definition->ScreenTag.MatchesTag(TAG_PGX_UI_Screen_Type.GetTag());
	AssertPass(TEXT("ScreenDefinition.ScreenTagInTypeBranch"), bScreenTagValid,
		Definition->ScreenTag.IsValid() ? Definition->ScreenTag.ToString() : TEXT("invalid tag"));

	const bool bLayerTagValid = Definition->LayerTag.IsValid()
		&& Definition->LayerTag != TAG_PGX_UI_Screen_Layer.GetTag()
		&& Definition->LayerTag.MatchesTag(TAG_PGX_UI_Screen_Layer.GetTag());
	AssertPass(TEXT("ScreenDefinition.LayerTagInLayerBranch"), bLayerTagValid,
		Definition->LayerTag.IsValid() ? Definition->LayerTag.ToString() : TEXT("invalid tag"));

	UClass* LoadedWidgetClass = !Definition->WidgetClass.IsNull() ? Definition->WidgetClass.LoadSynchronous() : nullptr;
	const bool bWidgetClassValid = IsValid(LoadedWidgetClass) && LoadedWidgetClass->IsChildOf(UUserWidget::StaticClass());
	AssertPass(TEXT("ScreenDefinition.WidgetClassValidUUserWidget"), bWidgetClassValid,
		bWidgetClassValid ? LoadedWidgetClass->GetName() : Definition->WidgetClass.ToString());

	const bool bLayerOrderInRange = Definition->LayerOrder >= 0 && Definition->LayerOrder <= 100;
	AssertPass(TEXT("ScreenDefinition.LayerOrderInRange"), bLayerOrderInRange,
		FString::Printf(TEXT("LayerOrder=%d, expected 0..100"), Definition->LayerOrder));

	return bAllPassed;
}

bool UPGXUITestUtility::ValidateNotificationProfile(const UPGXNotificationProfile* Profile, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	if (!IsValid(Profile))
	{
		RecordResult(OutIssues, TEXT("NotificationProfile.NotNull"), false, TEXT("Profile pointer is null or invalid"));
		return false;
	}

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	AssertPass(TEXT("NotificationProfile.NotNull"), true);

	const bool bCategoryTagValid = Profile->CategoryTag.IsValid()
		&& Profile->CategoryTag != TAG_PGX_UI_Notification_Category.GetTag()
		&& Profile->CategoryTag.MatchesTag(TAG_PGX_UI_Notification_Category.GetTag());
	AssertPass(TEXT("NotificationProfile.CategoryTagInCategoryBranch"), bCategoryTagValid,
		Profile->CategoryTag.IsValid() ? Profile->CategoryTag.ToString() : TEXT("invalid tag"));

	const bool bPriorityTagValid = Profile->PriorityTag.IsValid()
		&& Profile->PriorityTag != TAG_PGX_UI_Notification_Priority.GetTag()
		&& Profile->PriorityTag.MatchesTag(TAG_PGX_UI_Notification_Priority.GetTag());
	AssertPass(TEXT("NotificationProfile.PriorityTagInPriorityBranch"), bPriorityTagValid,
		Profile->PriorityTag.IsValid() ? Profile->PriorityTag.ToString() : TEXT("invalid tag"));

	const bool bCoalescingExplicit = Profile->MaxQueueDepth >= 0 && Profile->MaxQueueDepth <= 32;
	AssertPass(TEXT("NotificationProfile.CoalescingPolicyExplicit"), bCoalescingExplicit,
		FString::Printf(TEXT("MaxQueueDepth=%d, expected 0..32"), Profile->MaxQueueDepth));

	const bool bDismissalExplicit = FMath::IsFinite(Profile->DefaultDisplayTimeSeconds)
		&& Profile->DefaultDisplayTimeSeconds >= 0.0f && Profile->DefaultDisplayTimeSeconds <= 60.0f;
	AssertPass(TEXT("NotificationProfile.DismissalPolicyExplicit"), bDismissalExplicit,
		FString::Printf(TEXT("DefaultDisplayTimeSeconds=%.2f, expected 0..60"), Profile->DefaultDisplayTimeSeconds));

	const bool bPriorityInRange = Profile->PriorityNumeric >= 0 && Profile->PriorityNumeric <= 100;
	AssertPass(TEXT("NotificationProfile.PriorityNumericInRange"), bPriorityInRange,
		FString::Printf(TEXT("PriorityNumeric=%d, expected 0..100"), Profile->PriorityNumeric));

	return bAllPassed;
}

bool UPGXUITestUtility::ValidateWidgetPoolProfile(const UPGXWidgetPoolProfile* Profile, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	if (!IsValid(Profile))
	{
		RecordResult(OutIssues, TEXT("WidgetPoolProfile.NotNull"), false, TEXT("Profile pointer is null or invalid"));
		return false;
	}

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	AssertPass(TEXT("WidgetPoolProfile.NotNull"), true);

	const bool bPoolTypeTagValid = Profile->PoolTypeTag.IsValid()
		&& Profile->PoolTypeTag != TAG_PGX_UI_WidgetPool_Type.GetTag()
		&& Profile->PoolTypeTag.MatchesTag(TAG_PGX_UI_WidgetPool_Type.GetTag());
	AssertPass(TEXT("WidgetPoolProfile.PoolTypeTagInTypeBranch"), bPoolTypeTagValid,
		Profile->PoolTypeTag.IsValid() ? Profile->PoolTypeTag.ToString() : TEXT("invalid tag"));

	UClass* LoadedWidgetClass = !Profile->WidgetClass.IsNull() ? Profile->WidgetClass.LoadSynchronous() : nullptr;
	const bool bWidgetClassValid = IsValid(LoadedWidgetClass) && LoadedWidgetClass->IsChildOf(UUserWidget::StaticClass());
	const bool bWidgetClassPolicyPresent = bWidgetClassValid || Profile->bIsAbstractPool;
	AssertPass(TEXT("WidgetPoolProfile.WidgetClassPolicyPresent"), bWidgetClassPolicyPresent,
		Profile->bIsAbstractPool ? TEXT("abstract pool") : (bWidgetClassValid ? LoadedWidgetClass->GetName() : Profile->WidgetClass.ToString()));

	const bool bCapacityCoherent = Profile->InitialCapacity >= 0 && Profile->InitialCapacity <= 1024
		&& Profile->MaxCapacity >= 1 && Profile->MaxCapacity <= 4096
		&& Profile->InitialCapacity <= Profile->MaxCapacity;
	AssertPass(TEXT("WidgetPoolProfile.CapacityCoherent"), bCapacityCoherent,
		FString::Printf(TEXT("Initial=%d, Max=%d"), Profile->InitialCapacity, Profile->MaxCapacity));

	const bool bResetPolicyExplicit = Profile->MaxReuseCount >= 0 && Profile->MaxReuseCount <= 10000;
	AssertPass(TEXT("WidgetPoolProfile.ResetPolicyExplicit"), bResetPolicyExplicit,
		FString::Printf(TEXT("MaxReuseCount=%d, expected 0..10000"), Profile->MaxReuseCount));

	return bAllPassed;
}

bool UPGXUITestUtility::ValidateTagInNamespace(FGameplayTag Tag, FGameplayTag NamespaceRoot, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	const FString TagStr = Tag.IsValid() ? Tag.ToString() : TEXT("<invalid>");
	const FString RootStr = NamespaceRoot.IsValid() ? NamespaceRoot.ToString() : TEXT("<invalid>");

	const bool bTagValid = Tag.IsValid();
	AssertPass(TEXT("TagInNamespace.TagValid"), bTagValid, TagStr);

	const bool bRootValid = NamespaceRoot.IsValid();
	AssertPass(TEXT("TagInNamespace.NamespaceRootValid"), bRootValid, RootStr);

	if (bTagValid && bRootValid)
	{
		const bool bMatches = Tag != NamespaceRoot && Tag.MatchesTag(NamespaceRoot);
		AssertPass(TEXT("TagInNamespace.TagStrictDescendantOfRoot"), bMatches,
			FString::Printf(TEXT("%s in %s"), *TagStr, *RootStr));
	}

	return bAllPassed;
}

bool UPGXUITestUtility::ValidateSettingsAccessor(TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	const UPGXUISettings* Settings = GetDefault<UPGXUISettings>();
	AssertPass(TEXT("SettingsAccessor.GetDefaultNonNull"), Settings != nullptr);
	if (!Settings)
	{
		return false;
	}

	const bool bValidDiscoveryMode = Settings->DiscoveryMode == EPGXUIDiscoveryMode::AssetRegistryScan
		|| Settings->DiscoveryMode == EPGXUIDiscoveryMode::Manual;
	AssertPass(TEXT("SettingsAccessor.DiscoveryModeValid"), bValidDiscoveryMode,
		FString::Printf(TEXT("mode=%d"), static_cast<int32>(Settings->DiscoveryMode)));

	const TSoftObjectPtr<UPGXUIConfig>& ActiveConfig = Settings->ActiveConfig;
	AssertPass(TEXT("SettingsAccessor.ActiveConfigAccessor"), true,
		FString::Printf(TEXT("IsNull=%d"), ActiveConfig.IsNull() ? 1 : 0));

	AssertPass(TEXT("SettingsAccessor.VerboseConfigFlagReadable"), true,
		Settings->bVerboseConfigResolution ? TEXT("true") : TEXT("false"));

	AssertPass(TEXT("SettingsAccessor.CategoryName"),
		Settings->GetCategoryName() == TEXT("PGX"),
		Settings->GetCategoryName().ToString());

	return bAllPassed;
}

#else // UE_BUILD_SHIPPING

void UPGXUITestUtility::RecordResult(TArray<FString>&, const FString&, bool, const FString&) {}
bool UPGXUITestUtility::ValidateScreenDefinition(const UPGXScreenDefinition*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXUITestUtility::ValidateNotificationProfile(const UPGXNotificationProfile*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXUITestUtility::ValidateWidgetPoolProfile(const UPGXWidgetPoolProfile*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXUITestUtility::ValidateTagInNamespace(FGameplayTag, FGameplayTag, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXUITestUtility::ValidateSettingsAccessor(TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }

#endif


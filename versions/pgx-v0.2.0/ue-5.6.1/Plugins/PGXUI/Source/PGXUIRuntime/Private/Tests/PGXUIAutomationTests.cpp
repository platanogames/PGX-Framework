// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "PGXNotificationManager.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "PGXNotificationProfile.h"
#include "PGXScreenDefinition.h"
#include "PGXScreenManager.h"
#include "PGXUIBlueprintLibrary.h"
#include "PGXUIConfig.h"
#include "PGXUISettings.h"
#include "PGXUISubsystem.h"
#include "PGXUITestTypes.h"
#include "PGXUITestUtility.h"
#include "PGXWidgetPool.h"
#include "PGXWidgetPoolProfile.h"
#include "Tags/PGXUITags.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Observability/PGXObservable.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Utils/FPGXSubsystemResolver.h"
#include <limits>

namespace PGXUIAutomation
{
#define PGX_UI_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	UPGXScreenManager* MakeScreenManager(int32 MaxStackDepth = 4)
	{
		UPGXScreenManager* Manager = NewObject<UPGXScreenManager>(GetTransientPackage(), UPGXScreenManager::StaticClass(), NAME_None, RF_Transient);
		Manager->Initialize(MaxStackDepth);
		return Manager;
	}

	UPGXNotificationManager* MakeNotificationManager(float DefaultDisplayTimeSeconds = 3.0f)
	{
		UPGXNotificationManager* Manager = NewObject<UPGXNotificationManager>(GetTransientPackage(), UPGXNotificationManager::StaticClass(), NAME_None, RF_Transient);
		Manager->Initialize(DefaultDisplayTimeSeconds);
		return Manager;
	}

	UPGXWidgetPool* MakeWidgetPool(int32 Capacity = 2)
	{
		UPGXWidgetPool* Pool = NewObject<UPGXWidgetPool>(GetTransientPackage(), UPGXWidgetPool::StaticClass(), NAME_None, RF_Transient);
		Pool->Initialize(Capacity);
		return Pool;
	}

	FPGXUINotificationRequest MakeNotificationRequest(int32 Priority, const FString& Message = TEXT("Automation notification"))
	{
		FPGXUINotificationRequest Request;
		Request.NotificationTag = TAG_PGX_UI_Notification_Info.GetTag();
		Request.Message = FText::FromString(Message);
		Request.Priority = Priority;
		return Request;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_ScreenPushPopAutomationTest,
	"PGX.UI.preview.ScreenPushPop", PGX_UI_AUTOMATION_FLAGS)
bool FPGXUI_ScreenPushPopAutomationTest::RunTest(const FString& Parameters)
{
	UPGXScreenManager* Manager = PGXUIAutomation::MakeScreenManager();
	const FPGXUIResult PushResult = Manager->PushScreen(TAG_PGX_UI_Screen_Default.GetTag(), TEXT("Default"));
	const FPGXUIResult PopResult = Manager->PopScreen();

	TestTrue(TEXT("ScreenPushPop push succeeds"), PushResult.bSuccess);
	TestTrue(TEXT("ScreenPushPop handle valid"), PushResult.Handle.IsValid());
	TestTrue(TEXT("ScreenPushPop pop succeeds"), PopResult.bSuccess);
	TestEqual(TEXT("ScreenPushPop open count after pop"), Manager->GetOpenScreenCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_ScreenOverflowTypedFailureAutomationTest,
	"PGX.UI.preview.ScreenOverflowTypedFailure", PGX_UI_AUTOMATION_FLAGS)
bool FPGXUI_ScreenOverflowTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	UPGXScreenManager* Manager = PGXUIAutomation::MakeScreenManager(1);
	const FPGXUIResult FirstResult = Manager->PushScreen(TAG_PGX_UI_Screen_Default.GetTag(), TEXT("First"));
	const FPGXUIResult OverflowResult = Manager->PushScreen(TAG_PGX_UI_Screen_Default.GetTag(), TEXT("Second"));

	TestTrue(TEXT("ScreenOverflow setup succeeds"), FirstResult.bSuccess);
	TestFalse(TEXT("ScreenOverflow second push fails"), OverflowResult.bSuccess);
	TestTrue(TEXT("ScreenOverflow typed code"), OverflowResult.Code == EPGXUIResultCode::StackOverflow);
	TestEqual(TEXT("ScreenOverflow count unchanged"), Manager->GetOpenScreenCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_NotificationOrderingDismissAutomationTest,
	"PGX.UI.preview.NotificationOrderingDismiss", PGX_UI_AUTOMATION_FLAGS)
bool FPGXUI_NotificationOrderingDismissAutomationTest::RunTest(const FString& Parameters)
{
	UPGXNotificationManager* Manager = PGXUIAutomation::MakeNotificationManager();
	const FPGXUIResult LowResult = Manager->EnqueueNotification(PGXUIAutomation::MakeNotificationRequest(1, TEXT("Low")));
	const FPGXUIResult HighResult = Manager->EnqueueNotification(PGXUIAutomation::MakeNotificationRequest(10, TEXT("High")));
	const TArray<FPGXUINotificationEntry> Snapshot = Manager->GetNotificationQueueSnapshot();
	const FPGXUIResult DismissResult = Manager->DismissNotification(HighResult.Handle);

	TestTrue(TEXT("NotificationOrdering low enqueue succeeds"), LowResult.bSuccess);
	TestTrue(TEXT("NotificationOrdering high enqueue succeeds"), HighResult.bSuccess);
	TestEqual(TEXT("NotificationOrdering snapshot count"), Snapshot.Num(), 2);
	TestTrue(TEXT("NotificationOrdering highest priority first"), Snapshot[0].Request.Priority > Snapshot[1].Request.Priority);
	TestTrue(TEXT("NotificationOrdering dismiss succeeds"), DismissResult.bSuccess);
	TestEqual(TEXT("NotificationOrdering queued count after dismiss"), Manager->GetQueuedNotificationCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_WidgetPoolAcquireReleaseAutomationTest,
	"PGX.UI.preview.WidgetPoolAcquireRelease", PGX_UI_AUTOMATION_FLAGS)
bool FPGXUI_WidgetPoolAcquireReleaseAutomationTest::RunTest(const FString& Parameters)
{
	UPGXWidgetPool* Pool = PGXUIAutomation::MakeWidgetPool(2);
	const FPGXUIResult AcquireResult = Pool->AcquireWidget(UUserWidget::StaticClass(), TEXT("AutomationWidget"));
	const FPGXUIResult ReleaseResult = Pool->ReleaseWidget(AcquireResult.Handle);
	const FPGXUIResult ReacquireResult = Pool->AcquireWidget(UUserWidget::StaticClass(), TEXT("AutomationWidgetReuse"));

	TestTrue(TEXT("WidgetPoolAcquireRelease acquire succeeds"), AcquireResult.bSuccess);
	TestTrue(TEXT("WidgetPoolAcquireRelease acquired handle valid"), AcquireResult.Handle.IsValid());
	TestTrue(TEXT("WidgetPoolAcquireRelease release succeeds"), ReleaseResult.bSuccess);
	TestTrue(TEXT("WidgetPoolAcquireRelease reacquire succeeds"), ReacquireResult.bSuccess);
	TestEqual(TEXT("WidgetPoolAcquireRelease acquired count"), Pool->GetAcquiredCount(), 1);
	TestEqual(TEXT("WidgetPoolAcquireRelease available count"), Pool->GetAvailableCount(), 1);
	TestEqual(TEXT("WidgetPoolAcquireRelease bounded snapshot"), Pool->GetPoolSnapshot().Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_WidgetPoolExhaustionAutomationTest,
	"PGX.UI.preview.WidgetPoolExhaustion", PGX_UI_AUTOMATION_FLAGS)
bool FPGXUI_WidgetPoolExhaustionAutomationTest::RunTest(const FString& Parameters)
{
	UPGXWidgetPool* Pool = PGXUIAutomation::MakeWidgetPool(1);
	const FPGXUIResult FirstResult = Pool->AcquireWidget(UUserWidget::StaticClass(), TEXT("First"));
	const FPGXUIResult ExhaustedResult = Pool->AcquireWidget(UUserWidget::StaticClass(), TEXT("Second"));

	TestTrue(TEXT("WidgetPoolExhaustion setup succeeds"), FirstResult.bSuccess);
	TestFalse(TEXT("WidgetPoolExhaustion second acquire fails"), ExhaustedResult.bSuccess);
	TestTrue(TEXT("WidgetPoolExhaustion typed code"), ExhaustedResult.Code == EPGXUIResultCode::PoolExhausted);
	TestEqual(TEXT("WidgetPoolExhaustion acquired count unchanged"), Pool->GetAcquiredCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXUI_PresentationOnlyNoGameplayMutationAutomationTest,
	"PGX.UI.preview.PresentationOnlyNoGameplayMutation", PGX_UI_AUTOMATION_FLAGS)
bool FPGXUI_PresentationOnlyNoGameplayMutationAutomationTest::RunTest(const FString& Parameters)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass(), NAME_None, RF_Transient);
	UPGXUISubsystem* Subsystem = NewObject<UPGXUISubsystem>(GameInstance, UPGXUISubsystem::StaticClass(), NAME_None, RF_Transient);
	UPGXUIConfig* Config = NewObject<UPGXUIConfig>(GetTransientPackage(), UPGXUIConfig::StaticClass(), NAME_None, RF_Transient);
	Config->MaxScreenStackDepth = 1;
	Config->WidgetPoolInitialSize = 1;
	Subsystem->InjectTestUIConfig(Config);

	FPGXUIViewSnapshot Snapshot;
	Snapshot.SourceTag = TAG_PGX_UI_View_Default.GetTag();
	Snapshot.ViewName = TEXT("AutomationPresentationOnly");
	Snapshot.PayloadSummary = TEXT("presentation payload only; no gameplay target or domain mutation");
	Snapshot.TimestampSeconds = 1.0;

	TestTrue(TEXT("PresentationOnly screen manager exists"), IsValid(Subsystem->GetScreenManager()));
	TestTrue(TEXT("PresentationOnly notification manager exists"), IsValid(Subsystem->GetNotificationManager()));
	TestTrue(TEXT("PresentationOnly widget pool exists"), IsValid(Subsystem->GetWidgetPool()));
	TestEqual(TEXT("PresentationOnly configured stack depth"), Subsystem->GetScreenManager()->GetMaxStackDepth(), 1);
	TestEqual(TEXT("PresentationOnly configured pool capacity"), Subsystem->GetWidgetPool()->GetCapacity(), 1);
	TestTrue(TEXT("PresentationOnly snapshot tag valid"), Snapshot.SourceTag == TAG_PGX_UI_View_Default.GetTag());
	TestFalse(TEXT("PresentationOnly snapshot payload visible"), Snapshot.PayloadSummary.IsEmpty());
	return true;
}

// ============================================================================
// EN: Observability support — IPGXObservable schema validation tests for
//     all 4 PGXUI authoring DA classes (UPGXUIConfig + UPGXScreenDefinition +
//     UPGXNotificationProfile + UPGXWidgetPoolProfile). Mirror PGXEnvironment
//     8.3.B / PGXAI 8.3.C reference. NewObject in transient package — no
//     PIE/world fixture required.
// ES: Observability support — tests de validacion de schema para adopcion
//     IPGXObservable de las 4 clases authoring DA PGXUI. Mirror referencia
//     PGXEnvironment 8.3.B / PGXAI 8.3.C. NewObject en transient package —
//     no se requiere fixture PIE/world.
// ============================================================================

namespace PGXUIObservabilityAutomation
{
	// EN: Shared validator for the 4-method IPGXObservable contract. Returns
	//     bool result + populates AddInfo with the test class name for
	//     easy triage when a single-plugin Run reports failure on a specific
	//     class.
	// ES: Validador compartido para el contrato 4-method IPGXObservable.
	//     Retorna bool + AddInfo con nombre de clase para triage facil.
	template<typename TConfigClass>
	bool ValidateObservableContract(FAutomationTestBase& Test, const TCHAR* ExpectedTypeName)
	{
		TConfigClass* Instance = NewObject<TConfigClass>(
			GetTransientPackage(), TConfigClass::StaticClass(), NAME_None, RF_Transient);
		if (!Test.TestNotNull(*FString::Printf(TEXT("%s instance"), ExpectedTypeName), Instance))
		{
			return false;
		}

		const FName SchemaVersion = Instance->GetSchemaVersion();
		Test.TestEqual(*FString::Printf(TEXT("%s::GetSchemaVersion is 1.0"), ExpectedTypeName),
			SchemaVersion, FName(TEXT("1.0")));

		const FPGXSchemaDescriptor Descriptor = Instance->GetSchemaDescriptor();
		Test.TestEqual(*FString::Printf(TEXT("%s schema TypeName matches"), ExpectedTypeName),
			Descriptor.TypeName, TConfigClass::StaticClass()->GetFName());
		Test.TestEqual(*FString::Printf(TEXT("%s schema SchemaVersion matches"), ExpectedTypeName),
			Descriptor.SchemaVersion, SchemaVersion);
		Test.TestTrue(*FString::Printf(TEXT("%s schema Fields > 0"), ExpectedTypeName),
			Descriptor.Fields.Num() > 0);

		const FPGXJsonValue Envelope = Instance->ToJson();
		Test.TestFalse(*FString::Printf(TEXT("%s ToJson envelope non-empty"), ExpectedTypeName),
			Envelope.IsEmpty());
		Test.TestTrue(*FString::Printf(TEXT("%s envelope contains type"), ExpectedTypeName),
			Envelope.JsonString.Contains(FString::Printf(TEXT("\"type\":\"%s\""), ExpectedTypeName)));
		Test.TestTrue(*FString::Printf(TEXT("%s envelope contains 1.0 version"), ExpectedTypeName),
			Envelope.JsonString.Contains(TEXT("\"version\":\"1.0\"")));

		const FPGXJsonValue EmptyJson;
		const FPGXValidationResult EmptyResult = Instance->FromJson(EmptyJson);
		Test.TestFalse(*FString::Printf(TEXT("%s FromJson rejects empty"), ExpectedTypeName),
			EmptyResult.bValid);

		const FPGXValidationResult OkResult = Instance->FromJson(Envelope);
		Test.TestTrue(*FString::Printf(TEXT("%s FromJson accepts envelope"), ExpectedTypeName),
			OkResult.bValid);

		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUIConfigObservableSchema,
	"PGX.UI.ConfigObservableSchema",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXUIConfigObservableSchema::RunTest(const FString& /*Parameters*/)
{
	return PGXUIObservabilityAutomation::ValidateObservableContract<UPGXUIConfig>(*this, TEXT("PGXUIConfig"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUIScreenDefinitionObservableSchema,
	"PGX.UI.ScreenDefinitionObservableSchema",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXUIScreenDefinitionObservableSchema::RunTest(const FString& /*Parameters*/)
{
	return PGXUIObservabilityAutomation::ValidateObservableContract<UPGXScreenDefinition>(*this, TEXT("PGXScreenDefinition"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUINotificationProfileObservableSchema,
	"PGX.UI.NotificationProfileObservableSchema",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXUINotificationProfileObservableSchema::RunTest(const FString& /*Parameters*/)
{
	return PGXUIObservabilityAutomation::ValidateObservableContract<UPGXNotificationProfile>(*this, TEXT("PGXNotificationProfile"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUIWidgetPoolProfileObservableSchema,
	"PGX.UI.WidgetPoolProfileObservableSchema",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXUIWidgetPoolProfileObservableSchema::RunTest(const FString& /*Parameters*/)
{
	return PGXUIObservabilityAutomation::ValidateObservableContract<UPGXWidgetPoolProfile>(*this, TEXT("PGXWidgetPoolProfile"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUI_Stabilization_ModalLayerLifoFocusAndExternalDestruction,
	"PGX.UI.Stabilization.ModalLayerLifoFocusAndExternalDestruction",
	PGX_UI_AUTOMATION_FLAGS)

bool FPGXUI_Stabilization_ModalLayerLifoFocusAndExternalDestruction::RunTest(const FString& /*Parameters*/)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("GameInstance"), GI))
	{
		return false;
	}
	GI->AddToRoot();
	GI->InitializeStandalone(TEXT("PGXUIStabScreenWorld"));

	UPGXUISubsystem* UI = GI->GetSubsystem<UPGXUISubsystem>();
	UPGXScreenManager* Mgr = IsValid(UI) ? UI->GetScreenManager() : nullptr;
	if (!TestNotNull(TEXT("ScreenManager"), Mgr))
	{
		const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GI);
		GI->Shutdown();
		GI->RemoveFromRoot();
		return false;
	}

	APlayerController* PC = nullptr;
	if (UWorld* World = GI->GetWorld())
	{
		PC = World->SpawnActor<APlayerController>();
		if (PC)
		{
			PC->bShowMouseCursor = false;
			ULocalPlayer* LP = NewObject<ULocalPlayer>(GEngine, ULocalPlayer::StaticClass(), NAME_None, RF_Transient);
			LP->PlayerAdded(GI->GetGameViewportClient(), FPlatformUserId::CreateFromInternalId(0));
			PC->SetPlayer(LP);
			GI->AddLocalPlayer(LP, FPlatformUserId::CreateFromInternalId(0));
		}
	}

	UPGXUITestEventReceiver* Receiver = NewObject<UPGXUITestEventReceiver>(
		GetTransientPackage(), UPGXUITestEventReceiver::StaticClass(), NAME_None, RF_Transient);
	Mgr->OnScreenOpened.AddDynamic(Receiver, &UPGXUITestEventReceiver::HandleScreenOpened);
	Mgr->OnScreenClosed.AddDynamic(Receiver, &UPGXUITestEventReceiver::HandleScreenClosed);

	// 1) Push higher-layer modal THEN lower-layer HUD -> PopScreen must pop the higher-layer modal first!
	UPGXUITestConcreteWidget* ModalWidget = NewObject<UPGXUITestConcreteWidget>(
		GI, UPGXUITestConcreteWidget::StaticClass(), NAME_None, RF_Transient);
	UPGXUITestConcreteWidget* HudWidget = NewObject<UPGXUITestConcreteWidget>(
		GI, UPGXUITestConcreteWidget::StaticClass(), NAME_None, RF_Transient);

	const FPGXUIResult ModalRes = Mgr->PushScreenEx(TAG_PGX_UI_Screen_Layer_Modal.GetTag(), TEXT("ModalTop"), 100, true, ModalWidget, PC);
	const FPGXUIResult HudRes = Mgr->PushScreenEx(TAG_PGX_UI_Screen_Layer_HUD.GetTag(), TEXT("HudBase"), 0, false, HudWidget, PC);
	TestTrue(TEXT("Modal push succeeded"), ModalRes.bSuccess);
	TestTrue(TEXT("HUD push succeeded"), HudRes.bSuccess);
	TestTrue(TEXT("UPGXScreen::IsScreenOpen true after push"), ModalWidget->IsScreenOpen());
	TestEqual(TEXT("Input mode switched to UIOnly when modal active"), Mgr->GetEffectiveInputFocusMode(), EPGXUIInputFocusMode::UIOnly);
	if (PC)
	{
		TestTrue(TEXT("PlayerController mouse cursor enabled during modal"), PC->bShowMouseCursor);
	}

	const FPGXUIResult PopRes = Mgr->PopScreen();
	TestTrue(TEXT("PopScreen succeeded"), PopRes.bSuccess);
	TestEqual(TEXT("PopScreen popped highest layer (Modal), not last pushed (HUD)"), PopRes.Handle, ModalRes.Handle);
	TestFalse(TEXT("Modal OnScreenClosed called"), ModalWidget->IsScreenOpen());
	TestTrue(TEXT("HUD remains open"), Mgr->HasScreen(HudRes.Handle));
	TestEqual(TEXT("Input mode restored to GameOnly after modal popped"), Mgr->GetEffectiveInputFocusMode(), EPGXUIInputFocusMode::GameOnly);
	if (PC)
	{
		TestFalse(TEXT("PlayerController original mouse cursor state restored"), PC->bShowMouseCursor);
	}
	TestEqual(TEXT("OnScreenClosed emitted with Closed state"), Receiver->LastClosedScreen.State, EPGXUIScreenState::Closed);

	// 2) Reject non-Screen tag (Notification tag) cleanly
	const FPGXUIResult WrongBranch = Mgr->PushScreen(TAG_PGX_UI_Notification_Info.GetTag(), TEXT("NotAScreen"), 0);
	TestFalse(TEXT("Non-Screen tag rejected"), WrongBranch.bSuccess);
	TestEqual(TEXT("Non-Screen tag yields InvalidScreen"), WrongBranch.Code, EPGXUIResultCode::InvalidScreen);

	// 3) External widget destruction pruning + modal focus restore
	UPGXUITestConcreteWidget* DestroyedModal = NewObject<UPGXUITestConcreteWidget>(
		GI, UPGXUITestConcreteWidget::StaticClass(), NAME_None, RF_Transient);
	const FPGXUIResult ExtModalRes = Mgr->PushScreenEx(TAG_PGX_UI_Screen_Layer_Modal.GetTag(), TEXT("ExtModal"), 50, true, DestroyedModal, PC);
	TestTrue(TEXT("External modal push succeeded"), ExtModalRes.bSuccess);
	TestEqual(TEXT("Mode back to UIOnly"), Mgr->GetEffectiveInputFocusMode(), EPGXUIInputFocusMode::UIOnly);

	DestroyedModal->MarkAsGarbage();
	const int32 PrunedCount = Mgr->PruneInvalidScreens();
	TestEqual(TEXT("PruneInvalidScreens detected externally destroyed modal"), PrunedCount, 1);
	TestFalse(TEXT("Destroyed modal no longer tracked"), Mgr->HasScreen(ExtModalRes.Handle));
	TestEqual(TEXT("Input mode restored to GameOnly after external modal destruction"), Mgr->GetEffectiveInputFocusMode(), EPGXUIInputFocusMode::GameOnly);

	// 4) OpenScreenFromDefinition + UPGXLoadingScreen NaN clamp
	UPGXScreenDefinition* Def = NewObject<UPGXScreenDefinition>(GetTransientPackage(), UPGXScreenDefinition::StaticClass(), NAME_None, RF_Transient);
	Def->ScreenTag = TAG_PGX_UI_Screen_Type_Default.GetTag();
	Def->LayerTag = TAG_PGX_UI_Screen_Layer_Menu.GetTag();
	Def->WidgetClass = TSoftClassPtr<UUserWidget>(UPGXUITestLoadingWidget::StaticClass());
	Def->LayerOrder = 5;
	Def->bIsModal = true;
	const FPGXUIResult DefOpenRes = UPGXUIBlueprintLibrary::OpenScreenFromDefinition(GI, Def, PC);
	TestTrue(TEXT("OpenScreenFromDefinition succeeded"), DefOpenRes.bSuccess);
	TestEqual(TEXT("BlueprintLibrary sees UIOnly focus mode"), UPGXUIBlueprintLibrary::GetEffectiveInputFocusMode(GI), EPGXUIInputFocusMode::UIOnly);

	UPGXUITestLoadingWidget* LoadWidget = NewObject<UPGXUITestLoadingWidget>(GetTransientPackage(), UPGXUITestLoadingWidget::StaticClass(), NAME_None, RF_Transient);
	LoadWidget->UpdateProgress(0.45f);
	LoadWidget->UpdateProgress(std::numeric_limits<float>::quiet_NaN());
	TestTrue(TEXT("LoadingScreen ignores NaN and preserves finite progress"), FMath::IsNearlyEqual(LoadWidget->GetCurrentProgress(), 0.45f));
	LoadWidget->UpdateProgress(2.5f);
	TestTrue(TEXT("LoadingScreen clamps >1.0 to 1.0"), FMath::IsNearlyEqual(LoadWidget->GetCurrentProgress(), 1.0f));

	Mgr->OnScreenOpened.RemoveAll(Receiver);
	Mgr->OnScreenClosed.RemoveAll(Receiver);

	const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GI);
	GI->Shutdown();
	TestEqual(TEXT("Subsystem Deinitialize cleared ScreenManager"), Mgr->GetOpenScreenCount(), 0);
	GI->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUI_Stabilization_WidgetPoolUniqueHandlesAndReset,
	"PGX.UI.Stabilization.WidgetPoolUniqueHandlesAndReset",
	PGX_UI_AUTOMATION_FLAGS)

bool FPGXUI_Stabilization_WidgetPoolUniqueHandlesAndReset::RunTest(const FString& /*Parameters*/)
{
	UPGXWidgetPool* Pool = PGXUIAutomation::MakeWidgetPool(2);
	UPGXUITestEventReceiver* Receiver = NewObject<UPGXUITestEventReceiver>(
		GetTransientPackage(), UPGXUITestEventReceiver::StaticClass(), NAME_None, RF_Transient);
	Pool->OnWidgetAcquired.AddDynamic(Receiver, &UPGXUITestEventReceiver::HandleWidgetAcquired);
	Pool->OnWidgetReleased.AddDynamic(Receiver, &UPGXUITestEventReceiver::HandleWidgetReleased);

	const FPGXUIResult Acq1 = Pool->AcquireWidget(UUserWidget::StaticClass(), TEXT("SlotA"));
	TestTrue(TEXT("First acquire succeeds"), Acq1.bSuccess);

	const FPGXUIResult Rel1 = Pool->ReleaseWidget(Acq1.Handle);
	TestTrue(TEXT("First release succeeds"), Rel1.bSuccess);

	// Re-acquire the freed slot -> MUST receive a brand new unique handle!
	const FPGXUIResult Acq2 = Pool->AcquireWidget(UUserWidget::StaticClass(), TEXT("SlotB"));
	TestTrue(TEXT("Second acquire succeeds"), Acq2.bSuccess);
	TestTrue(TEXT("Reused slot issued distinct handle"), Acq1.Handle != Acq2.Handle);

	// Attempting to release the stale first handle MUST return AlreadyReleased and MUST NOT release Acq2!
	const FPGXUIResult StaleRel = Pool->ReleaseWidget(Acq1.Handle);
	TestFalse(TEXT("Releasing stale handle fails"), StaleRel.bSuccess);
	TestEqual(TEXT("Releasing stale handle returns AlreadyReleased"), StaleRel.Code, EPGXUIResultCode::AlreadyReleased);
	TestTrue(TEXT("Active handle Acq2 unaffected by stale release"), Pool->HasAcquiredWidget(Acq2.Handle));

	Pool->OnWidgetAcquired.RemoveAll(Receiver);
	Pool->OnWidgetReleased.RemoveAll(Receiver);
	TestEqual(TEXT("Acquire delegate fired twice"), Receiver->WidgetsAcquired, 2);
	TestEqual(TEXT("Release delegate fired once"), Receiver->WidgetsReleased, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUI_Stabilization_NotificationBoundedQueueAndExpiration,
	"PGX.UI.Stabilization.NotificationBoundedQueueAndExpiration",
	PGX_UI_AUTOMATION_FLAGS)

bool FPGXUI_Stabilization_NotificationBoundedQueueAndExpiration::RunTest(const FString& /*Parameters*/)
{
	UPGXNotificationManager* Mgr = NewObject<UPGXNotificationManager>(GetTransientPackage(), UPGXNotificationManager::StaticClass(), NAME_None, RF_Transient);
	Mgr->Initialize(std::numeric_limits<float>::quiet_NaN(), 2);

	// Reject NaN display time and wrong tag branch
	FPGXUINotificationRequest BadNaN = PGXUIAutomation::MakeNotificationRequest(5, TEXT("BadNaN"));
	BadNaN.DisplayTimeSeconds = std::numeric_limits<float>::quiet_NaN();
	TestFalse(TEXT("NaN DisplayTime rejected"), Mgr->EnqueueNotification(BadNaN).bSuccess);

	FPGXUINotificationRequest WrongTag = PGXUIAutomation::MakeNotificationRequest(5, TEXT("WrongTag"));
	WrongTag.NotificationTag = TAG_PGX_UI_Screen_Default.GetTag();
	TestFalse(TEXT("Non-Notification tag rejected"), Mgr->EnqueueNotification(WrongTag).bSuccess);

	// Deterministic tie-breaking FIFO within equal priority + bounded eviction of lowest priority
	FPGXUINotificationRequest LowReq = PGXUIAutomation::MakeNotificationRequest(1, TEXT("Low"));
	LowReq.DisplayTimeSeconds = 1.0f;
	FPGXUINotificationRequest HighReq1 = PGXUIAutomation::MakeNotificationRequest(10, TEXT("High1"));
	HighReq1.DisplayTimeSeconds = 2.0f;
	FPGXUINotificationRequest HighReq2 = PGXUIAutomation::MakeNotificationRequest(10, TEXT("High2"));
	HighReq2.DisplayTimeSeconds = 5.0f;

	const FPGXUIResult ResLow = Mgr->EnqueueNotification(LowReq);
	const FPGXUIResult ResHigh1 = Mgr->EnqueueNotification(HighReq1);
	const FPGXUIResult ResHigh2 = Mgr->EnqueueNotification(HighReq2);

	TestTrue(TEXT("ResLow queued"), ResLow.bSuccess);
	TestTrue(TEXT("ResHigh1 queued"), ResHigh1.bSuccess);
	TestTrue(TEXT("ResHigh2 queued"), ResHigh2.bSuccess);
	TestEqual(TEXT("Queue strictly bounded to MaxQueueDepth=2"), Mgr->GetQueuedNotificationCount(), 2);
	TestFalse(TEXT("Lowest priority entry evicted on overflow"), Mgr->HasNotification(ResLow.Handle));

	const TArray<FPGXUINotificationEntry> Snapshot = Mgr->GetNotificationQueueSnapshot();
	if (TestEqual(TEXT("Snapshot holds 2 entries"), Snapshot.Num(), 2))
	{
		TestEqual(TEXT("Equal priority FIFO first is High1"), Snapshot[0].Request.Message.ToString(), FString(TEXT("High1")));
		TestEqual(TEXT("Equal priority FIFO second is High2"), Snapshot[1].Request.Message.ToString(), FString(TEXT("High2")));

		const double FutureExpire = Snapshot[0].QueuedTimeSeconds + 2.5;
		const int32 ExpiredCount = Mgr->ExpireNotifications(FutureExpire);
		TestEqual(TEXT("ExpireNotifications dismissed High1 only"), ExpiredCount, 1);
		TestFalse(TEXT("High1 expired"), Mgr->HasNotification(ResHigh1.Handle));
		TestTrue(TEXT("High2 still queued"), Mgr->HasNotification(ResHigh2.Handle));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUI_Stabilization_SubsystemSettingsLifecycleAndOverride,
	"PGX.UI.Stabilization.SubsystemSettingsLifecycleAndOverride",
	PGX_UI_AUTOMATION_FLAGS)

bool FPGXUI_Stabilization_SubsystemSettingsLifecycleAndOverride::RunTest(const FString& /*Parameters*/)
{
	UPGXUISettings* Settings = GetMutableDefault<UPGXUISettings>();
	if (!TestNotNull(TEXT("Settings"), Settings))
	{
		return false;
	}

	struct FScopedUISettingsGuard
	{
		UPGXUISettings* Ptr = nullptr;
		TSoftObjectPtr<UPGXUIConfig> Saved;
		explicit FScopedUISettingsGuard(UPGXUISettings* InPtr)
			: Ptr(InPtr), Saved(InPtr ? InPtr->ActiveConfig : TSoftObjectPtr<UPGXUIConfig>()) {}
		~FScopedUISettingsGuard() { if (Ptr) { Ptr->ActiveConfig = Saved; } }
	} SettingsGuard(Settings);

	UPGXUIConfig* Config = NewObject<UPGXUIConfig>(GetTransientPackage(), UPGXUIConfig::StaticClass(), NAME_None, RF_Transient);
	Config->MaxScreenStackDepth = 7;
	Config->WidgetPoolInitialSize = 0;
	Config->WidgetPoolMaxCapacity = 24;
	Settings->ActiveConfig = Config;

	struct FScopedUIOverrideGuard
	{
		FScopedUIOverrideGuard() { UPGXUITestOverrideSubsystem::bAllowTestOverrideCreation = true; }
		~FScopedUIOverrideGuard() { UPGXUITestOverrideSubsystem::bAllowTestOverrideCreation = false; }
	} OverrideGuard;

	UGameInstance* GI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
	GI->AddToRoot();
	GI->InitializeStandalone(TEXT("PGXUIOverrideWorld"));

	UPGXUISubsystem* Resolved = FPGXSubsystemResolver::GetGISubsystem<UPGXUISubsystem>(GI);
	TestNotNull(TEXT("FPGXSubsystemResolver resolved override UPGXUISubsystem"), Resolved);
	// In UE 5.6+, GetSubsystem<Base>() polymorphically returns the override subclass when base yields.
	const TArray<UPGXUISubsystem*> AllUISubs = GI->GetSubsystemArrayCopy<UPGXUISubsystem>();
	TestEqual(TEXT("Only override UPGXUISubsystem instance created (base yielded)"), AllUISubs.Num(), 1);
	if (AllUISubs.Num() == 1)
	{
		TestEqual(TEXT("Single UPGXUISubsystem instance is override class"), AllUISubs[0]->GetClass(), UPGXUITestOverrideSubsystem::StaticClass());
	}
	if (Resolved)
	{
		TestTrue(TEXT("Resolved subsystem is override class"), Resolved->IsA<UPGXUITestOverrideSubsystem>());
		TestTrue(TEXT("Settings ActiveConfig loaded during Initialize"), Resolved->GetUIConfig() == Config);
		TestEqual(TEXT("Stack depth configured from Settings ActiveConfig"), Resolved->GetScreenManager()->GetMaxStackDepth(), 7);
		TestEqual(TEXT("Zero WidgetPoolInitialSize defers to WidgetPoolMaxCapacity=24"), Resolved->GetWidgetPool()->GetCapacity(), 24);

		FPGXUIViewSnapshot Snap;
		Snap.SourceTag = TAG_PGX_UI_View_Default.GetTag();
		Snap.ViewName = TEXT("StabView");
		Snap.PayloadSummary = TEXT("Ready");
		TestTrue(TEXT("PublishViewSnapshot succeeded"), UPGXUIBlueprintLibrary::PublishViewSnapshot(GI, Snap));
		FPGXUIViewSnapshot LoadedSnap;
		TestTrue(TEXT("GetViewSnapshot retrieved published snapshot"), Resolved->GetViewSnapshot(TAG_PGX_UI_View_Default.GetTag(), LoadedSnap));
	}

	const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GI);
	GI->Shutdown();
	if (Resolved)
	{
		TestNull(TEXT("Post-Deinitialize GetScreenManager returns null cleanly"), Resolved->GetScreenManager());
	}
	GI->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXUI_Stabilization_ObservabilityRoundTripAndValidation,
	"PGX.UI.Stabilization.ObservabilityRoundTripAndValidation",
	PGX_UI_AUTOMATION_FLAGS)

bool FPGXUI_Stabilization_ObservabilityRoundTripAndValidation::RunTest(const FString& /*Parameters*/)
{
	UPGXUIConfig* SrcCfg = NewObject<UPGXUIConfig>(GetTransientPackage(), UPGXUIConfig::StaticClass(), NAME_None, RF_Transient);
	SrcCfg->DefaultTransitionDuration = 0.75f;
	SrcCfg->MaxScreenStackDepth = 12;
	SrcCfg->WidgetPoolMaxCapacity = 48;

	UPGXUIConfig* DstCfg = NewObject<UPGXUIConfig>(GetTransientPackage(), UPGXUIConfig::StaticClass(), NAME_None, RF_Transient);
	TestTrue(TEXT("UPGXUIConfig JSON round-trip valid"), DstCfg->FromJson(SrcCfg->ToJson()).bValid);
	TestEqual(TEXT("MaxScreenStackDepth round-tripped"), DstCfg->MaxScreenStackDepth, 12);
	TestEqual(TEXT("WidgetPoolMaxCapacity round-tripped"), DstCfg->WidgetPoolMaxCapacity, 48);

	// Reject out-of-range MaxScreenStackDepth without mutating existing config
	FPGXJsonValue BadJson;
	BadJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXUIConfig\",\"version\":\"1.0\"},\"data\":{\"MaxScreenStackDepth\":999}}");
	TestFalse(TEXT("Out-of-range MaxScreenStackDepth rejected"), DstCfg->FromJson(BadJson).bValid);
	TestEqual(TEXT("Failed FromJson leaves MaxScreenStackDepth unchanged"), DstCfg->MaxScreenStackDepth, 12);

	// UPGXWidgetPoolProfile cross-field validation (InitialCapacity > MaxCapacity)
	UPGXWidgetPoolProfile* PoolProf = NewObject<UPGXWidgetPoolProfile>(GetTransientPackage(), UPGXWidgetPoolProfile::StaticClass(), NAME_None, RF_Transient);
	FPGXJsonValue BadCapJson;
	BadCapJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXWidgetPoolProfile\",\"version\":\"1.0\"},\"data\":{\"InitialCapacity\":100,\"MaxCapacity\":50}}");
	TestFalse(TEXT("InitialCapacity > MaxCapacity rejected"), PoolProf->FromJson(BadCapJson).bValid);

	// ValidateTagInNamespace rejects root anchor exact match
	TArray<FString> TagIssues;
	TestFalse(TEXT("ValidateTagInNamespace rejects root anchor equal to NamespaceRoot"),
		UPGXUITestUtility::ValidateTagInNamespace(TAG_PGX_UI_Screen_Layer.GetTag(), TAG_PGX_UI_Screen_Layer.GetTag(), TagIssues));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

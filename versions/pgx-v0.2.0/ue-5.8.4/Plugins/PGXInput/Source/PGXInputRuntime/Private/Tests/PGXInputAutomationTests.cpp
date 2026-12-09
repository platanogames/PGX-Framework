// Copyright PGX Framework. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "PGXInputBuffer.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "PGXInputBlueprintLibrary.h"
#include "PGXInputConfig.h"
#include "PGXInputContext.h"
#include "PGXInputDeviceManager.h"
#include "PGXInputSettings.h"
#include "PGXInputSubsystem.h"
#include "PGXInputTestTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Misc/AutomationTest.h"
#include "Observability/PGXObservable.h"
#include "Tags/PGXInputTags.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Utils/FPGXSubsystemResolver.h"
#include <limits>

namespace PGXInputAutomation
{
#define PGX_INPUT_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	struct FScopedInputSubsystemFixture
	{
		explicit FScopedInputSubsystemFixture(FAutomationTestBase& InTest)
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXInput automation setup failed: engine is unavailable."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(
				GEngine,
				UGameInstance::StaticClass(),
				NAME_None,
				RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXInput automation setup failed: could not create transient GameInstance."));
				return;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(TEXT("PGXInputAutomationWorld"));
			InputSubsystem = GameInstance->GetSubsystem<UPGXInputSubsystem>();
			if (!InputSubsystem)
			{
				Test.AddError(TEXT("PGXInput automation setup failed: UPGXInputSubsystem missing."));
			}
		}

		~FScopedInputSubsystemFixture()
		{
			if (!GameInstance)
			{
				return;
			}

			const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
			GameInstance->Shutdown();
			if (GameInstance->IsRooted())
			{
				GameInstance->RemoveFromRoot();
			}
		}

		FScopedInputSubsystemFixture(const FScopedInputSubsystemFixture&) = delete;
		FScopedInputSubsystemFixture& operator=(const FScopedInputSubsystemFixture&) = delete;

		UPGXInputSubsystem* Get() const { return InputSubsystem; }
		UGameInstance* GetGameInstance() const { return GameInstance; }

		ULocalPlayer* CreateLocalPlayer(int32 ControllerIndex, APlayerController*& OutPC)
		{
			OutPC = nullptr;
			if (!GameInstance)
			{
				return nullptr;
			}

			ULocalPlayer* LP = NewObject<ULocalPlayer>(GEngine, ULocalPlayer::StaticClass(), NAME_None, RF_Transient);
			if (!LP)
			{
				return nullptr;
			}

			const FPlatformUserId UserId = FPlatformUserId::CreateFromInternalId(ControllerIndex);
			GameInstance->AddLocalPlayer(LP, UserId);
			if (!LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				LP->PlayerAdded(GameInstance->GetGameViewportClient(), UserId);
			}

			if (UWorld* World = GameInstance->GetWorld())
			{
				OutPC = World->SpawnActor<APlayerController>();
				if (OutPC)
				{
					OutPC->PlayerInput = NewObject<UEnhancedPlayerInput>(OutPC, UEnhancedPlayerInput::StaticClass(), NAME_None, RF_Transient);
					OutPC->SetPlayer(LP);
					if (UEnhancedInputLocalPlayerSubsystem* EI = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
					{
						if (!EI->GetPlayerInput())
						{
							EI->PlayerControllerChanged(OutPC);
						}
					}
				}
			}

			return LP;
		}

		UPGXInputDeviceManager* GetDeviceManager() const
		{
			return GameInstance ? GameInstance->GetSubsystem<UPGXInputDeviceManager>() : nullptr;
		}

	private:
		FAutomationTestBase& Test;
		UGameInstance* GameInstance = nullptr;
		UPGXInputSubsystem* InputSubsystem = nullptr;
	};

	UPGXInputConfig* MakeConfig(const TCHAR* Name, int32 Capacity = 16, float WindowSeconds = 0.15f)
	{
		UPGXInputConfig* Config = NewObject<UPGXInputConfig>(GetTransientPackage(), UPGXInputConfig::StaticClass(), FName(Name), RF_Transient);
		Config->InputBufferCapacity = Capacity;
		Config->InputBufferWindowSeconds = WindowSeconds;
		return Config;
	}

	UPGXInputContext* MakeContext(const TCHAR* Name, FGameplayTag ContextTag, int32 Priority, EPGXInputContextActivationMode ActivationMode = EPGXInputContextActivationMode::Additive)
	{
		UPGXInputContext* Context = NewObject<UPGXInputContext>(GetTransientPackage(), UPGXInputContext::StaticClass(), FName(Name), RF_Transient);
		Context->ContextTag = ContextTag;
		Context->ContextName = FName(Name);
		Context->Priority = Priority;
		Context->ActivationMode = ActivationMode;
		return Context;
	}

	UInputMappingContext* MakeMappingContext(const TCHAR* Name)
	{
		return NewObject<UInputMappingContext>(GetTransientPackage(), UInputMappingContext::StaticClass(), FName(Name), RF_Transient);
	}
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_SettingsAccessorAutomationTest,
	"PGX.Input.SettingsAccessor", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_SettingsAccessorAutomationTest::RunTest(const FString& Parameters)
{
	const UPGXInputSettings* Settings = GetDefault<UPGXInputSettings>();
	TestNotNull(TEXT("SettingsAccessor default settings"), Settings);
	if (!Settings)
	{
		return false;
	}

	TestEqual(TEXT("SettingsAccessor category"), Settings->GetCategoryName(), FName(TEXT("PGX")));
	TestTrue(TEXT("SettingsAccessor default discovery mode"), Settings->DiscoveryMode == EPGXInputDiscoveryMode::AssetRegistryScan);
	TestTrue(TEXT("SettingsAccessor ActiveConfig default empty"), Settings->ActiveConfig.IsNull());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_ContextActivationPrioritySortAutomationTest,
	"PGX.Input.preview.ContextActivationPrioritySort", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_ContextActivationPrioritySortAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_Priority")));

	UPGXInputContext* DefaultContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Default"), TAG_PGX_Input_Context_Default.GetTag(), 5);
	UPGXInputContext* MenuContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Menu"), TAG_PGX_Input_Context_Menu.GetTag(), 10);
	UPGXInputContext* GameplayContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Gameplay"), TAG_PGX_Input_Context_Gameplay.GetTag(), 20);
	Input->InjectTestContext(DefaultContext);
	Input->InjectTestContext(MenuContext);
	Input->InjectTestContext(GameplayContext);

	Input->ActivateContext(MenuContext->ContextTag);
	Input->ActivateContext(GameplayContext->ContextTag);
	Input->ActivateContext(DefaultContext->ContextTag);

	const TArray<FPGXActiveInputContextEntry> ActiveContexts = Input->GetActiveContexts();
	TestEqual(TEXT("ContextActivationPrioritySort active count"), ActiveContexts.Num(), 3);
	if (ActiveContexts.Num() == 3)
	{
		TestTrue(TEXT("Highest priority context first"), ActiveContexts[0].ContextTag == TAG_PGX_Input_Context_Gameplay.GetTag());
		TestTrue(TEXT("Middle priority context second"), ActiveContexts[1].ContextTag == TAG_PGX_Input_Context_Menu.GetTag());
		TestTrue(TEXT("Lowest priority context third"), ActiveContexts[2].ContextTag == TAG_PGX_Input_Context_Default.GetTag());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_ContextActivationAlreadyActiveAutomationTest,
	"PGX.Input.preview.ContextActivationAlreadyActive", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_ContextActivationAlreadyActiveAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_AlreadyActive")));
	UPGXInputContext* GameplayContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Gameplay_AlreadyActive"), TAG_PGX_Input_Context_Gameplay.GetTag(), 10);
	Input->InjectTestContext(GameplayContext);

	const FPGXInputContextResult FirstResult = Input->ActivateContext(GameplayContext->ContextTag);
	const FPGXInputContextResult SecondResult = Input->ActivateContext(GameplayContext->ContextTag);

	TestTrue(TEXT("First activation succeeds"), FirstResult.bSuccess && FirstResult.Code == EPGXInputContextResultCode::Success);
	TestTrue(TEXT("Second activation returns typed AlreadyActive"), SecondResult.bSuccess && SecondResult.Code == EPGXInputContextResultCode::AlreadyActive);
	TestEqual(TEXT("AlreadyActive does not duplicate stack entry"), Input->GetActiveContextCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_ExclusiveContextPrunesLowerPriorityAutomationTest,
	"PGX.Input.preview.ExclusiveContextPrunesLowerPriority", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_ExclusiveContextPrunesLowerPriorityAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_Exclusive")));
	UPGXInputContext* GameplayContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Gameplay_Exclusive"), TAG_PGX_Input_Context_Gameplay.GetTag(), 5);
	UPGXInputContext* MenuContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Menu_Exclusive"), TAG_PGX_Input_Context_Menu.GetTag(), 10, EPGXInputContextActivationMode::Exclusive);
	Input->InjectTestContext(GameplayContext);
	Input->InjectTestContext(MenuContext);

	Input->ActivateContext(GameplayContext->ContextTag);
	const FPGXInputContextResult MenuResult = Input->ActivateContext(MenuContext->ContextTag);

	TestTrue(TEXT("Exclusive activation succeeds"), MenuResult.bSuccess);
	TestFalse(TEXT("Exclusive activation prunes lower-priority context"), Input->IsContextActive(GameplayContext->ContextTag));
	TestTrue(TEXT("Exclusive context remains active"), Input->IsContextActive(MenuContext->ContextTag));
	TestEqual(TEXT("Exclusive stack has one entry"), Input->GetActiveContextCount(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_ExclusiveContextKeepsHigherPriorityAutomationTest,
	"PGX.Input.preview.ExclusiveContextKeepsHigherPriority", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_ExclusiveContextKeepsHigherPriorityAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_ExclusiveKeepsHigher")));
	UPGXInputContext* GameplayContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Gameplay_HigherPriority"), TAG_PGX_Input_Context_Gameplay.GetTag(), 20);
	UPGXInputContext* MenuContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Menu_LowerExclusive"), TAG_PGX_Input_Context_Menu.GetTag(), 10, EPGXInputContextActivationMode::Exclusive);
	Input->InjectTestContext(GameplayContext);
	Input->InjectTestContext(MenuContext);

	Input->ActivateContext(GameplayContext->ContextTag);
	const FPGXInputContextResult MenuResult = Input->ActivateContext(MenuContext->ContextTag);

	TestTrue(TEXT("Exclusive activation succeeds"), MenuResult.bSuccess);
	TestTrue(TEXT("Exclusive activation keeps higher-priority additive context"), Input->IsContextActive(GameplayContext->ContextTag));
	TestTrue(TEXT("Exclusive context remains active"), Input->IsContextActive(MenuContext->ContextTag));
	TestEqual(TEXT("Exclusive stack keeps higher-priority context plus exclusive context"), Input->GetActiveContextCount(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_DeactivateContextAutomationTest,
	"PGX.Input.preview.DeactivateContext", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_DeactivateContextAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_Deactivate")));
	UPGXInputContext* MenuContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Menu_Deactivate"), TAG_PGX_Input_Context_Menu.GetTag(), 10);
	Input->InjectTestContext(MenuContext);
	Input->ActivateContext(MenuContext->ContextTag);

	const FPGXInputContextResult DeactivateResult = Input->DeactivateContext(MenuContext->ContextTag);
	const FPGXInputContextResult RepeatResult = Input->DeactivateContext(MenuContext->ContextTag);

	TestTrue(TEXT("Deactivate succeeds"), DeactivateResult.bSuccess && DeactivateResult.Code == EPGXInputContextResultCode::Success);
	TestTrue(TEXT("Deactivate removes active context"), !Input->IsContextActive(MenuContext->ContextTag));
	TestTrue(TEXT("Repeat deactivate returns AlreadyInactive"), RepeatResult.bSuccess && RepeatResult.Code == EPGXInputContextResultCode::AlreadyInactive);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_LocalPlayerApplyMissingMappingTypedFailureAutomationTest,
	"PGX.Input.preview.LocalPlayerApplyMissingMappingTypedFailure", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_LocalPlayerApplyMissingMappingTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_LocalPlayerMissingMapping")));
	UPGXInputContext* GameplayContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Gameplay_NoMapping"), TAG_PGX_Input_Context_Gameplay.GetTag(), 10);
	Input->InjectTestContext(GameplayContext);

	const FPGXInputContextResult Result = Input->ActivateContextForLocalPlayer(GameplayContext->ContextTag, nullptr);

	TestFalse(TEXT("Missing MappingContext does not silently succeed"), Result.bSuccess);
	TestTrue(TEXT("Missing MappingContext returns typed code"), Result.Code == EPGXInputContextResultCode::MappingContextMissing);
	TestEqual(TEXT("Missing MappingContext does not mutate PGX stack"), Input->GetActiveContextCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_LocalPlayerApplyMissingPlayerTypedFailureAutomationTest,
	"PGX.Input.preview.LocalPlayerApplyMissingPlayerTypedFailure", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_LocalPlayerApplyMissingPlayerTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_LocalPlayerMissingPlayer")));
	UPGXInputContext* GameplayContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Gameplay_WithMapping"), TAG_PGX_Input_Context_Gameplay.GetTag(), 10);
	GameplayContext->MappingContext = PGXInputAutomation::MakeMappingContext(TEXT("PGXInput_Automation_Mapping_Gameplay"));
	Input->InjectTestContext(GameplayContext);

	const FPGXInputContextResult Result = Input->ActivateContextForLocalPlayer(GameplayContext->ContextTag, nullptr);

	TestFalse(TEXT("Missing LocalPlayer does not silently succeed"), Result.bSuccess);
	TestTrue(TEXT("Missing LocalPlayer returns typed code"), Result.Code == EPGXInputContextResultCode::LocalPlayerNotReady);
	TestEqual(TEXT("Missing LocalPlayer does not mutate PGX stack"), Input->GetActiveContextCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_LocalPlayerRemoveMissingPlayerTypedFailureAutomationTest,
	"PGX.Input.preview.LocalPlayerRemoveMissingPlayerTypedFailure", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_LocalPlayerRemoveMissingPlayerTypedFailureAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_LocalPlayerRemoveMissingPlayer")));
	UPGXInputContext* GameplayContext = PGXInputAutomation::MakeContext(TEXT("PGXInput_Automation_Gameplay_Remove"), TAG_PGX_Input_Context_Gameplay.GetTag(), 10);
	GameplayContext->MappingContext = PGXInputAutomation::MakeMappingContext(TEXT("PGXInput_Automation_Mapping_Remove"));
	Input->InjectTestContext(GameplayContext);
	Input->ActivateContext(GameplayContext->ContextTag);

	const FPGXInputContextResult Result = Input->DeactivateContextForLocalPlayer(GameplayContext->ContextTag, nullptr);

	TestFalse(TEXT("Missing LocalPlayer remove does not silently succeed"), Result.bSuccess);
	TestTrue(TEXT("Missing LocalPlayer remove returns typed code"), Result.Code == EPGXInputContextResultCode::LocalPlayerNotReady);
	TestTrue(TEXT("Missing LocalPlayer remove leaves PGX stack unchanged"), Input->IsContextActive(GameplayContext->ContextTag));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_InvalidContextFailureVisibleTypedAutomationTest,
	"PGX.Input.preview.InvalidContextFailureVisibleTyped", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_InvalidContextFailureVisibleTypedAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_Invalid")));

	const FPGXInputContextResult InvalidTagResult = Input->ActivateContext(FGameplayTag::EmptyTag);
	const FPGXInputContextResult MissingContextResult = Input->ActivateContext(TAG_PGX_Input_Context_Gameplay.GetTag());

	TestFalse(TEXT("Invalid tag does not silently succeed"), InvalidTagResult.bSuccess);
	TestTrue(TEXT("Invalid tag returns typed code"), InvalidTagResult.Code == EPGXInputContextResultCode::InvalidTag);
	TestFalse(TEXT("Missing context does not silently succeed"), MissingContextResult.bSuccess);
	TestTrue(TEXT("Missing context returns typed code"), MissingContextResult.Code == EPGXInputContextResultCode::ContextNotFound);
	TestFalse(TEXT("Failure messages are visible"), InvalidTagResult.Message.IsEmpty() || MissingContextResult.Message.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_InputBufferBoundedByConfigAutomationTest,
	"PGX.Input.preview.InputBufferBoundedByConfig", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_InputBufferBoundedByConfigAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInputBuffer* Buffer = NewObject<UPGXInputBuffer>(GetTransientPackage(), UPGXInputBuffer::StaticClass(), NAME_None, RF_Transient);
	Buffer->Configure(3, 10.0);
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Buffer->RecordInput(TAG_PGX_Input_Action_Jump.GetTag(), FVector::ZeroVector, static_cast<double>(Index));
	}

	const TArray<FPGXInputBufferEntry> Entries = Buffer->GetBufferedInputs();
	TestEqual(TEXT("InputBufferBoundedByConfig keeps configured capacity"), Entries.Num(), 3);
	if (Entries.Num() == 3)
	{
		TestTrue(TEXT("InputBufferBoundedByConfig drops oldest entry"), FMath::IsNearlyEqual(Entries[0].Timestamp, 2.0));
		TestTrue(TEXT("InputBufferBoundedByConfig keeps newest entry"), FMath::IsNearlyEqual(Entries[2].Timestamp, 4.0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_InputBufferWindowExpirationAutomationTest,
	"PGX.Input.preview.InputBufferWindowExpiration", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_InputBufferWindowExpirationAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInputBuffer* Buffer = NewObject<UPGXInputBuffer>(GetTransientPackage(), UPGXInputBuffer::StaticClass(), NAME_None, RF_Transient);
	Buffer->Configure(8, 0.25);
	Buffer->RecordInput(TAG_PGX_Input_Action_Jump.GetTag(), FVector::ZeroVector, 1.0);

	TestTrue(TEXT("InputBufferWindowExpiration recent entry visible inside window"), Buffer->ContainsRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 1.2));
	TestFalse(TEXT("InputBufferWindowExpiration old entry hidden outside window"), Buffer->ContainsRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 1.3));
	TestFalse(TEXT("InputBufferWindowExpiration cannot consume expired entry"), Buffer->ConsumeRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 1.3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_DeviceOverrideForceClearAutomationTest,
	"PGX.Input.preview.DeviceOverrideForceClear", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_DeviceOverrideForceClearAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputDeviceManager* DeviceManager = Fixture.GetDeviceManager();
	if (!TestNotNull(TEXT("Device manager fixture"), DeviceManager))
	{
		return true;
	}
	DeviceManager->SetActiveDeviceType(EPGXInputDeviceType::KeyboardMouse);
	DeviceManager->ForceDeviceType(EPGXInputDeviceType::Gamepad);

	TestTrue(TEXT("Device override is marked active"), DeviceManager->HasDeviceOverride());
	TestTrue(TEXT("Device override resolves gamepad"), DeviceManager->IsUsingGamepad());

	DeviceManager->SetActiveDeviceType(EPGXInputDeviceType::KeyboardMouse);
	TestTrue(TEXT("Forced device ignores observed device changes"), DeviceManager->IsUsingGamepad());

	DeviceManager->ClearDeviceOverride();
	DeviceManager->SetActiveDeviceType(EPGXInputDeviceType::KeyboardMouse);
	TestFalse(TEXT("Device override clears"), DeviceManager->HasDeviceOverride());
	TestTrue(TEXT("Device can return to keyboard/mouse after clear"), DeviceManager->IsUsingKeyboardMouse());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_ConfigDrivesBufferPolicyAutomationTest,
	"PGX.Input.preview.ConfigDrivesBufferPolicy", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_ConfigDrivesBufferPolicyAutomationTest::RunTest(const FString& Parameters)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!Input)
	{
		return true;
	}
	UPGXInputConfig* Config = PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_BufferPolicy"), 2, 0.5f);
	Input->InjectTestInputConfig(Config);

	UPGXInputBuffer* Buffer = Input->GetInputBuffer();
	TestTrue(TEXT("ConfigDrivesBufferPolicy buffer exists"), Buffer != nullptr);
	if (!Buffer)
	{
		return true;
	}

	TestEqual(TEXT("ConfigDrivesBufferPolicy capacity"), Buffer->GetCapacity(), 2);
	TestTrue(TEXT("ConfigDrivesBufferPolicy window"), FMath::IsNearlyEqual(Buffer->GetWindowSeconds(), 0.5));
	Buffer->RecordInput(TAG_PGX_Input_Action_Move.GetTag(), FVector::ZeroVector, 0.0);
	Buffer->RecordInput(TAG_PGX_Input_Action_Look.GetTag(), FVector::ZeroVector, 0.1);
	Buffer->RecordInput(TAG_PGX_Input_Action_Jump.GetTag(), FVector::ZeroVector, 0.2);
	TestEqual(TEXT("ConfigDrivesBufferPolicy enforces capacity"), Buffer->Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXInput_SettingsConfigLifecycleAutomationTest,
	"PGX.Input.SettingsConfigLifecycle", PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_SettingsConfigLifecycleAutomationTest::RunTest(const FString& Parameters)
{
	UPGXInputSettings* Settings = GetMutableDefault<UPGXInputSettings>();
	if (!TestNotNull(TEXT("SettingsConfigLifecycle mutable settings"), Settings))
	{
		return false;
	}

	struct FScopedSettingsRestore
	{
		UPGXInputSettings* SettingsPtr = nullptr;
		TSoftObjectPtr<UPGXInputConfig> SavedConfig;
		explicit FScopedSettingsRestore(UPGXInputSettings* InSettings)
			: SettingsPtr(InSettings)
			, SavedConfig(InSettings ? InSettings->ActiveConfig : TSoftObjectPtr<UPGXInputConfig>())
		{
		}
		~FScopedSettingsRestore()
		{
			if (SettingsPtr)
			{
				SettingsPtr->ActiveConfig = SavedConfig;
			}
		}
	} RestoreGuard(Settings);

	UPGXInputConfig* Config = PGXInputAutomation::MakeConfig(TEXT("PGXInput_Automation_SettingsConfig"), 7, 0.35f);
	UPGXInputContext* Context = PGXInputAutomation::MakeContext(
		TEXT("PGXInput_Automation_SettingsContext"), TAG_PGX_Input_Context_Default.GetTag(), 6);
	FPGXInputContextEntry Entry;
	Entry.ContextTag = Context->ContextTag;
	Entry.Context = Context;
	Config->DefaultContexts.Add(Entry);
	Settings->ActiveConfig = Config;

	for (int32 Cycle = 0; Cycle < 2; ++Cycle)
	{
		PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
		UPGXInputSubsystem* Input = Fixture.Get();
		if (!TestNotNull(*FString::Printf(TEXT("SettingsConfigLifecycle cycle %d subsystem"), Cycle + 1), Input))
		{
			continue;
		}
		UPGXInputBuffer* Buffer = Input->GetInputBuffer();
		if (!TestNotNull(*FString::Printf(TEXT("SettingsConfigLifecycle cycle %d buffer"), Cycle + 1), Buffer))
		{
			continue;
		}
		TestTrue(*FString::Printf(TEXT("SettingsConfigLifecycle cycle %d uses configured asset"), Cycle + 1),
			Input->GetActiveInputConfig() == Config);
		TestEqual(*FString::Printf(TEXT("SettingsConfigLifecycle cycle %d buffer capacity"), Cycle + 1),
			Buffer->GetCapacity(), 7);
		TestTrue(*FString::Printf(TEXT("SettingsConfigLifecycle cycle %d buffer window"), Cycle + 1),
			FMath::IsNearlyEqual(Buffer->GetWindowSeconds(), 0.35));
		TestEqual(*FString::Printf(TEXT("SettingsConfigLifecycle cycle %d context count"), Cycle + 1),
			Input->GetCount(), 1);
		TestTrue(*FString::Printf(TEXT("SettingsConfigLifecycle cycle %d default context"), Cycle + 1),
			Input->FindContextAsset(Context->ContextTag) == Context);
	}

	Settings->ActiveConfig = TSoftObjectPtr<UPGXInputConfig>(FSoftObjectPath(TEXT("/PGXInput/Tests/MissingConfig.MissingConfig")));
	{
		PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
		UPGXInputSubsystem* Input = Fixture.Get();
		if (TestNotNull(TEXT("SettingsConfigLifecycle invalid reference fallback subsystem"), Input))
		{
			TestNotNull(TEXT("SettingsConfigLifecycle invalid reference creates safe config"), Input->GetActiveInputConfig());
			TestEqual(TEXT("SettingsConfigLifecycle invalid reference has no contexts"), Input->GetCount(), 0);
			UPGXInputBuffer* FallbackBuffer = Input->GetInputBuffer();
			if (TestNotNull(TEXT("SettingsConfigLifecycle invalid reference buffer"), FallbackBuffer))
			{
				TestEqual(TEXT("SettingsConfigLifecycle invalid reference uses default buffer capacity"),
					FallbackBuffer->GetCapacity(), 16);
			}
		}
	}

	Settings->ActiveConfig.Reset();
	{
		PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
		UPGXInputSubsystem* Input = Fixture.Get();
		if (TestNotNull(TEXT("SettingsConfigLifecycle unset reference fallback subsystem"), Input))
		{
			TestNotNull(TEXT("SettingsConfigLifecycle unset reference creates safe config"), Input->GetActiveInputConfig());
			TestEqual(TEXT("SettingsConfigLifecycle unset reference has no contexts"), Input->GetCount(), 0);
		}
	}

	return true;
}

// ============================================================================
// EN: Observability support — IPGXObservable schema validation test for
//     UPGXInputConfig. Mirror PGXEnvironment 8.3.B / PGXAI / PGXUI 8.3.C
//     reference. NewObject in transient package — no PIE/world fixture.
// ES: Observability support — test de validacion de schema para adopcion
//     IPGXObservable de UPGXInputConfig. Mirror referencia PGXEnvironment
//     8.3.B / PGXAI / PGXUI 8.3.C. NewObject en transient package — sin
//     fixture PIE/world.
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXInputConfigObservableSchema,
	"PGX.Input.ConfigObservableSchema",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXInputConfigObservableSchema::RunTest(const FString& /*Parameters*/)
{
	UPGXInputConfig* Config = NewObject<UPGXInputConfig>(
		GetTransientPackage(), UPGXInputConfig::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("UPGXInputConfig instance"), Config))
	{
		return false;
	}

	const FName SchemaVersion = Config->GetSchemaVersion();
	TestEqual(TEXT("UPGXInputConfig::GetSchemaVersion is 1.0"), SchemaVersion, FName(TEXT("1.0")));

	const FPGXSchemaDescriptor Descriptor = Config->GetSchemaDescriptor();
	TestEqual(TEXT("Schema TypeName matches class"), Descriptor.TypeName, UPGXInputConfig::StaticClass()->GetFName());
	TestEqual(TEXT("Schema SchemaVersion matches"), Descriptor.SchemaVersion, SchemaVersion);
	TestTrue(TEXT("Schema Fields enumerated (>0)"), Descriptor.Fields.Num() > 0);

	const FPGXJsonValue Envelope = Config->ToJson();
	TestFalse(TEXT("ToJson envelope non-empty"), Envelope.IsEmpty());
	TestTrue(
		TEXT("ToJson envelope contains type field"),
		Envelope.JsonString.Contains(TEXT("\"type\":\"PGXInputConfig\"")));
	TestTrue(
		TEXT("ToJson envelope contains 1.0 version"),
		Envelope.JsonString.Contains(TEXT("\"version\":\"1.0\"")));

	const FPGXJsonValue EmptyJson;
	const FPGXValidationResult EmptyResult = Config->FromJson(EmptyJson);
	TestFalse(TEXT("FromJson rejects empty payload"), EmptyResult.bValid);

	const FPGXValidationResult OkResult = Config->FromJson(Envelope);
	TestTrue(TEXT("FromJson accepts non-empty envelope"), OkResult.bValid);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXInput_Stabilization_LocalPlayerMultiPlayerLifecycle,
	"PGX.Input.Stabilization.LocalPlayerMultiPlayerLifecycle",
	PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_Stabilization_LocalPlayerMultiPlayerLifecycle::RunTest(const FString& /*Parameters*/)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!TestNotNull(TEXT("InputSubsystem"), Input))
	{
		return false;
	}

	APlayerController* PC1 = nullptr;
	APlayerController* PC2 = nullptr;
	ULocalPlayer* LP1 = Fixture.CreateLocalPlayer(0, PC1);
	ULocalPlayer* LP2 = Fixture.CreateLocalPlayer(1, PC2);
	if (!TestNotNull(TEXT("LP1 created"), LP1) || !TestNotNull(TEXT("LP2 created"), LP2))
	{
		return false;
	}

	UEnhancedInputLocalPlayerSubsystem* EI1 = LP1->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	UEnhancedInputLocalPlayerSubsystem* EI2 = LP2->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (!TestNotNull(TEXT("EI1"), EI1) || !TestNotNull(TEXT("EI2"), EI2))
	{
		return false;
	}

	UInputMappingContext* GameplayIMC = PGXInputAutomation::MakeMappingContext(TEXT("IMC_Gameplay_Stab"));
	UInputMappingContext* MenuIMC = PGXInputAutomation::MakeMappingContext(TEXT("IMC_Menu_Stab"));

	UPGXInputContext* GameplayCtx = PGXInputAutomation::MakeContext(
		TEXT("Ctx_Gameplay_Stab"), TAG_PGX_Input_Context_Gameplay.GetTag(), 5, EPGXInputContextActivationMode::Additive);
	GameplayCtx->MappingContext = GameplayIMC;

	UPGXInputContext* MenuCtx = PGXInputAutomation::MakeContext(
		TEXT("Ctx_Menu_Stab"), TAG_PGX_Input_Context_Menu.GetTag(), 10, EPGXInputContextActivationMode::Exclusive);
	MenuCtx->MappingContext = MenuIMC;

	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("Cfg_Stab_MultiLP")));
	Input->InjectTestContext(GameplayCtx);
	Input->InjectTestContext(MenuCtx);

	// 1) Shared context applied to two players; deactivating on LP1 keeps LP2 and stack intact.
	const FPGXInputContextResult Apply1 = Input->ActivateContextForLocalPlayer(GameplayCtx->ContextTag, LP1);
	const FPGXInputContextResult Apply2 = Input->ActivateContextForLocalPlayer(GameplayCtx->ContextTag, LP2);
	TestTrue(TEXT("LP1 gameplay apply succeeds"), Apply1.bSuccess);
	TestTrue(TEXT("LP2 gameplay apply succeeds"), Apply2.bSuccess);
	TestTrue(TEXT("EI1 has GameplayIMC"), EI1->HasMappingContext(GameplayIMC));
	TestTrue(TEXT("EI2 has GameplayIMC"), EI2->HasMappingContext(GameplayIMC));

	const FPGXInputContextResult Deact1 = Input->DeactivateContextForLocalPlayer(GameplayCtx->ContextTag, LP1);
	TestTrue(TEXT("LP1 deactivate succeeds"), Deact1.bSuccess);
	TestFalse(TEXT("EI1 no longer has GameplayIMC"), EI1->HasMappingContext(GameplayIMC));
	TestTrue(TEXT("EI2 retains GameplayIMC"), EI2->HasMappingContext(GameplayIMC));
	TestTrue(TEXT("Stack retains Gameplay context while LP2 holds it"), Input->IsContextActive(GameplayCtx->ContextTag));

	// 2) DeactivateAllContextsForLocalPlayer prunes LP2 and updates stack when no other LP uses Gameplay.
	Input->DeactivateAllContextsForLocalPlayer(LP2);
	TestFalse(TEXT("EI2 GameplayIMC removed"), EI2->HasMappingContext(GameplayIMC));
	TestFalse(TEXT("Stack removes Gameplay after last LocalPlayer removed all"), Input->IsContextActive(GameplayCtx->ContextTag));

	// 3) Re-activating Exclusive context on LP2 must NOT strip Exclusive context from LP1, while pruning lower priority!
	Input->ActivateContextForLocalPlayer(GameplayCtx->ContextTag, LP1);
	TestTrue(TEXT("EI1 has GameplayIMC before Exclusive"), EI1->HasMappingContext(GameplayIMC));
	Input->ActivateContextForLocalPlayer(MenuCtx->ContextTag, LP1);
	TestFalse(TEXT("Exclusive Menu pruned Gameplay from stack"), Input->IsContextActive(GameplayCtx->ContextTag));
	TestFalse(TEXT("Exclusive Menu pruned GameplayIMC from EI1"), EI1->HasMappingContext(GameplayIMC));
	TestTrue(TEXT("EI1 has MenuIMC"), EI1->HasMappingContext(MenuIMC));

	Input->ActivateContextForLocalPlayer(MenuCtx->ContextTag, LP2);
	TestTrue(TEXT("EI1 keeps MenuIMC when LP2 also activates same Exclusive context"), EI1->HasMappingContext(MenuIMC));
	TestTrue(TEXT("EI2 receives MenuIMC"), EI2->HasMappingContext(MenuIMC));

	// 4) Re-activating already active context with PriorityOverride updates Enhanced Input priority.
	const FPGXInputContextResult OverrideResult = Input->ActivateContextForLocalPlayer(MenuCtx->ContextTag, LP1, 99);
	TestTrue(TEXT("PriorityOverride re-activate returns AlreadyActive"), OverrideResult.bSuccess && OverrideResult.Code == EPGXInputContextResultCode::AlreadyActive);
	int32 FoundPrio = 0;
	TestTrue(TEXT("EI1 still has MenuIMC"), EI1->HasMappingContext(MenuIMC, FoundPrio));
	TestEqual(TEXT("EI1 MenuIMC priority updated to 99"), FoundPrio, 99);

	Input->DeactivateAllContexts();
	TestFalse(TEXT("DeactivateAllContexts cleans EI1 MenuIMC"), EI1->HasMappingContext(MenuIMC));
	TestFalse(TEXT("DeactivateAllContexts cleans EI2 MenuIMC"), EI2->HasMappingContext(MenuIMC));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXInput_Stabilization_SharedMappingContextRefCounting,
	"PGX.Input.Stabilization.SharedMappingContextRefCounting",
	PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_Stabilization_SharedMappingContextRefCounting::RunTest(const FString& /*Parameters*/)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	if (!TestNotNull(TEXT("InputSubsystem"), Input))
	{
		return false;
	}

	APlayerController* PC = nullptr;
	ULocalPlayer* LP = Fixture.CreateLocalPlayer(0, PC);
	if (!TestNotNull(TEXT("LP created"), LP))
	{
		return false;
	}
	UEnhancedInputLocalPlayerSubsystem* EI = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (!TestNotNull(TEXT("EI subsystem"), EI))
	{
		return false;
	}

	UInputMappingContext* SharedIMC = PGXInputAutomation::MakeMappingContext(TEXT("IMC_Shared_Stab"));
	UPGXInputContext* CtxLow = PGXInputAutomation::MakeContext(TEXT("Ctx_LowShared"), TAG_PGX_Input_Context_Default.GetTag(), 5);
	CtxLow->MappingContext = SharedIMC;
	UPGXInputContext* CtxHigh = PGXInputAutomation::MakeContext(TEXT("Ctx_HighShared"), TAG_PGX_Input_Context_Gameplay.GetTag(), 15);
	CtxHigh->MappingContext = SharedIMC;

	Input->InjectTestInputConfig(PGXInputAutomation::MakeConfig(TEXT("Cfg_SharedIMC")));
	Input->InjectTestContext(CtxLow);
	Input->InjectTestContext(CtxHigh);

	Input->ActivateContextForLocalPlayer(CtxLow->ContextTag, LP);
	Input->ActivateContextForLocalPlayer(CtxHigh->ContextTag, LP);

	int32 FoundPrio = 0;
	TestTrue(TEXT("SharedIMC applied"), EI->HasMappingContext(SharedIMC, FoundPrio));
	TestEqual(TEXT("SharedIMC uses higher priority 15"), FoundPrio, 15);

	Input->DeactivateContextForLocalPlayer(CtxHigh->ContextTag, LP);
	TestTrue(TEXT("SharedIMC stays applied while CtxLow active"), EI->HasMappingContext(SharedIMC, FoundPrio));
	TestEqual(TEXT("SharedIMC priority drops to CtxLow 5"), FoundPrio, 5);

	Input->DeactivateContextForLocalPlayer(CtxLow->ContextTag, LP);
	TestFalse(TEXT("SharedIMC removed once final context deactivated"), EI->HasMappingContext(SharedIMC));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXInput_Stabilization_StaleLocalPlayerConfigPriorityAndTeardown,
	"PGX.Input.Stabilization.StaleLocalPlayerConfigPriorityAndTeardown",
	PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_Stabilization_StaleLocalPlayerConfigPriorityAndTeardown::RunTest(const FString& /*Parameters*/)
{
	// Verify PriorityOverride + bActivateOnStart from Settings config on Initialize()
	UPGXInputSettings* Settings = GetMutableDefault<UPGXInputSettings>();
	if (!TestNotNull(TEXT("Settings"), Settings))
	{
		return false;
	}

	struct FScopedSettingsGuard
	{
		UPGXInputSettings* Ptr = nullptr;
		TSoftObjectPtr<UPGXInputConfig> Saved;
		explicit FScopedSettingsGuard(UPGXInputSettings* InPtr)
			: Ptr(InPtr), Saved(InPtr ? InPtr->ActiveConfig : TSoftObjectPtr<UPGXInputConfig>()) {}
		~FScopedSettingsGuard() { if (Ptr) { Ptr->ActiveConfig = Saved; } }
	} SettingsGuard(Settings);

	UPGXInputConfig* StartupConfig = PGXInputAutomation::MakeConfig(TEXT("Cfg_Startup_Stab"));
	UPGXInputContext* DefaultCtx = PGXInputAutomation::MakeContext(
		TEXT("Ctx_Startup_Default"), TAG_PGX_Input_Context_Default.GetTag(), 5);
	DefaultCtx->bActivateOnStart = true;
	UInputMappingContext* DefaultIMC = PGXInputAutomation::MakeMappingContext(TEXT("IMC_Startup_Default"));
	DefaultCtx->MappingContext = DefaultIMC;

	FPGXInputContextEntry ConfigEntry;
	ConfigEntry.ContextTag = DefaultCtx->ContextTag;
	ConfigEntry.Context = DefaultCtx;
	ConfigEntry.PriorityOverride = 42;
	StartupConfig->DefaultContexts.Add(ConfigEntry);
	Settings->ActiveConfig = StartupConfig;

	UGameInstance* RawGI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("RawGI"), RawGI))
	{
		return false;
	}
	RawGI->AddToRoot();
	RawGI->InitializeStandalone(TEXT("PGXInputStabTeardownWorld"));

	UPGXInputSubsystem* Input = RawGI->GetSubsystem<UPGXInputSubsystem>();
	TestNotNull(TEXT("InputSubsystem created"), Input);
	if (Input)
	{
		TestTrue(TEXT("bActivateOnStart context automatically active"), Input->IsContextActive(DefaultCtx->ContextTag));
		const TArray<FPGXActiveInputContextEntry> Active = Input->GetActiveContexts();
		TestEqual(TEXT("Single startup context active"), Active.Num(), 1);
		if (Active.Num() == 1)
		{
			TestEqual(TEXT("Config PriorityOverride 42 honored"), Active[0].Priority, 42);
		}

		// Create LocalPlayer, verify OnLocalPlayerAdded applies active startup context, then test ClearTestContexts + garbage player.
		ULocalPlayer* LP = NewObject<ULocalPlayer>(GEngine, ULocalPlayer::StaticClass(), NAME_None, RF_Transient);
		const FPlatformUserId UserId = FPlatformUserId::CreateFromInternalId(0);
		LP->PlayerAdded(RawGI->GetGameViewportClient(), UserId);
		if (UWorld* World = RawGI->GetWorld())
		{
			APlayerController* PC = World->SpawnActor<APlayerController>();
			if (PC)
			{
				PC->PlayerInput = NewObject<UEnhancedPlayerInput>(PC, UEnhancedPlayerInput::StaticClass(), NAME_None, RF_Transient);
				PC->SetPlayer(LP);
				if (UEnhancedInputLocalPlayerSubsystem* InitEI = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
				{
					if (!InitEI->GetPlayerInput())
					{
						InitEI->PlayerControllerChanged(PC);
					}
				}
			}
		}
		RawGI->AddLocalPlayer(LP, UserId);

		UEnhancedInputLocalPlayerSubsystem* EI = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
		if (EI)
		{
			TestTrue(TEXT("Late-joined LocalPlayer received startup context IMC"), EI->HasMappingContext(DefaultIMC));
		}

		Input->ClearTestContexts();
		if (EI)
		{
			TestFalse(TEXT("ClearTestContexts cleaned Enhanced Input mapping"), EI->HasMappingContext(DefaultIMC));
		}

		// Re-apply and mark LocalPlayer as garbage without crash during Deinitialize/Deactivate.
		Input->ActivateContextForLocalPlayer(DefaultCtx->ContextTag, LP);
		LP->MarkAsGarbage();
		const FPGXInputContextResult DeadLPRes = Input->ActivateContextForLocalPlayer(DefaultCtx->ContextTag, LP);
		TestFalse(TEXT("Garbage LocalPlayer rejected cleanly"), DeadLPRes.bSuccess);
		TestEqual(TEXT("Garbage LocalPlayer returns LocalPlayerNotReady"), DeadLPRes.Code, EPGXInputContextResultCode::LocalPlayerNotReady);
	}

	const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(RawGI);
	RawGI->Shutdown();
	if (Input)
	{
		const FPGXInputContextResult PostDeinit = Input->ActivateContext(DefaultCtx->ContextTag);
		TestFalse(TEXT("Post-Deinitialize ActivateContext safely rejected"), PostDeinit.bSuccess);
		TestEqual(TEXT("Post-Deinitialize stack stays empty"), Input->GetActiveContextCount(), 0);
	}
	if (RawGI->IsRooted())
	{
		RawGI->RemoveFromRoot();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXInput_Stabilization_DeviceManagerOverrideAndPolicy,
	"PGX.Input.Stabilization.DeviceManagerOverrideAndPolicy",
	PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_Stabilization_DeviceManagerOverrideAndPolicy::RunTest(const FString& /*Parameters*/)
{
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	UPGXInputDeviceManager* DM = Fixture.GetDeviceManager();
	if (!TestNotNull(TEXT("InputSubsystem"), Input) || !TestNotNull(TEXT("DeviceManager"), DM))
	{
		return false;
	}

	UPGXInputTestDeviceDelegateReceiver* Receiver = NewObject<UPGXInputTestDeviceDelegateReceiver>(
		GetTransientPackage(), UPGXInputTestDeviceDelegateReceiver::StaticClass(), NAME_None, RF_Transient);
	DM->OnDeviceChanged.AddDynamic(Receiver, &UPGXInputTestDeviceDelegateReceiver::HandleDeviceChanged);

	TestTrue(TEXT("Initial device is KeyboardMouse"), DM->IsUsingKeyboardMouse());
	DM->ForceDeviceType(EPGXInputDeviceType::Gamepad);
	TestEqual(TEXT("ForceDeviceType fires OnDeviceChanged once"), Receiver->CallCount, 1);
	TestEqual(TEXT("Changed new device is Gamepad"), Receiver->LastNew, EPGXInputDeviceType::Gamepad);

	// Observed change while overridden updates hidden observed state without altering effective device or firing delegate.
	DM->SetActiveDeviceType(EPGXInputDeviceType::Touch);
	TestTrue(TEXT("Override still active as Gamepad"), DM->IsUsingGamepad());
	TestEqual(TEXT("No spurious broadcast during override"), Receiver->CallCount, 1);

	// Clearing override immediately restores observed device (Touch) and notifies listeners!
	DM->ClearDeviceOverride();
	TestTrue(TEXT("Clearing override immediately returns to observed Touch"), DM->IsUsingTouch());
	TestEqual(TEXT("Clearing override broadcasts transition to Touch"), Receiver->CallCount, 2);
	TestEqual(TEXT("Previous was Gamepad"), Receiver->LastPrevious, EPGXInputDeviceType::Gamepad);
	TestEqual(TEXT("New is Touch"), Receiver->LastNew, EPGXInputDeviceType::Touch);

	// Policy enforcement from UPGXInputConfig
	UPGXInputConfig* PolicyCfg = PGXInputAutomation::MakeConfig(TEXT("Cfg_DevicePolicy"));
	PolicyCfg->bEnableGamepadSupport = false;
	PolicyCfg->bAutoSwitchInputDevice = true;
	PolicyCfg->bShowInputPrompts = false;
	PolicyCfg->DefaultDeadZone = 0.35f;
	Input->InjectTestInputConfig(PolicyCfg);

	TestFalse(TEXT("ShouldShowInputPrompts mirrors config"), DM->ShouldShowInputPrompts());
	DM->NotifyRawKeyInput(EKeys::Gamepad_FaceButton_Bottom);
	TestFalse(TEXT("Gamepad ignored when bEnableGamepadSupport=false"), DM->IsUsingGamepad());

	PolicyCfg->bEnableGamepadSupport = true;
	Input->InjectTestInputConfig(PolicyCfg);
	DM->NotifyRawKeyInput(EKeys::Gamepad_FaceButton_Bottom);
	TestTrue(TEXT("Gamepad key activates Gamepad when enabled"), DM->IsUsingGamepad());

	PolicyCfg->bAutoSwitchInputDevice = false;
	Input->InjectTestInputConfig(PolicyCfg);
	DM->NotifyRawKeyInput(EKeys::W);
	TestTrue(TEXT("Auto-switch disabled ignores KBM raw input"), DM->IsUsingGamepad());

	DM->OnDeviceChanged.RemoveDynamic(Receiver, &UPGXInputTestDeviceDelegateReceiver::HandleDeviceChanged);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXInput_Stabilization_BufferEdgesAndPerPlayer,
	"PGX.Input.Stabilization.BufferEdgesAndPerPlayer",
	PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_Stabilization_BufferEdgesAndPerPlayer::RunTest(const FString& /*Parameters*/)
{
	UPGXInputBuffer* Buffer = NewObject<UPGXInputBuffer>(GetTransientPackage(), UPGXInputBuffer::StaticClass(), NAME_None, RF_Transient);
	Buffer->Configure(2, 5.0);

	// Out-of-order timestamps: 10.5 then 10.1, then 10.6 -> 10.1 must be evicted, 10.5 kept!
	Buffer->RecordInput(TAG_PGX_Input_Action_Jump.GetTag(), FVector(1.0, 2.0, 3.0), 10.5);
	Buffer->RecordInput(TAG_PGX_Input_Action_Move.GetTag(), FVector(4.0, 5.0, 6.0), 10.1);
	Buffer->RecordInput(TAG_PGX_Input_Action_Look.GetTag(), FVector(7.0, 8.0, 9.0), 10.6);
	TestEqual(TEXT("Capacity 2 retained"), Buffer->Num(), 2);
	TestFalse(TEXT("Oldest out-of-order entry (10.1) evicted"), Buffer->ContainsRecentInput(TAG_PGX_Input_Action_Move.GetTag(), 10.6));
	TestTrue(TEXT("Newer entry (10.5) retained"), Buffer->ContainsRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 10.6));

	// Reject future timestamp lookup (entry at 10.5 is NOT valid at CurrentTime 10.2)
	TestFalse(TEXT("Future entry rejected at earlier CurrentTime"), Buffer->ContainsRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 10.2));

	// Reject NaN / Inf inputs cleanly
	const double NaNVal = std::numeric_limits<double>::quiet_NaN();
	const double InfVal = std::numeric_limits<double>::infinity();
	Buffer->RecordInput(TAG_PGX_Input_Action_Move.GetTag(), FVector(1.0, 0.0, 0.0), NaNVal);
	Buffer->RecordInput(TAG_PGX_Input_Action_Move.GetTag(), FVector(NaNVal, 0.0, 0.0), 10.7);
	Buffer->RecordInput(TAG_PGX_Input_Action_Move.GetTag(), FVector(1.0, 0.0, 0.0), InfVal);
	TestFalse(TEXT("Non-finite timestamp/vector rejected"), Buffer->ContainsRecentInput(TAG_PGX_Input_Action_Move.GetTag(), 10.7));

	// ConsumeRecentInputWithValue retrieves payload
	FVector ConsumedPayload = FVector::ZeroVector;
	TestTrue(TEXT("ConsumeRecentInputWithValue succeeds"), Buffer->ConsumeRecentInputWithValue(TAG_PGX_Input_Action_Jump.GetTag(), ConsumedPayload, 10.8));
	TestTrue(TEXT("Consumed payload matches recorded value"), ConsumedPayload.Equals(FVector(1.0, 2.0, 3.0)));
	TestFalse(TEXT("Consumed entry no longer present"), Buffer->ContainsRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 10.8));

	// Per-LocalPlayer buffer isolation
	PGXInputAutomation::FScopedInputSubsystemFixture Fixture(*this);
	UPGXInputSubsystem* Input = Fixture.Get();
	APlayerController* PC1 = nullptr;
	APlayerController* PC2 = nullptr;
	ULocalPlayer* LP1 = Fixture.CreateLocalPlayer(0, PC1);
	ULocalPlayer* LP2 = Fixture.CreateLocalPlayer(1, PC2);
	TestNull(TEXT("Null LocalPlayer returns null buffer"), Input->GetInputBufferForLocalPlayer(nullptr));

	UPGXInputBuffer* Buf1 = Input->GetInputBufferForLocalPlayer(LP1);
	UPGXInputBuffer* Buf2 = Input->GetInputBufferForLocalPlayer(LP2);
	TestNotNull(TEXT("LP1 buffer created"), Buf1);
	TestNotNull(TEXT("LP2 buffer created"), Buf2);
	TestTrue(TEXT("Per-player buffers are distinct instances"), Buf1 != Buf2);
	if (Buf1 && Buf2)
	{
		Buf1->RecordInput(TAG_PGX_Input_Action_Jump.GetTag(), FVector::UnitX(), 1.0);
		TestTrue(TEXT("LP1 sees jump"), Buf1->ContainsRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 1.05));
		TestFalse(TEXT("LP2 isolated from LP1 buffer"), Buf2->ContainsRecentInput(TAG_PGX_Input_Action_Jump.GetTag(), 1.05));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXInput_Stabilization_ConfigObservableAndOverride,
	"PGX.Input.Stabilization.ConfigObservableAndOverride",
	PGX_INPUT_AUTOMATION_FLAGS)
bool FPGXInput_Stabilization_ConfigObservableAndOverride::RunTest(const FString& /*Parameters*/)
{
	UPGXInputConfig* SrcCfg = PGXInputAutomation::MakeConfig(TEXT("ObsSrcCfg"), 32, 0.4f);
	SrcCfg->DefaultDeadZone = 0.25f;
	SrcCfg->bEnableGamepadSupport = false;
	SrcCfg->bAutoSwitchInputDevice = false;
	SrcCfg->bShowInputPrompts = false;
	FPGXInputContextEntry CfgEntry;
	CfgEntry.ContextTag = TAG_PGX_Input_Context_Gameplay.GetTag();
	CfgEntry.PriorityOverride = 77;
	SrcCfg->DefaultContexts.Add(CfgEntry);

	const FPGXJsonValue JsonCfg = SrcCfg->ToJson();
	UPGXInputConfig* DstCfg = NewObject<UPGXInputConfig>(GetTransientPackage(), UPGXInputConfig::StaticClass(), NAME_None, RF_Transient);
	const FPGXValidationResult CfgRoundTrip = DstCfg->FromJson(JsonCfg);
	TestTrue(TEXT("UPGXInputConfig ToJson->FromJson round-trip valid"), CfgRoundTrip.bValid);
	TestEqual(TEXT("Round-tripped InputBufferCapacity"), DstCfg->InputBufferCapacity, 32);
	TestTrue(TEXT("Round-tripped DefaultDeadZone"), FMath::IsNearlyEqual(DstCfg->DefaultDeadZone, 0.25f));
	TestFalse(TEXT("Round-tripped bEnableGamepadSupport"), DstCfg->bEnableGamepadSupport);
	TestEqual(TEXT("Round-tripped DefaultContexts count"), DstCfg->DefaultContexts.Num(), 1);
	if (DstCfg->DefaultContexts.Num() == 1)
	{
		TestEqual(TEXT("Round-tripped PriorityOverride"), DstCfg->DefaultContexts[0].PriorityOverride, 77);
	}

	// Reject out-of-range DeadZone without corrupting DstCfg
	FPGXJsonValue BadRangeJson;
	BadRangeJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXInputConfig\",\"version\":\"1.0\"},\"data\":{\"DefaultDeadZone\":2.5}}");
	const FPGXValidationResult BadRangeRes = DstCfg->FromJson(BadRangeJson);
	TestFalse(TEXT("Out-of-range DefaultDeadZone rejected"), BadRangeRes.bValid);
	TestTrue(TEXT("Failed FromJson leaves DstCfg unchanged"), FMath::IsNearlyEqual(DstCfg->DefaultDeadZone, 0.25f));

	// Reject wrong schema type
	FPGXJsonValue WrongTypeJson;
	WrongTypeJson.JsonString = TEXT("{\"schema\":{\"type\":\"WrongType\",\"version\":\"1.0\"},\"data\":{}}");
	TestFalse(TEXT("Mismatched schema.type rejected"), DstCfg->FromJson(WrongTypeJson).bValid);

	// UPGXInputContext IPGXObservable round-trip & enum validation
	UPGXInputContext* SrcCtx = PGXInputAutomation::MakeContext(
		TEXT("ObsSrcCtx"), TAG_PGX_Input_Context_Menu.GetTag(), 12, EPGXInputContextActivationMode::Exclusive);
	SrcCtx->bActivateOnStart = true;
	const FPGXJsonValue CtxJson = SrcCtx->ToJson();
	UPGXInputContext* DstCtx = NewObject<UPGXInputContext>(GetTransientPackage(), UPGXInputContext::StaticClass(), NAME_None, RF_Transient);
	TestTrue(TEXT("UPGXInputContext round-trip valid"), DstCtx->FromJson(CtxJson).bValid);
	TestEqual(TEXT("Context Priority preserved"), DstCtx->Priority, 12);
	TestEqual(TEXT("Context ActivationMode preserved"), DstCtx->ActivationMode, EPGXInputContextActivationMode::Exclusive);
	TestTrue(TEXT("Context bActivateOnStart preserved"), DstCtx->bActivateOnStart);

	FPGXJsonValue BadCtxEnum;
	BadCtxEnum.JsonString = TEXT("{\"schema\":{\"type\":\"PGXInputContext\",\"version\":\"1.0\"},\"data\":{\"ActivationMode\":\"BogusMode\"}}");
	TestFalse(TEXT("Invalid ActivationMode string rejected"), DstCtx->FromJson(BadCtxEnum).bValid);

	// Blueprint library DeadZone + ShouldCreateSubsystem override check
	struct FScopedOverrideAllow
	{
		FScopedOverrideAllow() { UPGXInputTestOverrideSubsystem::bAllowTestOverrideCreation = true; }
		~FScopedOverrideAllow() { UPGXInputTestOverrideSubsystem::bAllowTestOverrideCreation = false; }
	} OverrideAllow;

	UGameInstance* OverrideGI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
	OverrideGI->AddToRoot();
	OverrideGI->InitializeStandalone(TEXT("PGXInputOverrideTestWorld"));

	UPGXInputSubsystem* Resolved = FPGXSubsystemResolver::GetGISubsystem<UPGXInputSubsystem>(OverrideGI);
	const TArray<UPGXInputSubsystem*> AllInputSubs = OverrideGI->GetSubsystemArrayCopy<UPGXInputSubsystem>();
	TestNotNull(TEXT("FPGXSubsystemResolver resolves override subclass"), Resolved);
	TestEqual(TEXT("Base UPGXInputSubsystem yielded cleanly to override (single subsystem instance)"), AllInputSubs.Num(), 1);
	TestTrue(TEXT("No duplicate base UPGXInputSubsystem instantiated"),
		AllInputSubs.Num() == 1 && AllInputSubs[0]->GetClass() == UPGXInputTestOverrideSubsystem::StaticClass());
	if (Resolved)
	{
		TestTrue(TEXT("Override is instance of test subclass"), Resolved->IsA<UPGXInputTestOverrideSubsystem>());
		UPGXInputConfig* DzCfg = PGXInputAutomation::MakeConfig(TEXT("Cfg_DZ"));
		DzCfg->DefaultDeadZone = 0.2f;
		Resolved->SetInputConfig(DzCfg);
		TestTrue(TEXT("DeadZone zeros interior value"), FMath::IsNearlyZero(UPGXInputBlueprintLibrary::ApplyDefaultDeadZone(OverrideGI, 0.1f)));
		TestTrue(TEXT("DeadZone rescales 0.6 -> 0.5"), FMath::IsNearlyEqual(UPGXInputBlueprintLibrary::ApplyDefaultDeadZone(OverrideGI, 0.6f), 0.5f, 1e-4f));
	}

	const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(OverrideGI);
	OverrideGI->Shutdown();
	if (OverrideGI->IsRooted())
	{
		OverrideGI->RemoveFromRoot();
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

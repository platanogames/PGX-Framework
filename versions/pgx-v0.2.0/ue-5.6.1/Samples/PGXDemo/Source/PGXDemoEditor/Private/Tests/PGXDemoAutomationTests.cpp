// SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Interfaces/IPluginManager.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "PGXDemoGameMode.h"
#include "PGXDemoPlayerController.h"
#include "PGXDemoTags.h"
#include "PGXInputSubsystem.h"
#include "PGXInputBuffer.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveConfig.h"
#include "PGXSaveGame.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDemoAssetsTest, "PGX.Demo.Assets.AssetRegistry", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPGXDemoAssetsTest::RunTest(const FString&)
{
    static const TCHAR* Paths[] = {
        TEXT("/Game/Maps/PGXDemo.PGXDemo"),
        TEXT("/Game/PGXDemo/Config/DA_PGXDemoMessage.DA_PGXDemoMessage"),
        TEXT("/Game/PGXDemo/Config/DA_PGXDemoGameFlow.DA_PGXDemoGameFlow"),
        TEXT("/Game/PGXDemo/Config/DA_PGXDemoGlobalRules.DA_PGXDemoGlobalRules"),
        TEXT("/Game/PGXDemo/Config/DT_PGXDemoFlowRules.DT_PGXDemoFlowRules"),
        TEXT("/Game/PGXDemo/Config/DA_PGXDemoSave.DA_PGXDemoSave"),
        TEXT("/Game/PGXDemo/Config/DT_PGXDemoSaveContexts.DT_PGXDemoSaveContexts")
    };
    TSet<FName> DemoPackages;
    for (const TCHAR* Path : Paths)
    {
        DemoPackages.Add(FName(*FPackageName::ObjectPathToPackageName(FString(Path))));
    }
    FAssetRegistryModule& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
    for (const TCHAR* Path : Paths)
    {
        const FAssetData Asset = Registry.Get().GetAssetByObjectPath(FSoftObjectPath(Path));
        TestTrue(FString::Printf(TEXT("AssetRegistry contains %s"), Path), Asset.IsValid());
        TestFalse(FString::Printf(TEXT("%s is not a redirector"), Path), Asset.AssetClassPath.GetAssetName() == TEXT("ObjectRedirector"));
        TArray<FName> Dependencies;
        Registry.Get().GetDependencies(FName(*FPackageName::ObjectPathToPackageName(FString(Path))), Dependencies);
        for (const FName Dependency : Dependencies)
        {
            const FString Package = Dependency.ToString();
            if (Package.StartsWith(TEXT("/Game/")))
            {
                TestTrue(FString::Printf(TEXT("%s only references generated /Game packages: %s"), Path, *Package), DemoPackages.Contains(Dependency));
            }
            TestFalse(FString::Printf(TEXT("%s excludes Marketplace/Megascans dependencies: %s"), Path, *Package), Package.Contains(TEXT("Marketplace")) || Package.Contains(TEXT("Megascans")));
        }
    }
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDemoConstellationTest, "PGX.Demo.Constellation.AllPluginsEnabled", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPGXDemoConstellationTest::RunTest(const FString&)
{
    static const TCHAR* Names[] = { TEXT("PGXCore"),TEXT("PGXGameFlow"),TEXT("PGXSave"),TEXT("PGXPSO"),TEXT("PGXLoading"),TEXT("PGXMGOS"),TEXT("PGXAudio"),TEXT("PGXDocs"),TEXT("PGXVersionControl"),TEXT("PGXTutorials"),TEXT("PGXScaffold"),TEXT("PGXEditorTools"),TEXT("PGXSimHarness"),TEXT("PGXCamera"),TEXT("PGXUI"),TEXT("PGXInput"),TEXT("PGXInteraction"),TEXT("PGXInventory"),TEXT("PGXAbility"),TEXT("PGXSpawn"),TEXT("PGXAI"),TEXT("PGXColony"),TEXT("PGXCrafting"),TEXT("PGXEnvironment"),TEXT("PGXTrade"),TEXT("PGXVehicles") };
    for (const TCHAR* Name : Names)
    {
        const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(Name);
        TestTrue(FString::Printf(TEXT("%s is available"), Name), Plugin.IsValid());
        TestTrue(FString::Printf(TEXT("%s is enabled"), Name), Plugin.IsValid() && Plugin->IsEnabled());
    }
    return !HasAnyErrors();
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPGXDemoPIEVerifyCommand, FAutomationTestBase*, Test, double, Deadline);
bool FPGXDemoPIEVerifyCommand::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World)
    {
        if (FPlatformTime::Seconds() < Deadline) return false;
        Test->AddError(TEXT("PIE world unavailable after 30 seconds"));
        return true;
    }
    APGXDemoPlayerController* PC = Cast<APGXDemoPlayerController>(World->GetFirstPlayerController());
    APGXDemoGameMode* Mode = World->GetAuthGameMode<APGXDemoGameMode>();
    if (!PC || !Mode) { Test->AddError(TEXT("PGXDemo controller or game mode unavailable")); return true; }
    const FString Slot = Mode->GetAutomationSaveSlot();
    const FString Prefix = TEXT("PGXDemoTest_");
    FGuid IsolatedId;
    if (!Slot.StartsWith(Prefix) || !FGuid::ParseExact(Slot.Mid(Prefix.Len()), EGuidFormats::Digits, IsolatedId) || !IsolatedId.IsValid())
    {
        Test->AddError(TEXT("Refusing to interact with or remove a non-test save slot"));
        return true;
    }
    const bool bWriter = FParse::Param(FCommandLine::Get(), TEXT("PGXDemoProofWrite"));
    const bool bReader = FParse::Param(FCommandLine::Get(), TEXT("PGXDemoProofRead"));
    if (bWriter || bReader)
    {
        FString Requested;
        FGuid RequestedId;
        if (bWriter == bReader || !FParse::Value(FCommandLine::Get(), TEXT("PGXDemoProofId="), Requested)
            || !FGuid::ParseExact(Requested, EGuidFormats::Digits, RequestedId) || RequestedId != IsolatedId)
        {
            Test->AddError(TEXT("Two-launch proof needs one phase and a matching test GUID"));
            return true;
        }
    }
    const int32 Before = Mode->GetInteractionCount();
    if (!Test->TestEqual(TEXT("value observed before input on this launch"), Before, bReader ? 1 : 0)) { return true; }
    PC->TriggerInteractionForAutomation();
    Test->TestEqual(TEXT("interaction count increments"), Mode->GetInteractionCount(), Before + 1);
    Test->TestEqual(TEXT("flow reaches Interacted"), Mode->GetCurrentFlowState(), PGXDemoTags::FlowInteracted());
    UGameInstance* GI = World->GetGameInstance();
    UPGXInputSubsystem* Input = GI ? GI->GetSubsystem<UPGXInputSubsystem>() : nullptr;
    Test->TestNotNull(TEXT("Input subsystem"), Input);
    Test->TestTrue(TEXT("InputBuffer was consumed"), Input && Input->GetInputBuffer() && Input->GetInputBuffer()->Num() == 0);
    UPGXSaveSubsystem* Save = GI ? GI->GetSubsystem<UPGXSaveSubsystem>() : nullptr;
    Test->TestNotNull(TEXT("Save subsystem"), Save);
    if (Save)
    {
        Test->TestTrue(TEXT("automation uses isolated save config"), Mode->IsUsingIsolatedAutomationSaveConfig());
        const UPGXSaveConfig* ActiveCfg = Save->GetContextConfig(PGXDemoTags::SaveContext());
        Test->TestTrue(TEXT("automation save directory is isolated from player saves"),
            ActiveCfg && ActiveCfg->BaseDirectory.EndsWith(TEXT("/Automation")));
        Test->TestEqual(TEXT("LoadContext round trip"), Save->LoadContext(PGXDemoTags::SaveContext(), Slot), EPGXSaveResult::Success);
        const UPGXSaveGame* Data = Save->GetSaveGame(PGXDemoTags::SaveDomainProgress());
        Test->TestTrue(TEXT("persisted count round trips"), Data && Data->ReadInt(TEXT("InteractionCount"), -1) == Before + 1);
        Test->AddInfo(FString::Printf(TEXT("PGX_DEMO_PROOF before=%d after=%d slot=%s"), Before, Mode->GetInteractionCount(), *Slot));
        if (!bWriter)
        {
            Test->TestEqual(TEXT("remove only the test-owned slot"), Save->DeleteSlot(PGXDemoTags::SaveContext(), Slot), EPGXSaveResult::Success);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDemoPIETest, "PGX.Demo.Runtime.PIE.InteractionRoundTrip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPGXDemoPIETest::RunTest(const FString&)
{
    FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Maps/PGXDemo"));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FPGXDemoPIEVerifyCommand(this, FPlatformTime::Seconds() + 30.0));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPGXDemoPIERollbackVerifyCommand, FAutomationTestBase*, Test, double, Deadline);
bool FPGXDemoPIERollbackVerifyCommand::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World)
    {
        if (FPlatformTime::Seconds() < Deadline) return false;
        Test->AddError(TEXT("PIE world unavailable after 30 seconds"));
        return true;
    }
    APGXDemoPlayerController* PC = Cast<APGXDemoPlayerController>(World->GetFirstPlayerController());
    APGXDemoGameMode* Mode = World->GetAuthGameMode<APGXDemoGameMode>();
    UGameInstance* GI = World->GetGameInstance();
    UPGXSaveSubsystem* Save = GI ? GI->GetSubsystem<UPGXSaveSubsystem>() : nullptr;
    if (!PC || !Mode || !Save) { Test->AddError(TEXT("PGXDemo controller, game mode or save subsystem unavailable")); return true; }
    if (!Test->TestTrue(TEXT("rollback test runs under isolated automation save config"), Mode->IsUsingIsolatedAutomationSaveConfig()))
    {
        return true;
    }

    const UPGXSaveConfig* CurrentCfg = Save->GetContextConfig(PGXDemoTags::SaveContext());
    if (!Test->TestTrue(TEXT("isolated save config uses /Automation base directory"),
        CurrentCfg && CurrentCfg->BaseDirectory.EndsWith(TEXT("/Automation"))))
    {
        return true;
    }

    // Seed a sibling blocker slot under the isolated /Automation directory first (MaxSaveSlots=0),
    // then enforce MaxSaveSlots=1 on a transient config copy so SaveContext returns SlotFull
    // without touching player saves or leaving extra folders behind.
    const FString RunGuid = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString BlockerSlot = TEXT("PGXDemoTest_Blocker_") + RunGuid;
    UPGXSaveGame* SaveObj = Save->GetSaveGame(PGXDemoTags::SaveDomainProgress());
    if (!Test->TestNotNull(TEXT("progress save domain available"), SaveObj)) { return true; }
    SaveObj->WriteInt(TEXT("InteractionCount"), 99);
    if (!Test->TestEqual(TEXT("seed blocker slot in isolated automation directory"),
        Save->SaveContext(PGXDemoTags::SaveContext(), BlockerSlot), EPGXSaveResult::Success))
    {
        return true;
    }

    UPGXSaveConfig* RestrictedCfg = DuplicateObject<UPGXSaveConfig>(CurrentCfg, Save);
    if (!Test->TestNotNull(TEXT("duplicate save config for rollback probe"), RestrictedCfg))
    {
        Save->DeleteSlot(PGXDemoTags::SaveContext(), BlockerSlot);
        return true;
    }
    RestrictedCfg->SetFlags(RF_Transient);
    RestrictedCfg->MaxSaveSlots = 1;
    Save->InjectTestConfig(RestrictedCfg);

    const FGameplayTag FlowBefore = Mode->GetCurrentFlowState();
    const int32 CountBefore = Mode->GetInteractionCount();
    PC->TriggerInteractionForAutomation();
    Test->TestEqual(TEXT("failed save does not advance interaction count"), Mode->GetInteractionCount(), CountBefore);
    Test->TestEqual(TEXT("failed save reverts GameFlow state"), Mode->GetCurrentFlowState(), FlowBefore);
    Test->TestTrue(TEXT("failed save reports failure status"), Mode->GetLastOperationText().Contains(TEXT("FAIL")));

    Test->TestEqual(TEXT("cleanup rollback blocker slot"),
        Save->DeleteSlot(PGXDemoTags::SaveContext(), BlockerSlot), EPGXSaveResult::Success);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXDemoFailedSaveRollbackTest, "PGX.Demo.Runtime.PIE.FailedSaveRevertsFlowAndCount", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPGXDemoFailedSaveRollbackTest::RunTest(const FString&)
{
    FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Maps/PGXDemo"));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FPGXDemoPIERollbackVerifyCommand(this, FPlatformTime::Seconds() + 30.0));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif

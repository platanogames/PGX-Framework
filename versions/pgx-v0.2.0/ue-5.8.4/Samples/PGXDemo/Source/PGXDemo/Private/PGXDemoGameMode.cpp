// SPDX-License-Identifier: Apache-2.0
#include "PGXDemoGameMode.h"
#include "PGXDemoHUD.h"
#include "PGXDemoPlayerController.h"
#include "PGXDemoTags.h"
#include "Messages/PGXMessageSubsystem.h"
#include "PGXGameFlowSubsystem.h"
#include "PGXSaveSubsystem.h"
#include "PGXSaveGame.h"
#include "GameFramework/DefaultPawn.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "CoreGlobals.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "PGXSaveConfig.h"
#endif
APGXDemoGameMode::APGXDemoGameMode()
{
    PlayerControllerClass = APGXDemoPlayerController::StaticClass();
    HUDClass = APGXDemoHUD::StaticClass();
    DefaultPawnClass = ADefaultPawn::StaticClass();
}
void APGXDemoGameMode::BeginPlay()
{
    Super::BeginPlay();
    UGameInstance* GI = GetGameInstance();
    MessageSubsystem = UPGXMessageSubsystem::Get(this);
    FlowSubsystem = GI ? GI->GetSubsystem<UPGXGameFlowSubsystem>() : nullptr;
    SaveSubsystem = GI ? GI->GetSubsystem<UPGXSaveSubsystem>() : nullptr;
    if (!MessageSubsystem || !FlowSubsystem || !SaveSubsystem)
    {
        LastOperationText = TEXT("FAIL: required PGX subsystem unavailable");
        UE_LOG(LogTemp, Error, TEXT("PGXDemo: %s"), *LastOperationText);
        return;
    }
#if WITH_DEV_AUTOMATION_TESTS
    // A real player slot must never be written, blocked by MaxSaveSlots, or removed by a PIE test.
    if (GIsAutomationTesting && GetWorld() && GetWorld()->WorldType == EWorldType::PIE)
    {
        FGuid Id;
        FString ProofId;
        if (!FParse::Value(FCommandLine::Get(), TEXT("PGXDemoProofId="), ProofId)
            || !FGuid::ParseExact(ProofId, EGuidFormats::Digits, Id) || !Id.IsValid())
        {
            Id = FGuid::NewGuid();
        }
        SaveSlotName = TEXT("PGXDemoTest_") + Id.ToString(EGuidFormats::Digits);

        if (const UPGXSaveConfig* BaseConfig = SaveSubsystem->GetContextConfig(PGXDemoTags::SaveContext()))
        {
            UPGXSaveConfig* TestConfig = DuplicateObject<UPGXSaveConfig>(BaseConfig, SaveSubsystem);
            if (TestConfig)
            {
                TestConfig->SetFlags(RF_Transient);
                TestConfig->BaseDirectory = BaseConfig->BaseDirectory + TEXT("/Automation");
                TestConfig->MaxSaveSlots = 0;
                SaveSubsystem->InjectTestConfig(TestConfig);
                bUsingIsolatedAutomationSaveConfig = true;
            }
        }
    }
#endif
    if (SaveSubsystem->DoesSlotExist(PGXDemoTags::SaveContext(), SaveSlotName))
    {
        const EPGXSaveResult Result = SaveSubsystem->LoadContext(PGXDemoTags::SaveContext(), SaveSlotName);
        const UPGXSaveGame* Data = Result == EPGXSaveResult::Success
            ? SaveSubsystem->GetSaveGame(PGXDemoTags::SaveDomainProgress()) : nullptr;
        if (!Data)
        {
            LastOperationText = TEXT("FAIL: existing save could not be loaded; it was not overwritten");
            UE_LOG(LogTemp, Warning, TEXT("PGXDemo: %s"), *LastOperationText);
            return;
        }
        InteractionCount = Data->ReadInt(TEXT("InteractionCount"), 0);
    }
    ListenerHandle = MessageSubsystem->RegisterListener<FPGXDemoInteractionMessage>(
        PGXDemoTags::EventInteracted(), this, &APGXDemoGameMode::HandleInteractionMessage);
    LastOperationText = TEXT("Ready: press E to exercise PGX");
}
void APGXDemoGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ListenerHandle.Unregister();
#if WITH_DEV_AUTOMATION_TESTS
    if (bUsingIsolatedAutomationSaveConfig && SaveSubsystem)
    {
        SaveSubsystem->ClearTestConfigs();
        bUsingIsolatedAutomationSaveConfig = false;
    }
#endif
    Super::EndPlay(EndPlayReason);
}
void APGXDemoGameMode::HandleInteractionMessage(FGameplayTag, const FPGXDemoInteractionMessage&)
{
    if (!FlowSubsystem || !SaveSubsystem) { LastOperationText = TEXT("FAIL: subsystem lost"); return; }
    if (InteractionCount == MAX_int32) { LastOperationText = TEXT("FAIL: counter limit reached"); return; }
    UPGXSaveGame* Save = SaveSubsystem->GetSaveGame(PGXDemoTags::SaveDomainProgress());
    if (!Save) { LastOperationText = TEXT("FAIL: Save domain unavailable"); return; }
    const int32 NextCount = InteractionCount + 1;
    const FGameplayTag Current = FlowSubsystem->GetCurrentFlowTag(EPGXFlowChannel::Global);
    const FGameplayTag Destination = Current == PGXDemoTags::FlowReady()
        ? PGXDemoTags::FlowInteracted() : PGXDemoTags::FlowReady();
    const FPGXFlowResult FlowResult = FlowSubsystem->SetStateByTag(EPGXFlowChannel::Global, Destination, this);
    if (!FlowResult.bSuccess) { LastOperationText = TEXT("FAIL: GameFlow transition rejected"); return; }
    Save->WriteInt(TEXT("InteractionCount"), NextCount);
    const EPGXSaveResult SaveResult = SaveSubsystem->SaveContext(PGXDemoTags::SaveContext(), SaveSlotName);
    if (SaveResult == EPGXSaveResult::Success)
    {
        InteractionCount = NextCount;
    }
    else
    {
        Save->WriteInt(TEXT("InteractionCount"), InteractionCount);
        if (Current.IsValid() && FlowSubsystem->GetCurrentFlowTag(EPGXFlowChannel::Global) != Current)
        {
            FlowSubsystem->SetStateByTag(EPGXFlowChannel::Global, Current, this);
        }
    }
    LastOperationText = SaveResult == EPGXSaveResult::Success
        ? FString::Printf(TEXT("PASS: interaction %d persisted"), InteractionCount)
        : TEXT("FAIL: SaveContext rejected");
    if (GEngine) { GEngine->AddOnScreenDebugMessage(-1, 2.0f, SaveResult == EPGXSaveResult::Success ? FColor::Green : FColor::Red, LastOperationText); }
}
FGameplayTag APGXDemoGameMode::GetCurrentFlowState() const
{
    return FlowSubsystem ? FlowSubsystem->GetCurrentFlowTag(EPGXFlowChannel::Global) : FGameplayTag();
}

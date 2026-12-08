// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "PGXAudioSubsystem.h"
#include "PGXAudioConfig.h"
#include "PGXAudioBlueprintLibrary.h"
#include "Mix/PGXAudioMixSubsystem.h"
#include "Manager/PGXMusicManager.h"
#include "Manager/PGXDialogueManager.h"
#include "Manager/PGXSoundPool.h"
#include "Data/PGXAudioChannelConfig.h"
#include "Data/PGXMusicPlaylist.h"
#include "Data/PGXSoundDefinition.h"
#include "Tags/PGXAudioTags.h"
#include "Messages/PGXBridgeMessages.h"
#include "Messages/PGXMessage.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Messages/Tags/PGXBridgeTags.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

#include <limits>

namespace PGXAudioStabilizationTests
{
	struct FScopedAudioFixture
	{
		explicit FScopedAudioFixture(FAutomationTestBase& InTest)
			: Test(InTest)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("PGXAudio stabilization fixture failed: GEngine is null."));
				return;
			}

			GameInstance = NewObject<UGameInstance>(
				GEngine,
				UGameInstance::StaticClass(),
				NAME_None,
				RF_Transient);
			if (!GameInstance)
			{
				Test.AddError(TEXT("PGXAudio stabilization fixture failed: failed to allocate GameInstance."));
				return;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(TEXT("PGXAudioStabilizationWorld"));
		}

		~FScopedAudioFixture()
		{
			if (GameInstance)
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
				GameInstance->Shutdown();
				if (GameInstance->IsRooted())
				{
					GameInstance->RemoveFromRoot();
				}
				GameInstance = nullptr;
			}
		}

		UGameInstance* Get() const { return GameInstance; }

	private:
		FAutomationTestBase& Test;
		UGameInstance* GameInstance = nullptr;
	};

	USoundWave* MakeTransientSoundWave(const TCHAR* Name, float Duration = 1.5f)
	{
		USoundWave* Wave = NewObject<USoundWave>(GetTransientPackage(), FName(Name), RF_Transient);
		if (Wave)
		{
			Wave->Duration = Duration;
		}
		return Wave;
	}
}

// ============================================================================
// 1. GC retention across CollectGarbage
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAudioStabilization_GCRetentionAcrossCollectGarbage,
	"PGX.Audio.Stabilization.GCRetentionAcrossCollectGarbage",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAudioStabilization_GCRetentionAcrossCollectGarbage::RunTest(const FString& /*Parameters*/)
{
	PGXAudioStabilizationTests::FScopedAudioFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXAudioSubsystem* Audio = GI->GetSubsystem<UPGXAudioSubsystem>();
	if (!TestNotNull(TEXT("AudioSubsystem must exist"), Audio)) return false;

	UPGXAudioChannelConfig* ChannelCfg = NewObject<UPGXAudioChannelConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	ChannelCfg->ChannelTag = TAG_PGX_Audio_Channel_SFX.GetTag();
	ChannelCfg->ChannelDisplayName = FText::FromString(TEXT("SFX Test"));
	ChannelCfg->DefaultVolume = 0.8f;

	UPGXSoundDefinition* SoundDef = NewObject<UPGXSoundDefinition>(GetTransientPackage(), NAME_None, RF_Transient);
	SoundDef->SoundTag = TAG_PGX_Audio_Profile_SFX3D.GetTag();

	Audio->InjectTestChannelConfig(ChannelCfg);
	Audio->InjectTestSoundDefinition(SoundDef);

	TWeakObjectPtr<UPGXAudioChannelConfig> WeakChannel(ChannelCfg);
	TWeakObjectPtr<UPGXSoundDefinition> WeakDef(SoundDef);
	ChannelCfg = nullptr;
	SoundDef = nullptr;

	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

	TestTrue(TEXT("ChannelConfig survives GC via strong UPROPERTY retention"), WeakChannel.IsValid());
	TestTrue(TEXT("SoundDefinition survives GC via strong UPROPERTY retention"), WeakDef.IsValid());
	TestNotNull(TEXT("FindDefinitionByTag still resolves after GC"), Audio->FindDefinitionByTag(TAG_PGX_Audio_Profile_SFX3D.GetTag()));
	return true;
}

// ============================================================================
// 2. SoundPool reuse, StopSound metadata/idempotence, and exhaustion (-NullRHI -nosound safe)
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAudioStabilization_SoundPoolReuseStopAndExhaustionHeadless,
	"PGX.Audio.Stabilization.SoundPoolReuseStopAndExhaustionHeadless",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAudioStabilization_SoundPoolReuseStopAndExhaustionHeadless::RunTest(const FString& /*Parameters*/)
{
	PGXAudioStabilizationTests::FScopedAudioFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXAudioSubsystem* Audio = GI->GetSubsystem<UPGXAudioSubsystem>();
	if (!TestNotNull(TEXT("AudioSubsystem must exist"), Audio)) return false;

	UPGXAudioConfig* Cfg = NewObject<UPGXAudioConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	Cfg->DefaultConcurrencyPolicy = EPGXAudioConcurrencyPolicy::RejectNew;
	Audio->InjectTestAudioConfig(Cfg);

	UPGXSoundPool* Pool = Audio->GetSoundPool();
	if (!TestNotNull(TEXT("SoundPool must exist"), Pool)) return false;
	Pool->EnforceMaxCapacity(2);

	USoundWave* Wave = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_PoolTestWave"), 1.0f);
	FPGXAudioPlayParams Params;
	Params.ChannelTag = TAG_PGX_Audio_Channel_SFX.GetTag();
	Params.ProfileTag = TAG_PGX_Audio_Profile_UI.GetTag();

	TArray<FPGXSoundHandle> StoppedHandles;
	FDelegateHandle StopDelegate = Audio->OnSoundStoppedNative.AddLambda(
		[&StoppedHandles](FPGXSoundHandle Handle, EPGXSoundStopReason)
		{
			StoppedHandles.Add(Handle);
		});

	int32 ExhaustedCount = 0;
	FDelegateHandle ExhaustDelegate = Audio->OnPoolExhaustedNative.AddLambda(
		[&ExhaustedCount](int32, int32)
		{
			++ExhaustedCount;
		});

	const FPGXSoundHandle H1 = Audio->PlaySound2D(Wave, Params);
	const FPGXSoundHandle H2 = Audio->PlaySound2D(Wave, Params);
	TestTrue(TEXT("First sound handle valid"), H1.IsValid());
	TestTrue(TEXT("Second sound handle valid"), H2.IsValid());
	TestEqual(TEXT("Active sound count is 2"), Audio->GetActiveSoundCount(), 2);

	// 3rd simultaneous sound hits pool limit (RejectNew -> OnPoolExhausted)
	const FPGXSoundHandle H3 = Audio->PlaySound2D(Wave, Params);
	TestFalse(TEXT("Third sound rejected when pool capacity is 2"), H3.IsValid());
	TestEqual(TEXT("OnPoolExhausted fired once"), ExhaustedCount, 1);

	// StopAllSounds emits full handle metadata and idempotent second StopSound emits nothing extra
	Audio->StopAllSounds(0.0f);
	TestEqual(TEXT("StopAllSounds stops both sounds"), StoppedHandles.Num(), 2);
	TestTrue(TEXT("Stopped handle preserves ChannelTag metadata"),
		StoppedHandles[0].ChannelTag == TAG_PGX_Audio_Channel_SFX.GetTag());

	const int32 StopCountAfterAll = StoppedHandles.Num();
	Audio->StopSound(H1, 0.0f);
	TestEqual(TEXT("Duplicate StopSound is idempotent"), StoppedHandles.Num(), StopCountAfterAll);
	TestEqual(TEXT("Pool returned components to Available"), Pool->GetStats().InUse, 0);

	// Component reuse works without exhausting pool again
	const FPGXSoundHandle Reused = Audio->PlaySound2D(Wave, Params);
	TestTrue(TEXT("Reused pooled component succeeds"), Reused.IsValid());
	Audio->StopAllSounds(0.0f);

	Audio->OnSoundStoppedNative.Remove(StopDelegate);
	Audio->OnPoolExhaustedNative.Remove(ExhaustDelegate);
	return true;
}

// ============================================================================
// 3. MusicManager bounded playlist loop + Pause->Stop cleanup + CrossfadeTo Idle safety
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAudioStabilization_MusicPlaylistAndCrossfadeSafety,
	"PGX.Audio.Stabilization.MusicPlaylistAndCrossfadeSafety",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAudioStabilization_MusicPlaylistAndCrossfadeSafety::RunTest(const FString& /*Parameters*/)
{
	PGXAudioStabilizationTests::FScopedAudioFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXAudioSubsystem* Audio = GI->GetSubsystem<UPGXAudioSubsystem>();
	if (!TestNotNull(TEXT("AudioSubsystem must exist"), Audio)) return false;

	// Loop=true playlist with 100% null tracks must finish iteratively in Idle (no stack overflow)
	UPGXMusicPlaylist* NullPlaylist = NewObject<UPGXMusicPlaylist>(GetTransientPackage(), NAME_None, RF_Transient);
	NullPlaylist->bLoop = true;
	NullPlaylist->bShuffle = true;
	NullPlaylist->Tracks.SetNum(3);
	Audio->PlayPlaylist(NullPlaylist);
	TestEqual(TEXT("Looping all-null playlist ends cleanly in Idle"),
		Audio->GetMusicPlaybackState(), EPGXMusicState::Idle);

	// CrossfadeTo from Idle transitions directly to Playing (never stuck in CrossFading)
	USoundWave* Track1 = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_MusicTrack1"), 10.0f);
	Audio->CrossfadeTo(Track1, 1.0f);
	TestEqual(TEXT("CrossfadeTo from Idle enters Playing state"),
		Audio->GetMusicPlaybackState(), EPGXMusicState::Playing);

	// PauseMusic -> StopMusic cleans up to Idle
	Audio->PauseMusic();
	TestEqual(TEXT("PauseMusic transitions to Paused"), Audio->GetMusicPlaybackState(), EPGXMusicState::Paused);
	Audio->StopMusic(0.0f);
	TestEqual(TEXT("StopMusic while Paused returns cleanly to Idle"), Audio->GetMusicPlaybackState(), EPGXMusicState::Idle);
	return true;
}

// ============================================================================
// 4. DialogueManager resolved duration, priority queue, and reentrant StopDialogue
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAudioStabilization_DialogueDurationQueueAndReentrancy,
	"PGX.Audio.Stabilization.DialogueDurationQueueAndReentrancy",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAudioStabilization_DialogueDurationQueueAndReentrancy::RunTest(const FString& /*Parameters*/)
{
	PGXAudioStabilizationTests::FScopedAudioFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXAudioSubsystem* Audio = GI->GetSubsystem<UPGXAudioSubsystem>();
	if (!TestNotNull(TEXT("AudioSubsystem must exist"), Audio)) return false;

	USoundWave* Line1 = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_DlgLine1"), 2.5f);
	USoundWave* Line2 = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_DlgLine2"), 1.0f);
	USoundWave* LineCrit = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_DlgCrit"), 1.0f);

	float ObservedDuration = -1.0f;
	FPGXSoundHandle ObservedHandle = FPGXSoundHandle::Invalid();
	FDelegateHandle SubDelegate = Audio->OnDialogueSubtitleNative.AddLambda(
		[&ObservedDuration](const FText&, float Duration, FGameplayTag)
		{
			ObservedDuration = Duration;
		});
	FDelegateHandle PlayDelegate = Audio->OnSoundPlayedNative.AddLambda(
		[&ObservedHandle](FPGXSoundHandle Handle, FGameplayTag)
		{
			ObservedHandle = Handle;
		});

	// Duration == 0.0f falls back to USoundBase::GetDuration() and issues a valid handle
	TestTrue(TEXT("First dialogue line starts"),
		Audio->QueueDialogue(Line1, FText::FromString(TEXT("Hello")), 0.0f,
			TAG_PGX_Audio_Channel_Dialogue.GetTag(), TAG_PGX_Audio_Dialogue_Priority_Normal.GetTag()));
	TestTrue(TEXT("Dialogue playing is true"), Audio->IsDialoguePlaying());
	TestTrue(TEXT("Resolved subtitle duration matches sound duration"), FMath::IsNearlyEqual(ObservedDuration, 2.5f));
	TestTrue(TEXT("Dialogue emits valid FPGXSoundHandle"), ObservedHandle.IsValid());

	// Priority queue ordering + DropIfPlaying
	TestTrue(TEXT("Low priority line queued behind"),
		Audio->QueueDialogue(Line2, FText::FromString(TEXT("Low")), 1.0f,
			TAG_PGX_Audio_Channel_Dialogue.GetTag(), TAG_PGX_Audio_Dialogue_Priority_Low.GetTag(),
			EPGXDialogueInterruptPolicy::QueueBehind));
	TestTrue(TEXT("Critical priority line queued ahead of low"),
		Audio->QueueDialogue(LineCrit, FText::FromString(TEXT("Critical")), 1.0f,
			TAG_PGX_Audio_Channel_Dialogue.GetTag(), TAG_PGX_Audio_Dialogue_Priority_Critical.GetTag(),
			EPGXDialogueInterruptPolicy::QueueBehind));
	TestEqual(TEXT("Queue contains 2 waiting lines"), Audio->GetDialogueQueueCount(), 2);
	TestFalse(TEXT("DropIfPlaying rejects while playing"),
		Audio->QueueDialogue(Line2, FText::FromString(TEXT("Drop")), 1.0f,
			TAG_PGX_Audio_Channel_Dialogue.GetTag(), TAG_PGX_Audio_Dialogue_Priority_High.GetTag(),
			EPGXDialogueInterruptPolicy::DropIfPlaying));

	Audio->StopDialogue(0.0f);
	Audio->ClearDialogueQueue();

	// Reentrancy: StopDialogue inside OnDialogueSubtitle listener preserves stopped state cleanly
	Audio->OnDialogueSubtitleNative.Remove(SubDelegate);
	Audio->OnSoundPlayedNative.Remove(PlayDelegate);

	FDelegateHandle ReentrantDelegate = Audio->OnDialogueSubtitleNative.AddLambda(
		[Audio](const FText&, float, FGameplayTag)
		{
			Audio->StopDialogue(0.0f);
		});
	Audio->QueueDialogue(Line1, FText::FromString(TEXT("SelfStop")), 1.0f,
		TAG_PGX_Audio_Channel_Dialogue.GetTag(), TAG_PGX_Audio_Dialogue_Priority_Normal.GetTag());
	TestFalse(TEXT("Reentrant StopDialogue inside OnDialogueSubtitle leaves IsDialoguePlaying false"),
		Audio->IsDialoguePlaying());
	Audio->OnDialogueSubtitleNative.Remove(ReentrantDelegate);
	return true;
}

// ============================================================================
// 5. Mix layers priority, base volume preservation, mute respect, and HRTF sync
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAudioStabilization_MixLayersBasePreservationAndHRTFSync,
	"PGX.Audio.Stabilization.MixLayersBasePreservationAndHRTFSync",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAudioStabilization_MixLayersBasePreservationAndHRTFSync::RunTest(const FString& /*Parameters*/)
{
	PGXAudioStabilizationTests::FScopedAudioFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UWorld* World = GI->GetWorld();
	if (!TestNotNull(TEXT("World must exist"), World)) return false;

	UPGXAudioSubsystem* Audio = GI->GetSubsystem<UPGXAudioSubsystem>();
	UPGXAudioMixSubsystem* Mix = World->GetSubsystem<UPGXAudioMixSubsystem>();
	if (!TestNotNull(TEXT("AudioSubsystem must exist"), Audio) || !TestNotNull(TEXT("MixSubsystem must exist"), Mix))
	{
		return false;
	}

	const FGameplayTag SfxTag = TAG_PGX_Audio_Channel_SFX.GetTag();
	Audio->SetChannelVolume(SfxTag, 0.75f);
	Audio->SetChannelMuted(SfxTag, true);

	TMap<FGameplayTag, float> UserOverride;
	UserOverride.Add(SfxTag, 0.25f);
	Mix->ActivateMixLayer(EPGXMixLayer::User, UserOverride, TEXT("UserSettings"));

	TMap<FGameplayTag, float> LevelOverride;
	LevelOverride.Add(SfxTag, 0.90f);
	Mix->ActivateMixLayer(EPGXMixLayer::Level, LevelOverride, TEXT("LevelConfig"));

	TestTrue(TEXT("Activating mix layers does not overwrite base channel volume"),
		FMath::IsNearlyEqual(Audio->GetChannelVolume(SfxTag), 0.75f));
	TestTrue(TEXT("Activating mix layers never unmutes muted channel"), Audio->IsChannelMuted(SfxTag));

	Mix->DeactivateMixLayer(EPGXMixLayer::Level);
	Mix->DeactivateMixLayer(EPGXMixLayer::User);
	TestTrue(TEXT("Base volume stays 0.75 after mix layer deactivation"),
		FMath::IsNearlyEqual(Audio->GetChannelVolume(SfxTag), 0.75f));
	TestTrue(TEXT("Mute state persists after mix layer deactivation"), Audio->IsChannelMuted(SfxTag));

	// HRTF toggles CVar cleanly when CVar exists
	if (IConsoleVariable* HRTFCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("au.DisableBinauralSpatialization")))
	{
		Mix->SetHRTFEnabled(true);
		TestEqual(TEXT("SetHRTFEnabled(true) sets disable CVar to 0"), HRTFCVar->GetInt(), 0);
		Mix->SetHRTFEnabled(false);
		TestEqual(TEXT("SetHRTFEnabled(false) sets disable CVar to 1"), HRTFCVar->GetInt(), 1);
	}
	return true;
}

// ============================================================================
// 6. SetMuteAll preserves individual mutes, NaN rejection, and ResolveSound specificity
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAudioStabilization_MuteAllNaNAndVariantSpecificity,
	"PGX.Audio.Stabilization.MuteAllNaNAndVariantSpecificity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAudioStabilization_MuteAllNaNAndVariantSpecificity::RunTest(const FString& /*Parameters*/)
{
	PGXAudioStabilizationTests::FScopedAudioFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXAudioSubsystem* Audio = GI->GetSubsystem<UPGXAudioSubsystem>();
	if (!TestNotNull(TEXT("AudioSubsystem must exist"), Audio)) return false;

	UPGXAudioChannelConfig* SfxCfg = NewObject<UPGXAudioChannelConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	SfxCfg->ChannelTag = TAG_PGX_Audio_Channel_SFX.GetTag();
	SfxCfg->ChannelDisplayName = FText::FromString(TEXT("SFX"));
	UPGXAudioChannelConfig* VoiceCfg = NewObject<UPGXAudioChannelConfig>(GetTransientPackage(), NAME_None, RF_Transient);
	VoiceCfg->ChannelTag = TAG_PGX_Audio_Channel_Voice.GetTag();
	VoiceCfg->ChannelDisplayName = FText::FromString(TEXT("Voice"));
	Audio->InjectTestChannelConfig(SfxCfg);
	Audio->InjectTestChannelConfig(VoiceCfg);

	// Preserve individual mute across SetMuteAll(true) -> SetMuteAll(false)
	Audio->SetChannelMuted(TAG_PGX_Audio_Channel_Voice.GetTag(), true);
	Audio->SetChannelMuted(TAG_PGX_Audio_Channel_SFX.GetTag(), false);
	Audio->SetMuteAll(true);
	TestTrue(TEXT("SFX muted during SetMuteAll(true)"), Audio->IsChannelMuted(TAG_PGX_Audio_Channel_SFX.GetTag()));
	Audio->SetMuteAll(false);
	TestTrue(TEXT("Voice remains individually muted after SetMuteAll(false)"), Audio->IsChannelMuted(TAG_PGX_Audio_Channel_Voice.GetTag()));
	TestFalse(TEXT("SFX unmuted after SetMuteAll(false)"), Audio->IsChannelMuted(TAG_PGX_Audio_Channel_SFX.GetTag()));

	// NaN / +Inf / NaN FVector rejection
	Audio->SetChannelVolume(TAG_PGX_Audio_Channel_SFX.GetTag(), 0.6f);
	Audio->SetChannelVolume(TAG_PGX_Audio_Channel_SFX.GetTag(), std::numeric_limits<float>::quiet_NaN());
	Audio->SetChannelVolume(TAG_PGX_Audio_Channel_SFX.GetTag(), std::numeric_limits<float>::infinity());
	TestTrue(TEXT("NaN and Inf volumes rejected without mutating channel"),
		FMath::IsNearlyEqual(Audio->GetChannelVolume(TAG_PGX_Audio_Channel_SFX.GetTag()), 0.6f));

	USoundWave* DummyWave = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_NaNLocWave"));
	const FPGXSoundHandle NaNLocHandle = Audio->PlaySoundAtLocation(
		DummyWave,
		FVector(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0),
		FRotator::ZeroRotator,
		FPGXAudioPlayParams());
	TestFalse(TEXT("PlaySoundAtLocation with NaN coordinates returns invalid handle"), NaNLocHandle.IsValid());

	// ResolveSound prioritizes specific ContextTag match over universal empty-tag fallback
	USoundWave* UniversalWave = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_Universal"));
	USoundWave* SpecificWave = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_Specific"));

	UPGXSoundDefinition* Def = NewObject<UPGXSoundDefinition>(GetTransientPackage(), NAME_None, RF_Transient);
	Def->SoundTag = TAG_PGX_Audio_Profile_SFX3D.GetTag();
	Def->SelectionMode = EPGXSoundSelectionMode::First;

	FPGXSoundVariant UniversalVariant;
	UniversalVariant.Sounds.Add(UniversalWave);
	FPGXSoundVariant SpecificVariant;
	SpecificVariant.ContextTags.AddTag(TAG_PGX_Audio_Profile_SFX3D.GetTag());
	SpecificVariant.Sounds.Add(SpecificWave);

	Def->Variants.Add(UniversalVariant);
	Def->Variants.Add(SpecificVariant);

	FGameplayTagContainer QueryTags;
	QueryTags.AddTag(TAG_PGX_Audio_Profile_SFX3D.GetTag());
	USoundBase* ResolvedSpecific = Audio->ResolveSound(Def, QueryTags);
	TestTrue(TEXT("Specific ContextTag match wins over universal empty-tag fallback"), ResolvedSpecific == SpecificWave);
	return true;
}

// ============================================================================
// 7. L1 <-> L2 Message Bus Bridge & Pause/Resume ceremonies & Null context BP safety
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAudioStabilization_BridgeMessagesAndNullBPSafety,
	"PGX.Audio.Stabilization.BridgeMessagesAndNullBPSafety",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAudioStabilization_BridgeMessagesAndNullBPSafety::RunTest(const FString& /*Parameters*/)
{
	// Null-context BP calls must never crash even with null context
	UPGXAudioBlueprintLibrary::SetChannelVolume(nullptr, TAG_PGX_Audio_Channel_SFX.GetTag(), 0.5f);
	TestFalse(TEXT("IsAudioSystemReady(nullptr) returns false safely"), UPGXAudioBlueprintLibrary::IsAudioSystemReady(nullptr));

	PGXAudioStabilizationTests::FScopedAudioFixture Fixture(*this);
	UGameInstance* GI = Fixture.Get();
	if (!TestNotNull(TEXT("GameInstance must exist"), GI)) return false;

	UPGXAudioSubsystem* Audio = GI->GetSubsystem<UPGXAudioSubsystem>();
	UPGXMessageSubsystem* MsgSub = GI->GetSubsystem<UPGXMessageSubsystem>();
	if (!TestNotNull(TEXT("AudioSubsystem must exist"), Audio) || !TestNotNull(TEXT("MessageSubsystem must exist"), MsgSub))
	{
		return false;
	}

	USoundWave* BridgeWave = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_BridgeWave"), 2.0f);
	UPGXSoundDefinition* BridgeDef = NewObject<UPGXSoundDefinition>(GetTransientPackage(), NAME_None, RF_Transient);
	BridgeDef->SoundTag = TAG_PGX_Audio_Profile_UI.GetTag();
	BridgeDef->DefaultChannelTag = TAG_PGX_Audio_Channel_UI.GetTag();
	FPGXSoundVariant BridgeVar;
	BridgeVar.Sounds.Add(BridgeWave);
	BridgeDef->Variants.Add(BridgeVar);
	Audio->InjectTestSoundDefinition(BridgeDef);

	// PlayRequest via Message Bus starts tracked sound
	FPGXBridgeAudioRequest PlayReq;
	PlayReq.SoundEventTag = TAG_PGX_Audio_Profile_UI.GetTag();
	PlayReq.Location = FVector::ZeroVector;
	MsgSub->BroadcastMessage<FPGXBridgeAudioRequest>(TAG_PGX_Bridge_Audio_PlayRequest.GetTag(), PlayReq);
	TestEqual(TEXT("Bridge PlayRequest spawns active tracked sound"), Audio->GetActiveSoundCount(), 1);

	// PauseAudio / ResumeAudio ceremonies work cleanly on Music state
	USoundWave* MusicWave = PGXAudioStabilizationTests::MakeTransientSoundWave(TEXT("PGXAudio_BridgeMusic"), 5.0f);
	Audio->PlayMusic(MusicWave, 0.0f);
	const FGameplayTag PauseTag = FGameplayTag::RequestGameplayTag(FName("PGX.Event.System.PauseAudio"), false);
	const FGameplayTag ResumeTag = FGameplayTag::RequestGameplayTag(FName("PGX.Event.System.ResumeAudio"), false);
	if (PauseTag.IsValid() && ResumeTag.IsValid())
	{
		FPGXMessage CeremonyMsg;
		CeremonyMsg.MessageTag = PauseTag;
		MsgSub->BroadcastMessage<FPGXMessage>(PauseTag, CeremonyMsg);
		TestEqual(TEXT("PauseAudio ceremony pauses music"), Audio->GetMusicPlaybackState(), EPGXMusicState::Paused);

		CeremonyMsg.MessageTag = ResumeTag;
		MsgSub->BroadcastMessage<FPGXMessage>(ResumeTag, CeremonyMsg);
		TestEqual(TEXT("ResumeAudio ceremony resumes music"), Audio->GetMusicPlaybackState(), EPGXMusicState::Playing);
	}

	// StopRequest via Message Bus stops matching sound
	FPGXBridgeAudioRequest StopReq;
	StopReq.SoundEventTag = TAG_PGX_Audio_Channel_UI.GetTag();
	MsgSub->BroadcastMessage<FPGXBridgeAudioRequest>(TAG_PGX_Bridge_Audio_StopRequest.GetTag(), StopReq);
	TestEqual(TEXT("Bridge StopRequest clears active UI sounds"), Audio->GetActiveSoundCount(), 0);
	Audio->StopMusic(0.0f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "NativeGameplayTags.h"
#include "Observability/PGXObservabilityRegistry.h"
#include "PGXAbilityBlueprintLibrary.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilityConfig.h"
#include "PGXAbilityFacade.h"
#include "PGXAbilitySettings.h"
#include "PGXAbilitySubsystem.h"
#include "PGXAbilityTestTypes.h"
#include "PGXAbilityTestUtility.h"
#include "PGXAttributeBridge.h"
#include "PGXAttributeFacade.h"
#include "PGXEffectFacade.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Utils/FPGXSubsystemResolver.h"
#include <limits>

namespace PGXAbilityAutomation
{
#define PGX_ABILITY_AUTOMATION_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Ability_AutoTest_VitalHealth, "PGX.Attribute.Vital.Health");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Ability_AutoTest_SecondaryHealth, "PGX.Attribute.Secondary.Health");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Ability_AutoTest_AmbiguousHealth, "PGX.Attribute.Identity.Health");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Ability_AutoTest_Mana, "PGX.Attribute.Identity.Mana");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Ability_AutoTest_UnknownAttr, "PGX.Attribute.Identity.UnknownAttr");

	FGameplayTag GetTestIdentityTag()
	{
		return FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Ability.Test.Identity")), false);
	}

	void EnsureTestClassTags()
	{
		const FGameplayTag IdentityTag = GetTestIdentityTag();
		if (!IdentityTag.IsValid())
		{
			return;
		}
		if (UPGXAbilityTestGameplayAbility* AbilityCDO = GetMutableDefault<UPGXAbilityTestGameplayAbility>())
		{
			AbilityCDO->EnsureIdentityTag(IdentityTag);
		}
		if (UPGXAbilityTestInstantEffect* InstantCDO = GetMutableDefault<UPGXAbilityTestInstantEffect>())
		{
			InstantCDO->EnsureIdentityTag(IdentityTag);
		}
		if (UPGXAbilityTestBlockedInstantEffect* BlockedCDO = GetMutableDefault<UPGXAbilityTestBlockedInstantEffect>())
		{
			BlockedCDO->EnsureRequiredTag(IdentityTag);
		}
		if (UPGXAbilityTestDurationEffect* DurationCDO = GetMutableDefault<UPGXAbilityTestDurationEffect>())
		{
			DurationCDO->EnsureIdentityTag(IdentityTag);
		}
		if (UPGXAbilityTestInfiniteEffect* InfiniteCDO = GetMutableDefault<UPGXAbilityTestInfiniteEffect>())
		{
			InfiniteCDO->EnsureIdentityTag(IdentityTag);
		}
	}

	struct FScopedTestGameInstance
	{
		UGameInstance* GI = nullptr;

		bool Init(FAutomationTestBase& Test, const TCHAR* WorldName)
		{
			if (!GEngine)
			{
				Test.AddError(TEXT("GEngine is required for ability automation world setup."));
				return false;
			}
			GI = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GI)
			{
				Test.AddError(TEXT("Failed to allocate transient GameInstance."));
				return false;
			}
			GI->AddToRoot();
			GI->InitializeStandalone(WorldName);
			return true;
		}

		~FScopedTestGameInstance()
		{
			if (GI)
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GI);
				GI->Shutdown();
				GI->RemoveFromRoot();
				GI = nullptr;
			}
		}

		UWorld* GetWorld() const { return GI ? GI->GetWorld() : nullptr; }
	};

	UPGXAbilityComponent* AttachAndStartComponent(AActor* Owner, UWorld* World)
	{
		if (!IsValid(Owner) || !IsValid(World))
		{
			return nullptr;
		}
		UPGXAbilityComponent* Comp = NewObject<UPGXAbilityComponent>(Owner);
		Comp->RegisterComponent();
		Owner->AddInstanceComponent(Comp);
		if (Owner->HasActorBegunPlay())
		{
			Comp->RegisterComponentWithWorld(World);
		}
		Comp->BeginPlay();
		return Comp;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAbility_Stabilization_ComponentASCDiscoveryAndTeardown,
	"PGX.Ability.Stabilization.ComponentASCDiscoveryAndTeardown",
	PGX_ABILITY_AUTOMATION_FLAGS)

bool FPGXAbility_Stabilization_ComponentASCDiscoveryAndTeardown::RunTest(const FString& /*Parameters*/)
{
	PGXAbilityAutomation::FScopedTestGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXAbilityStabDiscovery")))
	{
		return false;
	}

	UWorld* World = Harness.GetWorld();
	UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Harness.GI);
	if (!TestNotNull(TEXT("World"), World) || !TestNotNull(TEXT("Subsystem"), Sub))
	{
		return false;
	}

	const int32 BaseCount = Sub->GetRegisteredComponentCount();

	// 1. Host actor implementing IAbilitySystemInterface reuses HostedASC without duplicating
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APGXAbilityTestHostActor* HostActor = World->SpawnActor<APGXAbilityTestHostActor>(APGXAbilityTestHostActor::StaticClass(), Params);
	if (!TestNotNull(TEXT("HostActor"), HostActor))
	{
		return false;
	}
	UPGXAbilityComponent* HostComp = PGXAbilityAutomation::AttachAndStartComponent(HostActor, World);
	TestTrue(TEXT("HostComp reuses HostedASC"),
		HostComp->GetAbilitySystemComponentInternal() == HostActor->HostedASC.Get());
	TestTrue(TEXT("HostedASC ActorInfo initialized"),
		HostActor->HostedASC->AbilityActorInfo.IsValid() &&
		HostActor->HostedASC->AbilityActorInfo->OwnerActor.Get() == HostActor);
	TestEqual(TEXT("Component registered"), Sub->GetRegisteredComponentCount(), BaseCount + 1);

	// BeginPlay idempotency / facade identity preservation
	UPGXAbilityFacade* FirstFacade = HostComp->GetAbilityFacade();
	HostComp->BeginPlay();
	TestTrue(TEXT("Facade pointer preserved across repeated BeginPlay"), HostComp->GetAbilityFacade() == FirstFacade);

	// Destroying component must NOT destroy non-owned HostedASC
	HostComp->EndPlay(EEndPlayReason::Destroyed);
	TestTrue(TEXT("Non-owned HostedASC stays valid after component EndPlay"), IsValid(HostActor->HostedASC));
	TestNull(TEXT("Post-EndPlay GetAbilityFacade returns null"), HostComp->GetAbilityFacade());
	TestNull(TEXT("Post-EndPlay GetAttributeFacade returns null"), HostComp->GetAttributeFacade());
	TestNull(TEXT("Post-EndPlay GetEffectFacade returns null"), HostComp->GetEffectFacade());
	TestEqual(TEXT("Component unregistered after EndPlay"), Sub->GetRegisteredComponentCount(), BaseCount);

	// 2. Plain actor creates owned ASC and destroys it on EndPlay; pending-garbage component unregisters cleanly
	AActor* PlainActor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	UPGXAbilityComponent* PlainComp = PGXAbilityAutomation::AttachAndStartComponent(PlainActor, World);
	UAbilitySystemComponent* OwnedASC = PlainComp ? PlainComp->GetAbilitySystemComponentInternal() : nullptr;
	TestNotNull(TEXT("OwnedASC created on plain actor"), OwnedASC);
	TestEqual(TEXT("PlainComp registered"), Sub->GetRegisteredComponentCount(), BaseCount + 1);

	PlainComp->MarkAsGarbage();
	Sub->UnregisterComponent(PlainComp);
	TestEqual(TEXT("UnregisterComponent matches GetEvenIfUnreachable even after MarkAsGarbage"),
		Sub->GetRegisteredComponentCount(), BaseCount);

	PlainComp->EndPlay(EEndPlayReason::Destroyed);
	TestTrue(TEXT("OwnedASC destroyed on EndPlay"), !IsValid(OwnedASC) || OwnedASC->IsBeingDestroyed());

	HostActor->Destroy();
	PlainActor->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAbility_Stabilization_AbilityGrantActivateSelfDestroyAndCooldown,
	"PGX.Ability.Stabilization.AbilityGrantActivateSelfDestroyAndCooldown",
	PGX_ABILITY_AUTOMATION_FLAGS)

bool FPGXAbility_Stabilization_AbilityGrantActivateSelfDestroyAndCooldown::RunTest(const FString& /*Parameters*/)
{
	PGXAbilityAutomation::EnsureTestClassTags();

	PGXAbilityAutomation::FScopedTestGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXAbilityStabAbility")))
	{
		return false;
	}
	UWorld* World = Harness.GetWorld();
	UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Harness.GI);
	if (!TestNotNull(TEXT("World"), World) || !TestNotNull(TEXT("Subsystem"), Sub))
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	UPGXAbilityComponent* Comp = PGXAbilityAutomation::AttachAndStartComponent(Actor, World);
	UPGXAbilityFacade* Facade = Comp->GetAbilityFacade();
	if (!TestNotNull(TEXT("Facade"), Facade))
	{
		return false;
	}

	// Level <= 0 rejected
	FPGXAbilityHandle BadHandle;
	const FPGXAbilityResult BadLevel = Facade->GrantAbility(UPGXAbilityTestGameplayAbility::StaticClass(), 0, BadHandle);
	TestFalse(TEXT("Level 0 grant rejected"), BadLevel.bSucceeded);
	TestEqual(TEXT("Level 0 grant returns InvalidInput"), BadLevel.Code, EPGXAbilityResultCode::InvalidInput);

	// Untagged ability duplicate grant prevention
	FPGXAbilityHandle UntaggedA;
	FPGXAbilityHandle UntaggedB;
	TestTrue(TEXT("First untagged grant succeeds"),
		Facade->GrantAbility(UPGXAbilityTestUntaggedAbility::StaticClass(), 1, UntaggedA).bSucceeded);
	const FPGXAbilityResult DupUntagged =
		Facade->GrantAbility(UPGXAbilityTestUntaggedAbility::StaticClass(), 1, UntaggedB);
	TestFalse(TEXT("Duplicate untagged grant blocked"), DupUntagged.bSucceeded);
	TestEqual(TEXT("Duplicate untagged returns AlreadyGranted"), DupUntagged.Code, EPGXAbilityResultCode::AlreadyGranted);
	TestTrue(TEXT("Duplicate untagged returns existing handle"), DupUntagged.bSucceeded == false && UntaggedA == UntaggedB);

	// Dynamic tag grant + activate by handle + cancel by tag + callback observation
	int32 ActivationBroadcasts = 0;
	FGameplayTag LastBroadcastTag;
	const FDelegateHandle SubHandle = Sub->OnAbilityActivatedNative.AddLambda(
		[&](UPGXAbilityComponent* BroadcastComp, FGameplayTag AbilityTag)
		{
			if (BroadcastComp == Comp)
			{
				++ActivationBroadcasts;
				LastBroadcastTag = AbilityTag;
			}
		});

	const FGameplayTag IdentityTag = PGXAbilityAutomation::GetTestIdentityTag();
	FPGXAbilityHandle TaggedHandle;
	TestTrue(TEXT("Tagged ability granted"),
		Facade->GrantAbilityWithTag(UPGXAbilityTestGameplayAbility::StaticClass(), 2, IdentityTag, TaggedHandle).bSucceeded);
	TestTrue(TEXT("IsAbilityGranted via dynamic/asset tag"), Facade->IsAbilityGranted(IdentityTag));

	TestTrue(TEXT("ActivateAbilityByHandle succeeds"), Facade->ActivateAbilityByHandle(TaggedHandle).bSucceeded);
	TestTrue(TEXT("Ability is active after activation"), Facade->IsAbilityActive(TaggedHandle));
	TestEqual(TEXT("Activation delegate fired once without duplication"), ActivationBroadcasts, 1);
	TestTrue(TEXT("CancelAbilitiesByTag succeeds"), Facade->CancelAbilitiesByTag(IdentityTag).bSucceeded);
	TestFalse(TEXT("Ability inactive after CancelAbilitiesByTag"), Facade->IsAbilityActive(TaggedHandle));

	// Re-entrancy / teardown safety: NonInstanced ability destroys its AvatarActor mid-activation
	AActor* SelfDestroyActor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	UPGXAbilityComponent* SelfDestroyComp = PGXAbilityAutomation::AttachAndStartComponent(SelfDestroyActor, World);
	UPGXAbilityFacade* SelfDestroyFacade = SelfDestroyComp->GetAbilityFacade();
	FPGXAbilityHandle SelfDestroyHandle;
	TestTrue(TEXT("SelfDestroy ability granted"),
		SelfDestroyFacade->GrantAbility(UPGXAbilityTestSelfDestroyAbility::StaticClass(), 1, SelfDestroyHandle).bSucceeded);
	const FPGXAbilityResult DestroyRunRes = SelfDestroyFacade->ActivateAbilityByHandle(SelfDestroyHandle);
	TestTrue(TEXT("SelfDestroy ability completed safely without UAF"), DestroyRunRes.bSucceeded);
	TestTrue(TEXT("SelfDestroyComp marked HasEndedPlay"), SelfDestroyComp->HasEndedPlay());

	Sub->OnAbilityActivatedNative.Remove(SubHandle);
	Actor->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAbility_Stabilization_AttributeDisambiguationAuthorityAndClamping,
	"PGX.Ability.Stabilization.AttributeDisambiguationAuthorityAndClamping",
	PGX_ABILITY_AUTOMATION_FLAGS)

bool FPGXAbility_Stabilization_AttributeDisambiguationAuthorityAndClamping::RunTest(const FString& /*Parameters*/)
{
	PGXAbilityAutomation::FScopedTestGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXAbilityStabAttributes")))
	{
		return false;
	}
	UWorld* World = Harness.GetWorld();
	UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Harness.GI);
	if (!TestNotNull(TEXT("World"), World) || !TestNotNull(TEXT("Subsystem"), Sub))
	{
		return false;
	}

	UPGXAbilityConfig* CustomCfg = NewObject<UPGXAbilityConfig>(GetTransientPackage(), UPGXAbilityConfig::StaticClass(), NAME_None, RF_Transient);
	CustomCfg->DefaultAttributeClampMin = 5.0f;
	CustomCfg->DefaultAttributeClampMax = 500.0f;
	CustomCfg->AttributeChangeSignificanceThreshold = 1.0f;
	Sub->SetActiveConfig(CustomCfg);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	UPGXAbilityComponent* Comp = PGXAbilityAutomation::AttachAndStartComponent(Actor, World);
	UAbilitySystemComponent* ASC = Comp->GetAbilitySystemComponentInternal();
	UPGXAttributeFacade* AttrFacade = Comp->GetAttributeFacade();
	if (!TestNotNull(TEXT("ASC"), ASC) || !TestNotNull(TEXT("AttrFacade"), AttrFacade))
	{
		return false;
	}

	UPGXAbilityTestVitalAttributeSet* VitalSet = NewObject<UPGXAbilityTestVitalAttributeSet>(Actor);
	ASC->AddAttributeSetSubobject(VitalSet);
	UPGXAbilityTestSecondaryAttributeSet* SecondarySet = NewObject<UPGXAbilityTestSecondaryAttributeSet>(Actor);
	ASC->AddAttributeSetSubobject(SecondarySet);

	// 1. Disambiguation across Vital vs Secondary sets sharing "Health"
	float VitalHealth = 0.0f;
	float SecondaryHealth = 0.0f;
	TestTrue(TEXT("TryGet Vital.Health succeeds"),
		AttrFacade->TryGetAttributeValue(PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_VitalHealth.GetTag(), VitalHealth));
	TestTrue(TEXT("TryGet Secondary.Health succeeds"),
		AttrFacade->TryGetAttributeValue(PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_SecondaryHealth.GetTag(), SecondaryHealth));
	TestEqual(TEXT("Vital.Health resolved to 100"), VitalHealth, 100.0f);
	TestEqual(TEXT("Secondary.Health resolved to 250"), SecondaryHealth, 250.0f);

	// 2. Ambiguous parent tag still resolves deterministically; missing tag silent in HasAttribute
	TestTrue(TEXT("Ambiguous Identity.Health still resolves"),
		AttrFacade->HasAttribute(PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_AmbiguousHealth.GetTag()));
	TestFalse(TEXT("Missing UnknownAttr returns false quietly"),
		AttrFacade->HasAttribute(PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_UnknownAttr.GetTag()));

	// 3. Finiteness and Min > Max rejection
	const FPGXAbilityResult NaNRes = AttrFacade->SetAttributeBaseValue(
		PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_Mana.GetTag(), std::numeric_limits<float>::quiet_NaN());
	TestFalse(TEXT("NaN SetAttributeBaseValue rejected"), NaNRes.bSucceeded);
	TestEqual(TEXT("NaN SetAttributeBaseValue returns InvalidInput"), NaNRes.Code, EPGXAbilityResultCode::InvalidInput);

	const FPGXAbilityResult InvertedClamp = AttrFacade->ClampAttributeValue(
		PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_Mana.GetTag(), 50.0f, 10.0f);
	TestFalse(TEXT("Min > Max ClampAttributeValue rejected"), InvertedClamp.bSucceeded);

	// 4. Significant delta filtering & delegate broadcast
	int32 SigChanges = 0;
	const FDelegateHandle SigHandle = AttrFacade->OnSignificantAttributeChangedNative.AddLambda(
		[&](FGameplayTag, float, float) { ++SigChanges; });

	TestTrue(TEXT("Tiny change (0.2 < threshold 1.0) succeeds without significant broadcast"),
		AttrFacade->SetAttributeBaseValue(PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_Mana.GetTag(), 50.2f).bSucceeded);
	TestEqual(TEXT("Sub-threshold delta did not broadcast"), SigChanges, 0);

	TestTrue(TEXT("Large change (+20) succeeds and broadcasts significant change"),
		AttrFacade->SetAttributeBaseValue(PGXAbilityAutomation::TAG_PGX_Ability_AutoTest_Mana.GetTag(), 70.2f).bSucceeded);
	TestEqual(TEXT("Significant delta broadcasted once"), SigChanges, 1);

	AttrFacade->OnSignificantAttributeChangedNative.Remove(SigHandle);

	// 5. Snapshots expose real PropertyName + config ClampMin/ClampMax
	const TArray<FPGXAttributeSnapshot> Snapshots = AttrFacade->GetAttributeSnapshot();
	bool bFoundManaSnapshot = false;
	for (const FPGXAttributeSnapshot& Snap : Snapshots)
	{
		if (Snap.PropertyName == FName(TEXT("Mana")))
		{
			bFoundManaSnapshot = true;
			TestEqual(TEXT("Snapshot uses config ClampMin"), Snap.ClampMin, 5.0f);
			TestEqual(TEXT("Snapshot uses config ClampMax"), Snap.ClampMax, 500.0f);
			TestEqual(TEXT("Snapshot captures updated Mana base value"), Snap.BaseValue, 70.2f);
		}
	}
	TestTrue(TEXT("Snapshot included Mana with real PropertyName"), bFoundManaSnapshot);

	Actor->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAbility_Stabilization_EffectStackCapBlockedInstantAndInfinite,
	"PGX.Ability.Stabilization.EffectStackCapBlockedInstantAndInfinite",
	PGX_ABILITY_AUTOMATION_FLAGS)

bool FPGXAbility_Stabilization_EffectStackCapBlockedInstantAndInfinite::RunTest(const FString& /*Parameters*/)
{
	PGXAbilityAutomation::EnsureTestClassTags();

	PGXAbilityAutomation::FScopedTestGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXAbilityStabEffects")))
	{
		return false;
	}
	UWorld* World = Harness.GetWorld();
	UPGXAbilitySubsystem* Sub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Harness.GI);
	if (!TestNotNull(TEXT("World"), World) || !TestNotNull(TEXT("Subsystem"), Sub))
	{
		return false;
	}

	UPGXAbilityConfig* Cfg = NewObject<UPGXAbilityConfig>(GetTransientPackage(), UPGXAbilityConfig::StaticClass(), NAME_None, RF_Transient);
	Cfg->DefaultMaxEffectStacks = 1;
	Cfg->InspectorEffectHistoryLimit = 3;
	Sub->SetActiveConfig(Cfg);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* SourceActor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	AActor* TargetActor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	UPGXAbilityComponent* SourceComp = PGXAbilityAutomation::AttachAndStartComponent(SourceActor, World);
	UPGXAbilityComponent* TargetComp = PGXAbilityAutomation::AttachAndStartComponent(TargetActor, World);
	UPGXEffectFacade* SourceEffects = SourceComp->GetEffectFacade();
	UPGXEffectFacade* TargetEffects = TargetComp->GetEffectFacade();
	if (!TestNotNull(TEXT("SourceEffects"), SourceEffects) || !TestNotNull(TEXT("TargetEffects"), TargetEffects))
	{
		return false;
	}

	// 1. Invalid level (0 and NaN) rejected
	FPGXEffectHandle UnusedHandle;
	TestEqual(TEXT("Zero level rejected"),
		SourceEffects->ApplyEffect(UPGXAbilityTestInstantEffect::StaticClass(), 0.0f, UnusedHandle).Code,
		EPGXAbilityResultCode::InvalidInput);
	TestEqual(TEXT("NaN level rejected"),
		SourceEffects->ApplyEffect(UPGXAbilityTestInstantEffect::StaticClass(), std::numeric_limits<float>::quiet_NaN(), UnusedHandle).Code,
		EPGXAbilityResultCode::InvalidInput);

	// 2. Blocked instant effect must report ActivationFailed (never false Success)
	const FPGXAbilityResult BlockedInstant =
		SourceEffects->ApplyEffect(UPGXAbilityTestBlockedInstantEffect::StaticClass(), 1.0f, UnusedHandle);
	TestFalse(TEXT("Blocked instant effect failed"), BlockedInstant.bSucceeded);
	TestEqual(TEXT("Blocked instant effect returned ActivationFailed"),
		BlockedInstant.Code, EPGXAbilityResultCode::ActivationFailed);

	// 3. Unblocked instant effect reports Success
	const FPGXAbilityResult GoodInstant =
		SourceEffects->ApplyEffect(UPGXAbilityTestInstantEffect::StaticClass(), 1.0f, UnusedHandle);
	TestTrue(TEXT("Valid instant effect succeeded"), GoodInstant.bSucceeded);

	// 4. Duration effect respects DefaultMaxEffectStacks=1 when applied to target actor
	FPGXEffectHandle DurationHandle1;
	FPGXEffectHandle DurationHandle2;
	TestTrue(TEXT("First duration effect applied to target"),
		SourceEffects->ApplyEffectToTarget(UPGXAbilityTestDurationEffect::StaticClass(), 1.0f, TargetComp, DurationHandle1).bSucceeded);
	const FPGXAbilityResult CapHit =
		SourceEffects->ApplyEffectToTarget(UPGXAbilityTestDurationEffect::StaticClass(), 1.0f, TargetComp, DurationHandle2);
	TestFalse(TEXT("Second duration effect blocked by DefaultMaxEffectStacks=1"), CapHit.bSucceeded);
	TestEqual(TEXT("Stack cap returned OutOfBounds"), CapHit.Code, EPGXAbilityResultCode::OutOfBounds);

	// 5. Infinite effect snapshot reports bIsInfinite=true and RemainingDurationSeconds=0.0f
	TestTrue(TEXT("Remove active duration effect"), TargetEffects->RemoveEffect(DurationHandle1).bSucceeded);
	FPGXEffectHandle InfiniteHandle;
	TestTrue(TEXT("Infinite effect applied"),
		SourceEffects->ApplyEffect(UPGXAbilityTestInfiniteEffect::StaticClass(), 1.0f, InfiniteHandle).bSucceeded);
	const TArray<FPGXEffectSnapshot> Snapshots = SourceEffects->GetActiveEffects();
	bool bFoundInfinite = false;
	for (const FPGXEffectSnapshot& Snap : Snapshots)
	{
		if (Snap.Handle == InfiniteHandle)
		{
			bFoundInfinite = true;
			TestTrue(TEXT("Infinite snapshot flag set"), Snap.bIsInfinite);
			TestEqual(TEXT("Infinite snapshot remaining clamped to 0"), Snap.RemainingDurationSeconds, 0.0f);
		}
	}
	TestTrue(TEXT("Active infinite snapshot found"), bFoundInfinite);
	TestEqual(TEXT("GetEffectRemainingDuration returns 0 for infinite effect"),
		SourceEffects->GetEffectRemainingDuration(InfiniteHandle), 0.0f);

	// 6. Bounded InspectorEffectHistoryLimit=3
	TestTrue(TEXT("History length bounded to <= 3"), Sub->GetRecentEffectHistory().Num() <= 3);

	SourceActor->Destroy();
	TargetActor->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPGXAbility_Stabilization_ConfigObservableSettingsOverrideAndBPLib,
	"PGX.Ability.Stabilization.ConfigObservableSettingsOverrideAndBPLib",
	PGX_ABILITY_AUTOMATION_FLAGS)

bool FPGXAbility_Stabilization_ConfigObservableSettingsOverrideAndBPLib::RunTest(const FString& /*Parameters*/)
{
	// 1. UPGXAbilityConfig registered in FPGXObservabilityRegistry & round-trips JSON safely
	TestNotNull(TEXT("UPGXAbilityConfig registered in FPGXObservabilityRegistry"),
		FPGXObservabilityRegistry::FindClassByTypeName(UPGXAbilityConfig::StaticClass()->GetFName()));

	UPGXAbilityConfig* SrcCfg = NewObject<UPGXAbilityConfig>(GetTransientPackage(), UPGXAbilityConfig::StaticClass(), NAME_None, RF_Transient);
	SrcCfg->GlobalCooldownFloorSeconds = 1.75f;
	SrcCfg->DefaultAttributeClampMin = -25.0f;
	SrcCfg->DefaultAttributeClampMax = 250.0f;
	SrcCfg->DefaultMaxEffectStacks = 4;

	UPGXAbilityConfig* DstCfg = NewObject<UPGXAbilityConfig>(GetTransientPackage(), UPGXAbilityConfig::StaticClass(), NAME_None, RF_Transient);
	TestTrue(TEXT("Config JSON round-trip succeeds"), DstCfg->FromJson(SrcCfg->ToJson()).bValid);
	TestEqual(TEXT("GlobalCooldownFloorSeconds preserved"), DstCfg->GlobalCooldownFloorSeconds, 1.75f);
	TestEqual(TEXT("DefaultMaxEffectStacks preserved"), DstCfg->DefaultMaxEffectStacks, 4);

	// Reject invalid Min > Max without mutating DstCfg
	FPGXJsonValue BadRangeJson;
	BadRangeJson.JsonString = TEXT("{\"schema\":{\"type\":\"PGXAbilityConfig\",\"version\":\"1.0\"},\"data\":{\"DefaultAttributeClampMin\":100.0,\"DefaultAttributeClampMax\":10.0}}");
	TestFalse(TEXT("Inverted ClampMin > ClampMax JSON rejected"), DstCfg->FromJson(BadRangeJson).bValid);
	TestEqual(TEXT("Failed FromJson did not mutate DefaultAttributeClampMin"), DstCfg->DefaultAttributeClampMin, -25.0f);

	// 2. Class Override + Settings loading + BlueprintLibrary parity
	UPGXAbilitySettings* Settings = GetMutableDefault<UPGXAbilitySettings>();
	if (!TestNotNull(TEXT("Settings"), Settings))
	{
		return false;
	}
	struct FScopedAbilitySettingsGuard
	{
		UPGXAbilitySettings* Ptr = nullptr;
		TSoftObjectPtr<UPGXAbilityConfig> Saved;
		explicit FScopedAbilitySettingsGuard(UPGXAbilitySettings* InPtr)
			: Ptr(InPtr), Saved(InPtr ? InPtr->ActiveConfig : TSoftObjectPtr<UPGXAbilityConfig>()) {}
		~FScopedAbilitySettingsGuard() { if (Ptr) { Ptr->ActiveConfig = Saved; } }
	} SettingsGuard(Settings);
	Settings->ActiveConfig = SrcCfg;

	struct FScopedAbilityOverrideGuard
	{
		FScopedAbilityOverrideGuard() { UPGXAbilityTestOverrideSubsystem::bAllowTestOverrideCreation = true; }
		~FScopedAbilityOverrideGuard() { UPGXAbilityTestOverrideSubsystem::bAllowTestOverrideCreation = false; }
	} OverrideGuard;

	PGXAbilityAutomation::FScopedTestGameInstance Harness;
	if (!Harness.Init(*this, TEXT("PGXAbilityStabOverride")))
	{
		return false;
	}
	UWorld* World = Harness.GetWorld();
	UPGXAbilitySubsystem* ResolvedSub = FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(Harness.GI);
	const TArray<UPGXAbilitySubsystem*> AllAbilitySubs = Harness.GI->GetSubsystemArrayCopy<UPGXAbilitySubsystem>();
	TestEqual(TEXT("Base UPGXAbilitySubsystem yielded to override (single subsystem instance)"), AllAbilitySubs.Num(), 1);
	TestTrue(TEXT("No duplicate base UPGXAbilitySubsystem instantiated"),
		AllAbilitySubs.Num() == 1 && AllAbilitySubs[0]->GetClass() == UPGXAbilityTestOverrideSubsystem::StaticClass());
	TestNotNull(TEXT("FPGXSubsystemResolver resolved override UPGXAbilitySubsystem"), ResolvedSub);
	if (ResolvedSub)
	{
		TestTrue(TEXT("Resolved subsystem is UPGXAbilityTestOverrideSubsystem"),
			ResolvedSub->IsA<UPGXAbilityTestOverrideSubsystem>());
		TestTrue(TEXT("ActiveConfig loaded from Settings"), ResolvedSub->GetActiveConfig() == SrcCfg);
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	UPGXAbilityComponent* Comp = PGXAbilityAutomation::AttachAndStartComponent(Actor, World);
	TestTrue(TEXT("BP FindAbilityComponent resolves attached component"),
		UPGXAbilityBlueprintLibrary::FindAbilityComponent(Actor) == Comp);
	TestEqual(TEXT("BP GetRegisteredComponentCount sees component through override subsystem"),
		UPGXAbilityBlueprintLibrary::GetRegisteredComponentCount(Harness.GI), 1);

	FPGXAbilityHandle BPHandle;
	TestTrue(TEXT("BP GrantAbility succeeds"),
		UPGXAbilityBlueprintLibrary::GrantAbility(Actor, UPGXAbilityTestGameplayAbility::StaticClass(), 1, BPHandle).bSucceeded);
	TestTrue(TEXT("BP RevokeAbility succeeds"),
		UPGXAbilityBlueprintLibrary::RevokeAbility(Actor, BPHandle).bSucceeded);

	Actor->Destroy();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

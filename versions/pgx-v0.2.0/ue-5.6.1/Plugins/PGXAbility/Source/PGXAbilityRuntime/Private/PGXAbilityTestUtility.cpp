// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXAbilityTestUtility.h"

#if !UE_BUILD_SHIPPING

#include "AbilitySystemComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "NativeGameplayTags.h"
#include "PGXAbilityComponent.h"
#include "PGXAbilityFacade.h"
#include "PGXAbilityRuntime.h"
#include "PGXAbilitySettings.h"
#include "PGXAbilitySubsystem.h"
#include "PGXAttributeFacade.h"
#include "PGXEffectFacade.h"
#include "Tests/PGXAbilityTestTypes.h"
#include "Utils/FPGXSubsystemResolver.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_PGX_Ability_Test_Identity, "PGX.Ability.Test.Identity");

UPGXAbilitySubsystem* UPGXAbilityTestUtility::GetSubsystem(const UObject* WorldContextObject)
{
	if (!WorldContextObject || !GEngine)
	{
		return nullptr;
	}
	const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	return FPGXSubsystemResolver::GetGISubsystem<UPGXAbilitySubsystem>(World);
}

void UPGXAbilityTestUtility::RecordResult(TArray<FString>& OutIssues, const FString& TestName, bool bPassed, const FString& Details)
{
	const FString Suffix = Details.IsEmpty() ? FString() : FString::Printf(TEXT(" (%s)"), *Details);
	const FString Tag = bPassed ? TEXT("[PASS]") : TEXT("[FAIL]");
	OutIssues.Add(FString::Printf(TEXT("%s %s%s"), *Tag, *TestName, *Suffix));
	if (bPassed)
	{
		UE_LOG(LogPGXAbility, Log, TEXT("[PGX Ability Test] PASS: %s%s"), *TestName, *Suffix);
	}
	else
	{
		UE_LOG(LogPGXAbility, Warning, TEXT("[PGX Ability Test] FAIL: %s%s"), *TestName, *Suffix);
	}
}

bool UPGXAbilityTestUtility::SubsystemInitializeTest(const UObject* WorldContextObject, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	UPGXAbilitySubsystem* Sub = GetSubsystem(WorldContextObject);
	if (!IsValid(Sub))
	{
		RecordResult(OutIssues, TEXT("Subsystem.Accessible"), false, TEXT("UPGXAbilitySubsystem not reachable from world context"));
		return false;
	}

	RecordResult(OutIssues, TEXT("Subsystem.Accessible"), true,
		FString::Printf(TEXT("components=%d"), Sub->GetRegisteredComponentCount()));
	return true;
}

bool UPGXAbilityTestUtility::ComponentLifecycleTest(const UObject* WorldContextObject, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	UPGXAbilitySubsystem* Sub = GetSubsystem(WorldContextObject);
	UWorld* World = IsValid(Sub) ? Sub->GetWorld() : nullptr;
	if (!IsValid(World))
	{
		RecordResult(OutIssues, TEXT("ComponentLifecycle.Setup"), false, TEXT("World unavailable"));
		return false;
	}

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	const int32 BaselineCount = Sub->GetRegisteredComponentCount();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* TestActor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	if (!IsValid(TestActor))
	{
		RecordResult(OutIssues, TEXT("ComponentLifecycle.SpawnActor"), false, TEXT("SpawnActor returned null"));
		return false;
	}
	AssertPass(TEXT("ComponentLifecycle.SpawnActor"), true);

	UPGXAbilityComponent* Component = NewObject<UPGXAbilityComponent>(TestActor);
	Component->RegisterComponent();
	TestActor->AddInstanceComponent(Component);
	Component->RegisterAllComponentTickFunctions(true);
	if (TestActor->HasActorBegunPlay())
	{
		Component->RegisterComponentWithWorld(World);
	}
	Component->BeginPlay();

	AssertPass(TEXT("ComponentLifecycle.ASCReady"), Component->IsAbilitySystemReady());
	AssertPass(TEXT("ComponentLifecycle.RegisteredWithSubsystem"),
		Sub->GetRegisteredComponentCount() == BaselineCount + 1,
		FString::Printf(TEXT("count=%d expected %d"), Sub->GetRegisteredComponentCount(), BaselineCount + 1));

	Component->EndPlay(EEndPlayReason::Destroyed);

	AssertPass(TEXT("ComponentLifecycle.UnregisteredFromSubsystem"),
		Sub->GetRegisteredComponentCount() == BaselineCount,
		FString::Printf(TEXT("count=%d expected %d"), Sub->GetRegisteredComponentCount(), BaselineCount));

	TestActor->Destroy();
	return bAllPassed;
}

bool UPGXAbilityTestUtility::FacadeResolutionTest(const UObject* WorldContextObject, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	UPGXAbilitySubsystem* Sub = GetSubsystem(WorldContextObject);
	UWorld* World = IsValid(Sub) ? Sub->GetWorld() : nullptr;
	if (!IsValid(World))
	{
		RecordResult(OutIssues, TEXT("FacadeResolution.Setup"), false, TEXT("World unavailable"));
		return false;
	}

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* TestActor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	if (!IsValid(TestActor))
	{
		RecordResult(OutIssues, TEXT("FacadeResolution.SpawnActor"), false, TEXT("SpawnActor returned null"));
		return false;
	}

	UPGXAbilityComponent* Component = NewObject<UPGXAbilityComponent>(TestActor);
	Component->RegisterComponent();
	TestActor->AddInstanceComponent(Component);
	Component->BeginPlay();

	UPGXAbilityFacade* AbilityFacade = Component->GetAbilityFacade();
	UPGXAttributeFacade* AttributeFacade = Component->GetAttributeFacade();
	UPGXEffectFacade* EffectFacade = Component->GetEffectFacade();

	AssertPass(TEXT("FacadeResolution.AbilityFacadeValid"), IsValid(AbilityFacade));
	AssertPass(TEXT("FacadeResolution.AttributeFacadeValid"), IsValid(AttributeFacade));
	AssertPass(TEXT("FacadeResolution.EffectFacadeValid"), IsValid(EffectFacade));
	AssertPass(TEXT("FacadeResolution.Stable"), Component->GetAbilityFacade() == AbilityFacade);

	Component->EndPlay(EEndPlayReason::Destroyed);
	AssertPass(TEXT("FacadeResolution.ClearedAfterEndPlay"), Component->GetAbilityFacade() == nullptr);
	TestActor->Destroy();

	return bAllPassed;
}

bool UPGXAbilityTestUtility::ConfigResolutionTest(const UObject* WorldContextObject, TArray<FString>& OutIssues)
{
	OutIssues.Empty();
	(void)WorldContextObject;

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	const UPGXAbilitySettings* Settings = GetDefault<UPGXAbilitySettings>();
	AssertPass(TEXT("Config.SettingsAccessible"), Settings != nullptr);
	if (!Settings)
	{
		return false;
	}

	AssertPass(TEXT("Config.ActiveConfigAccessor"), true,
		FString::Printf(TEXT("IsNull=%d"), Settings->ActiveConfig.IsNull() ? 1 : 0));
	AssertPass(TEXT("Config.VerboseConfigFlagReadable"), true,
		Settings->bVerboseConfigResolution ? TEXT("true") : TEXT("false"));
	AssertPass(TEXT("Config.CategoryName"), Settings->GetCategoryName() == TEXT("PGX"), Settings->GetCategoryName().ToString());

	return bAllPassed;
}

bool UPGXAbilityTestUtility::AbilityGrantRevokeTest(const UObject* WorldContextObject, TArray<FString>& OutIssues)
{
	OutIssues.Empty();

	UPGXAbilitySubsystem* Sub = GetSubsystem(WorldContextObject);
	UWorld* World = IsValid(Sub) ? Sub->GetWorld() : nullptr;
	if (!IsValid(World))
	{
		RecordResult(OutIssues, TEXT("GrantRevoke.Setup"), false, TEXT("World unavailable"));
		return false;
	}

	bool bAllPassed = true;
	auto AssertPass = [&](const FString& Name, bool bPassed, const FString& Details = TEXT(""))
	{
		RecordResult(OutIssues, Name, bPassed, Details);
		if (!bPassed) bAllPassed = false;
	};

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* TestActor = World->SpawnActor<AActor>(AActor::StaticClass(), Params);
	if (!IsValid(TestActor))
	{
		RecordResult(OutIssues, TEXT("GrantRevoke.SpawnActor"), false, TEXT("SpawnActor returned null"));
		return false;
	}

	UPGXAbilityComponent* Component = NewObject<UPGXAbilityComponent>(TestActor);
	Component->RegisterComponent();
	TestActor->AddInstanceComponent(Component);
	Component->BeginPlay();

	UPGXAbilityFacade* Facade = Component->GetAbilityFacade();
	if (!IsValid(Facade))
	{
		TestActor->Destroy();
		RecordResult(OutIssues, TEXT("GrantRevoke.Facade"), false, TEXT("AbilityFacade unavailable"));
		return false;
	}

	// 1. Grant with null class -> InvalidInput.
	{
		FPGXAbilityHandle OutHandle;
		const FPGXAbilityResult R = Facade->GrantAbility(nullptr, 1, OutHandle);
		AssertPass(TEXT("GrantRevoke.NullRejected"),
			!R.bSucceeded && R.Code == EPGXAbilityResultCode::InvalidInput && !OutHandle.IsValid());
	}

	// 2. Grant dedicated test ability without mutating engine CDOs or manually initializing ActorInfo.
	FPGXAbilityHandle GrantedHandle;
	const FGameplayTag TestTag = TAG_PGX_Ability_Test_Identity.GetTag();
	{
		const FPGXAbilityResult R = Facade->GrantAbilityWithTag(
			UPGXAbilityTestGameplayAbility::StaticClass(), 1, TestTag, GrantedHandle);
		AssertPass(TEXT("GrantRevoke.GrantSucceeds"), R.bSucceeded && GrantedHandle.IsValid()
			&& GrantedHandle.AbilityTag == TestTag,
			FString::Printf(TEXT("succeeded=%d valid=%d"), R.bSucceeded, GrantedHandle.IsValid()));
	}

	// 3. Re-grant/query/snapshot/activate/cancel all use the resolved tag identity.
	{
		FPGXAbilityHandle SecondHandle;
		const FPGXAbilityResult R = Facade->GrantAbilityWithTag(
			UPGXAbilityTestGameplayAbility::StaticClass(), 1, TestTag, SecondHandle);
		AssertPass(TEXT("GrantRevoke.RegrantIsIdempotent"), !R.bSucceeded
			&& R.Code == EPGXAbilityResultCode::AlreadyGranted
			&& SecondHandle.SpecHandle == GrantedHandle.SpecHandle);
		AssertPass(TEXT("GrantRevoke.QueryByAssetTag"), Facade->IsAbilityGranted(TestTag));
		const TArray<FPGXAbilitySnapshot> Snapshots = Facade->GetGrantedAbilities();
		AssertPass(TEXT("GrantRevoke.FirstTagSnapshot"), Snapshots.Num() == 1
			&& Snapshots[0].Handle.AbilityTag == TestTag);
		const FPGXAbilityResult ActivateResult = Facade->ActivateAbilityByTag(TestTag);
		AssertPass(TEXT("GrantRevoke.ActivateByAssetTag"), ActivateResult.bSucceeded);
		AssertPass(TEXT("GrantRevoke.CooldownQueryByAssetTag"),
			FMath::IsNearlyZero(Facade->GetCooldownRemaining(TestTag)));
		AssertPass(TEXT("GrantRevoke.CancelByHandle"), Facade->CancelAbility(GrantedHandle).bSucceeded);
	}

	// 4. Revoke valid handle -> Success.
	{
		const FPGXAbilityResult R = Facade->RevokeAbility(GrantedHandle);
		AssertPass(TEXT("GrantRevoke.RevokeSucceeds"), R.bSucceeded);
	}

	// 5. Revoke unknown and already-revoked handles -> InvalidInput / NotFound.
	{
		FPGXAbilityHandle FakeInvalid;
		const FPGXAbilityResult InvalidRes = Facade->RevokeAbility(FakeInvalid);
		AssertPass(TEXT("GrantRevoke.RevokeInvalidHandle"),
			!InvalidRes.bSucceeded && InvalidRes.Code == EPGXAbilityResultCode::InvalidInput);

		const FPGXAbilityResult AlreadyRevokedRes = Facade->RevokeAbility(GrantedHandle);
		AssertPass(TEXT("GrantRevoke.RevokeAlreadyRevoked"),
			!AlreadyRevokedRes.bSucceeded && AlreadyRevokedRes.Code == EPGXAbilityResultCode::NotFound);
	}

	Component->EndPlay(EEndPlayReason::Destroyed);
	TestActor->Destroy();
	return bAllPassed;
}

bool UPGXAbilityTestUtility::RunAllTests(const UObject* WorldContextObject, TArray<FString>& OutIssues)
{
	OutIssues.Empty();
	bool bAllPassed = true;
	auto RunStep = [&](bool(*Fn)(const UObject*, TArray<FString>&))
	{
		TArray<FString> StepIssues;
		if (!Fn(WorldContextObject, StepIssues))
		{
			bAllPassed = false;
		}
		OutIssues.Append(StepIssues);
	};

	RunStep(&UPGXAbilityTestUtility::SubsystemInitializeTest);
	RunStep(&UPGXAbilityTestUtility::ComponentLifecycleTest);
	RunStep(&UPGXAbilityTestUtility::FacadeResolutionTest);
	RunStep(&UPGXAbilityTestUtility::ConfigResolutionTest);
	RunStep(&UPGXAbilityTestUtility::AbilityGrantRevokeTest);
	return bAllPassed;
}

#else // UE_BUILD_SHIPPING

UPGXAbilitySubsystem* UPGXAbilityTestUtility::GetSubsystem(const UObject*) { return nullptr; }
void UPGXAbilityTestUtility::RecordResult(TArray<FString>&, const FString&, bool, const FString&) {}
bool UPGXAbilityTestUtility::SubsystemInitializeTest(const UObject*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXAbilityTestUtility::ComponentLifecycleTest(const UObject*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXAbilityTestUtility::FacadeResolutionTest(const UObject*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXAbilityTestUtility::ConfigResolutionTest(const UObject*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXAbilityTestUtility::AbilityGrantRevokeTest(const UObject*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }
bool UPGXAbilityTestUtility::RunAllTests(const UObject*, TArray<FString>& OutIssues) { OutIssues.Empty(); return false; }

#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXAbilityAssetTagsFacadeAutomationTest,
	"PGX.Ability.AssetTagsFacade", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPGXAbilityAssetTagsFacadeAutomationTest::RunTest(const FString& Parameters)
{
	if (!GEngine)
	{
		AddError(TEXT("Ability AssetTags automation requires GEngine."));
		return false;
	}

	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Ability AssetTags transient GameInstance"), GameInstance))
	{
		return false;
	}

	GameInstance->AddToRoot();
	GameInstance->InitializeStandalone(TEXT("PGXAbilityAssetTagsAutomationWorld"));
	UWorld* const OwnedWorld = GameInstance->GetWorld();
	TArray<FString> Issues;
	const bool bPassed = UPGXAbilityTestUtility::AbilityGrantRevokeTest(GameInstance, Issues);
	for (const FString& Issue : Issues)
	{
		AddInfo(Issue);
	}
	TestTrue(TEXT("Ability facade uses AssetTag across grant/query/activate/cancel/snapshot/cooldown"), bPassed);
	{
		const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
		GameInstance->Shutdown();
		GameInstance->RemoveFromRoot();
	}
	bool bStillRegistered = false;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		bStillRegistered |= (Context.World() == OwnedWorld);
	}
	TestFalse(TEXT("Ability AssetTags test releases its standalone world context"), bStillRegistered);
	return bPassed && !HasAnyErrors();
}
#endif


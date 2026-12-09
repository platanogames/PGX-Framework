// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Testing/PGXStandaloneWorldCleanup.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformFileManager.h"
#include "Logging/Renderers/PGXLogGenericRenderer.h"
#include "Messages/PGXMessage.h"
#include "Messages/PGXMessageSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Observability/PGXCoreObservability.h"
#include "Path/PGXPathResolver.h"
#include "Subsystems/PGXCoreTaggedRegistrySubsystem.h"
#include "Subsystems/PGXLogSubsystem.h"

namespace PGXCoreStabilizationTestsInternal
{
	class FScopedCoreTestContext
	{
	public:
		FScopedCoreTestContext()
		{
			if (!GEngine)
			{
				return;
			}

			GameInstance = NewObject<UGameInstance>(GEngine, UGameInstance::StaticClass(), NAME_None, RF_Transient);
			if (!GameInstance)
			{
				return;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone();

			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (World)
			{
				World->SetGameInstance(GameInstance);
			}
		}

		~FScopedCoreTestContext()
		{
			if (World)
			{
				World->SetGameInstance(nullptr);
				World->DestroyWorld(false);
				World = nullptr;
			}
			if (GameInstance)
			{
				const PGX::Testing::FScopedStandaloneWorldCleanup StandaloneWorldCleanup(GameInstance);
				GameInstance->Shutdown();
				GameInstance->RemoveFromRoot();
				GameInstance = nullptr;
			}
		}

		bool IsValid() const { return World != nullptr && GameInstance != nullptr; }
		UGameInstance* GetGameInstance() const { return GameInstance; }
		UWorld* GetWorld() const { return World; }

	private:
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCore_PathResolverSafetyTest,
	"PGX.Core.Stabilization.PathResolverTraversalAndReadOnlyValidate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCore_PathResolverSafetyTest::RunTest(const FString& /*Parameters*/)
{
	FPGXPathContext Ctx;
	Ctx.Strategy = EPGXPathStrategy::NamedSlot;
	Ctx.BaseDirectory = TEXT("../../OutsideRoot/PGXTest");
	Ctx.ExplicitSlotName = TEXT("..\\..\\escape:slot");
	Ctx.FileExtension = TEXT(".sav");

	const FString Resolved = FPGXPathResolver::ResolvePath(Ctx);
	TestTrue(TEXT("Resolved path remains strictly inside GetPlatformBasePath()"),
		FPGXPathResolver::IsPathUnderPlatformBase(Resolved));
	TestFalse(TEXT("Resolved path contains no parent-traversal segments"),
		Resolved.Contains(TEXT("..")));

	const FString EscapedPath = FPaths::Combine(FPGXPathResolver::GetPlatformBasePath(), TEXT(".."), TEXT("PGXOutsideProbe"), TEXT("file.sav"));
	TestFalse(TEXT("ValidatePath rejects path escaping PlatformBasePath"),
		FPGXPathResolver::ValidatePath(EscapedPath));

	const FString NonExistentDir = FPaths::Combine(FPGXPathResolver::GetPlatformBasePath(), TEXT("PGXValidateNoSideEffectProbe_9F3A"));
	const FString ProbeFile = FPaths::Combine(NonExistentDir, TEXT("probe.dat"));
	TestTrue(TEXT("ValidatePath accepts confined path whose ancestor exists"),
		FPGXPathResolver::ValidatePath(ProbeFile));
	TestFalse(TEXT("ValidatePath does not create directories on disk"),
		FPlatformFileManager::Get().GetPlatformFile().DirectoryExists(*NonExistentDir));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCore_ObservabilityJsonValidationTest,
	"PGX.Core.Stabilization.ObservabilityEnvelopeValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCore_ObservabilityJsonValidationTest::RunTest(const FString& /*Parameters*/)
{
	UObject* ProbeObject = GetMutableDefault<UGameInstance>();
	const FPGXJsonValue ValidEnvelope = PGXCoreObservability::MakeJsonEnvelope(ProbeObject, FName(TEXT("1.0")));
	TestFalse(TEXT("MakeJsonEnvelope returns non-empty JSON"), ValidEnvelope.IsEmpty());
	TestTrue(TEXT("ValidateJsonEnvelope accepts canonical MakeJsonEnvelope output"),
		PGXCoreObservability::ValidateJsonEnvelope(ValidEnvelope).bValid);

	FPGXJsonValue Malformed;
	Malformed.JsonString = TEXT("{not valid json");
	TestFalse(TEXT("ValidateJsonEnvelope rejects malformed JSON"),
		PGXCoreObservability::ValidateJsonEnvelope(Malformed).bValid);

	FPGXJsonValue MissingSchema;
	MissingSchema.JsonString = TEXT("{\"data\":{}}");
	TestFalse(TEXT("ValidateJsonEnvelope rejects missing schema envelope"),
		PGXCoreObservability::ValidateJsonEnvelope(MissingSchema).bValid);

	FPGXJsonValue MissingData;
	MissingData.JsonString = TEXT("{\"schema\":{\"type\":\"Test\",\"version\":\"1.0\"}}");
	TestFalse(TEXT("ValidateJsonEnvelope rejects missing data envelope"),
		PGXCoreObservability::ValidateJsonEnvelope(MissingData).bValid);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCore_LogSubsystemGenericRendererTest,
	"PGX.Core.Stabilization.LogSubsystemGenericRenderer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCore_LogSubsystemGenericRendererTest::RunTest(const FString& /*Parameters*/)
{
	PGXCoreStabilizationTestsInternal::FScopedCoreTestContext Ctx;
	if (!TestTrue(TEXT("Test context initialized"), Ctx.IsValid()))
	{
		return false;
	}

	UPGXLogSubsystem* LogSub = Ctx.GetGameInstance()->GetSubsystem<UPGXLogSubsystem>();
	if (!TestNotNull(TEXT("UPGXLogSubsystem resolved"), LogSub))
	{
		return false;
	}

	UPGXLogDomainRendererBase* Renderer = LogSub->GetGenericRenderer();
	TestNotNull(TEXT("GetGenericRenderer returns non-null renderer"), Renderer);
	if (Renderer)
	{
		TestTrue(TEXT("GetGenericRenderer returns concrete UPGXLogGenericRenderer"),
			Renderer->IsA<UPGXLogGenericRenderer>());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCore_MessageSubsystemCycleCapTest,
	"PGX.Core.Stabilization.MessageSubsystemCycleBreak",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCore_MessageSubsystemCycleCapTest::RunTest(const FString& /*Parameters*/)
{
	PGXCoreStabilizationTestsInternal::FScopedCoreTestContext Ctx;
	if (!TestTrue(TEXT("Test context initialized"), Ctx.IsValid()))
	{
		return false;
	}

	UPGXMessageSubsystem* MsgSub = Ctx.GetGameInstance()->GetSubsystem<UPGXMessageSubsystem>();
	if (!TestNotNull(TEXT("UPGXMessageSubsystem resolved"), MsgSub))
	{
		return false;
	}

	const FGameplayTag ChannelA = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Message.Debug")), false);
	const FGameplayTag ChannelB = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.Message.System.Startup")), false);
	if (!ChannelA.IsValid() || !ChannelB.IsValid())
	{
		AddInfo(TEXT("Skipping cycle test because required base message tags are not loaded."));
		return true;
	}

	int32 CountA = 0;
	int32 CountB = 0;

	FPGXMessageListenerHandle HandleA = MsgSub->RegisterListener<FPGXMessage>(
		ChannelA,
		[MsgSub, ChannelB, &CountA](FGameplayTag, const FPGXMessage&)
		{
			++CountA;
			FPGXMessage Reply;
			Reply.MessageTag = ChannelB;
			MsgSub->BroadcastMessage<FPGXMessage>(ChannelB, Reply);
		});

	FPGXMessageListenerHandle HandleB = MsgSub->RegisterListener<FPGXMessage>(
		ChannelB,
		[MsgSub, ChannelA, &CountB](FGameplayTag, const FPGXMessage&)
		{
			++CountB;
			FPGXMessage Reply;
			Reply.MessageTag = ChannelA;
			MsgSub->BroadcastMessage<FPGXMessage>(ChannelA, Reply);
		});

	AddExpectedError(TEXT("Broadcast drain cap reached"), EAutomationExpectedErrorFlags::Contains, 1);

	FPGXMessage Seed;
	Seed.MessageTag = ChannelA;
	MsgSub->BroadcastMessage<FPGXMessage>(ChannelA, Seed);

	MsgSub->UnregisterListener(HandleA);
	MsgSub->UnregisterListener(HandleB);

	TestTrue(TEXT("Ping-pong cycle executed at least once"), CountA > 0 && CountB > 0);
	TestTrue(TEXT("Ping-pong cycle terminated under hard drain cap"), (CountA + CountB) <= 600);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCore_TaggedRegistryPruneTest,
	"PGX.Core.Stabilization.TaggedRegistryPruneStale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCore_TaggedRegistryPruneTest::RunTest(const FString& /*Parameters*/)
{
	PGXCoreStabilizationTestsInternal::FScopedCoreTestContext Ctx;
	if (!TestTrue(TEXT("Test context initialized"), Ctx.IsValid()))
	{
		return false;
	}

	UPGXCoreTaggedRegistrySubsystem* RegSub = Ctx.GetGameInstance()->GetSubsystem<UPGXCoreTaggedRegistrySubsystem>();
	if (!TestNotNull(TEXT("UPGXCoreTaggedRegistrySubsystem resolved"), RegSub))
	{
		return false;
	}

	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(TEXT("PGX.System.State.Ready")), false);
	if (!Tag.IsValid())
	{
		AddInfo(TEXT("Skipping TaggedRegistry test because PGX.System.State.Ready tag is not loaded."));
		return true;
	}

	UObject* LiveObj = NewObject<UGameInstance>(GetTransientPackage(), NAME_None, RF_Transient);
	RegSub->RegisterEntryByTag(Tag, LiveObj);
	TestEqual(TEXT("Registry has 1 live entry"), RegSub->GetCount(), 1);
	RegSub->UnregisterEntry(LiveObj);
	TestEqual(TEXT("Registry has 0 entries after UnregisterEntry"), RegSub->GetCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPGXCore_StandaloneWorldReleasedTest,
	"PGX.Core.Stabilization.StandaloneWorldReleased",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPGXCore_StandaloneWorldReleasedTest::RunTest(const FString& /*Parameters*/)
{
	UWorld* StandaloneWorld = nullptr;
	{
		PGXCoreStabilizationTestsInternal::FScopedCoreTestContext Ctx;
		if (!TestTrue(TEXT("Core test context initialized"), Ctx.IsValid()))
		{
			return false;
		}
		StandaloneWorld = Ctx.GetGameInstance()->GetWorld();
		if (!TestNotNull(TEXT("Core fixture owns a standalone world"), StandaloneWorld))
		{
			return false;
		}
	}

	bool bStillRegistered = false;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		bStillRegistered |= (Context.World() == StandaloneWorld);
	}
	TestFalse(TEXT("Core fixture releases its standalone world context"), bStillRegistered);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS

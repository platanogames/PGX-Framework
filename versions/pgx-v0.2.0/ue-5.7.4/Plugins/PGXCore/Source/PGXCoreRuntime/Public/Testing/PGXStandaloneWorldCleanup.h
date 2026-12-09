// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

namespace PGX::Testing
{
    /** For *test-owned* InitializeStandalone() game instances only. Capture the
     * world before Shutdown() loses it. Release it after teardown assertions.
     * The fixture still owns the lifetime/root of its own game instance. */
    class FScopedStandaloneWorldCleanup final
    {
    public:
        explicit FScopedStandaloneWorldCleanup(UGameInstance* Instance)
        {
            UWorld* const Candidate = Instance ? Instance->GetWorld() : nullptr;
            const FWorldContext* Context = Candidate && GEngine
                ? GEngine->GetWorldContextFromWorld(Candidate) : nullptr;
            if (Context && Context->WorldType == EWorldType::Game && Context->OwningGameInstance == Instance)
            {
                OwnedWorld = Candidate;
            }
        }

        ~FScopedStandaloneWorldCleanup()
        {
            if (UWorld* World = OwnedWorld.Get())
            {
                if (GEngine && GEngine->GetWorldContextFromWorld(World))
                {
                    GEngine->DestroyWorldContext(World);
                }
                World->DestroyWorld(false);
            }
        }

        FScopedStandaloneWorldCleanup(const FScopedStandaloneWorldCleanup&) = delete;
        FScopedStandaloneWorldCleanup& operator=(const FScopedStandaloneWorldCleanup&) = delete;

    private:
        TWeakObjectPtr<UWorld> OwnedWorld;
    };
}
#endif

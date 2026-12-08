// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "PGXInteractionTypes.h"

namespace PGXInteractionInternal
{
    // Private candidate filter used before facing, visibility or ranking.
    // Origin and range were validated by the caller; a bad target is rejected
    // without measuring a distance or assigning a transform in the engine.
    bool TryMeasureCandidate(const FVector& Origin, const FVector& TargetLocation,
        double EffectiveRangeSq, double& OutDistanceSq, EPGXInteractionResultCode& OutFailCode);
}

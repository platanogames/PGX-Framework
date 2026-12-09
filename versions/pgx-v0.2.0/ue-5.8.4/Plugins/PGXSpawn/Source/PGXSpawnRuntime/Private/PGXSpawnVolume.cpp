// Copyright PGX Framework. All Rights Reserved.

#include "PGXSpawnVolume.h"

#include "Components/BoxComponent.h"

APGXSpawnVolume::APGXSpawnVolume()
{
	VolumeBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("VolumeBounds"));
	VolumeBounds->InitBoxExtent(FVector(500.0f, 500.0f, 200.0f));
	VolumeBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(VolumeBounds);
}

FVector APGXSpawnVolume::GetRandomPointInVolume() const
{
	if (!IsValid(VolumeBounds))
	{
		return GetActorLocation();
	}

	const FVector LocalExtent = VolumeBounds->GetUnscaledBoxExtent();
	const FVector LocalPoint = FMath::RandPointInBox(FBox(-LocalExtent, LocalExtent));
	return VolumeBounds->GetComponentTransform().TransformPosition(LocalPoint);
}

bool APGXSpawnVolume::IsLocationInsideVolume(const FVector& WorldLocation) const
{
	if (!IsValid(VolumeBounds) || WorldLocation.ContainsNaN())
	{
		return false;
	}

	const FVector LocalPoint = VolumeBounds->GetComponentTransform().InverseTransformPosition(WorldLocation);
	const FVector LocalExtent = VolumeBounds->GetUnscaledBoxExtent();
	return FMath::Abs(LocalPoint.X) <= LocalExtent.X + KINDA_SMALL_NUMBER
		&& FMath::Abs(LocalPoint.Y) <= LocalExtent.Y + KINDA_SMALL_NUMBER
		&& FMath::Abs(LocalPoint.Z) <= LocalExtent.Z + KINDA_SMALL_NUMBER;
}

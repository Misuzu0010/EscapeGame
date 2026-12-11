#include "AI/Spawning/EscapeWorldZoneSubsystem.h"

#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"

void UEscapeWorldZoneSubsystem::Deinitialize()
{
	RegisteredZones.Reset();
	ClearActiveCheckpoint();
	Super::Deinitialize();
}

void UEscapeWorldZoneSubsystem::RegisterZone(AActor* ZoneActor, EEscapeWorldZoneType ZoneType)
{
	PruneInvalidZones();
	if (!IsValid(ZoneActor))
	{
		return;
	}

	for (FRegisteredZoneEntry& Entry : RegisteredZones)
	{
		if (Entry.ZoneActor.Get() == ZoneActor)
		{
			Entry.ZoneType = ZoneType;
			return;
		}
	}

	FRegisteredZoneEntry NewEntry;
	NewEntry.ZoneActor = ZoneActor;
	NewEntry.ZoneType = ZoneType;
	RegisteredZones.Add(NewEntry);
}

void UEscapeWorldZoneSubsystem::UnregisterZone(AActor* ZoneActor)
{
	RegisteredZones.RemoveAll([ZoneActor](const FRegisteredZoneEntry& Entry)
	{
		return !Entry.ZoneActor.IsValid() || Entry.ZoneActor.Get() == ZoneActor;
	});
}

bool UEscapeWorldZoneSubsystem::IsLocationInSafeZone(const FVector& WorldLocation) const
{
	for (const FRegisteredZoneEntry& Entry : RegisteredZones)
	{
		if (Entry.ZoneType != EEscapeWorldZoneType::SafeZone)
		{
			continue;
		}

		const AActor* ZoneActor = Entry.ZoneActor.Get();
		if (IsValid(ZoneActor) && IsLocationInsideZoneActor(ZoneActor, WorldLocation))
		{
			return true;
		}
	}
	return false;
}

bool UEscapeWorldZoneSubsystem::IsActorInSafeZone(const AActor* Actor) const
{
	return IsValid(Actor) && IsLocationInSafeZone(Actor->GetActorLocation());
}

bool UEscapeWorldZoneSubsystem::IsLocationExcludedFromFreeRoamSpawn(const FVector& WorldLocation) const
{
	for (const FRegisteredZoneEntry& Entry : RegisteredZones)
	{
		if (Entry.ZoneType != EEscapeWorldZoneType::SafeZone &&
			Entry.ZoneType != EEscapeWorldZoneType::BossArenaExclusion)
		{
			continue;
		}

		const AActor* ZoneActor = Entry.ZoneActor.Get();
		if (IsValid(ZoneActor) && IsLocationInsideZoneActor(ZoneActor, WorldLocation))
		{
			return true;
		}
	}
	return false;
}

bool UEscapeWorldZoneSubsystem::SetActiveCheckpoint(
	const FTransform& CheckpointTransform,
	FGameplayTag LocationTag,
	int32 Priority,
	bool bForceOverride)
{
	if (bHasActiveCheckpoint && !bForceOverride && Priority < ActiveCheckpointPriority)
	{
		return false;
	}

	ActiveCheckpointTransform = CheckpointTransform;
	ActiveCheckpointLocationTag = LocationTag;
	ActiveCheckpointPriority = Priority;
	bHasActiveCheckpoint = true;
	return true;
}

bool UEscapeWorldZoneSubsystem::GetActiveCheckpoint(FTransform& OutTransform) const
{
	if (!bHasActiveCheckpoint)
	{
		return false;
	}

	OutTransform = ActiveCheckpointTransform;
	return true;
}

void UEscapeWorldZoneSubsystem::ClearActiveCheckpoint()
{
	bHasActiveCheckpoint = false;
	ActiveCheckpointTransform = FTransform::Identity;
	ActiveCheckpointLocationTag = FGameplayTag();
	ActiveCheckpointPriority = TNumericLimits<int32>::Lowest();
}

bool UEscapeWorldZoneSubsystem::IsLocationInsideZoneActor(const AActor* ZoneActor, const FVector& WorldLocation)
{
	if (!IsValid(ZoneActor))
	{
		return false;
	}

	TInlineComponentArray<UBoxComponent*> BoxComponents;
	ZoneActor->GetComponents<UBoxComponent>(BoxComponents);
	if (BoxComponents.Num() > 0)
	{
		for (const UBoxComponent* BoxComp : BoxComponents)
		{
			if (!IsValid(BoxComp))
			{
				continue;
			}

			const FVector LocalPoint = BoxComp->GetComponentTransform().InverseTransformPosition(WorldLocation);
			const FVector UnscaledExtent = BoxComp->GetUnscaledBoxExtent();
			if (FMath::Abs(LocalPoint.X) <= UnscaledExtent.X &&
				FMath::Abs(LocalPoint.Y) <= UnscaledExtent.Y &&
				FMath::Abs(LocalPoint.Z) <= UnscaledExtent.Z)
			{
				return true;
			}
		}
		return false;
	}

	const FBox Bounds = ZoneActor->GetComponentsBoundingBox(true);
	return Bounds.IsValid && Bounds.IsInsideOrOn(WorldLocation);
}

void UEscapeWorldZoneSubsystem::PruneInvalidZones()
{
	RegisteredZones.RemoveAll([](const FRegisteredZoneEntry& Entry)
	{
		return !Entry.ZoneActor.IsValid();
	});
}

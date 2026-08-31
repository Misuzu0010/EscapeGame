#include "Combat/Debug/CombatDebugSubsystem.h"

#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"

UCombatDebugSubsystem::UCombatDebugSubsystem()
{
}

void UCombatDebugSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			PerformanceTimerHandle,
			this,
			&UCombatDebugSubsystem::SamplePerformance,
			0.25f,
			true);
	}
}

void UCombatDebugSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PerformanceTimerHandle);
	}

	RecentEvents.Reset();
	Super::Deinitialize();
}

void UCombatDebugSubsystem::RecordCombatEvent(const FString& EventName, AActor* SourceActor, AActor* TargetActor)
{
	if (EventName.IsEmpty())
	{
		return;
	}

	FCombatDebugEvent Event;
	Event.TimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	Event.EventName = EventName;
	Event.SourceName = GetNameSafe(SourceActor);
	Event.TargetName = GetNameSafe(TargetActor);
	RecentEvents.Add(Event);
	if (RecentEvents.Num() > MaxRecentEventCount)
	{
		RecentEvents.RemoveAt(0, RecentEvents.Num() - MaxRecentEventCount, false);
	}
}

void UCombatDebugSubsystem::ClearEvents()
{
	RecentEvents.Reset();
}

void UCombatDebugSubsystem::UpdateEncounterState(const FString& PhaseName, int32 WaveIndex, int32 ActiveActorCount)
{
	PerformanceSnapshot.EncounterPhase = PhaseName;
	PerformanceSnapshot.EncounterWaveIndex = WaveIndex;
	PerformanceSnapshot.ActiveEncounterActorCount = FMath::Max(0, ActiveActorCount);
}

void UCombatDebugSubsystem::SamplePerformance()
{
	const float DeltaSeconds = FApp::GetDeltaTime();
	PerformanceSnapshot.FrameTimeMs = DeltaSeconds > SMALL_NUMBER ? DeltaSeconds * 1000.f : 0.f;
	PerformanceSnapshot.FPS = PerformanceSnapshot.FrameTimeMs > SMALL_NUMBER
		? 1000.f / PerformanceSnapshot.FrameTimeMs
		: 0.f;
	PerformanceSnapshot.RecentEventCount = RecentEvents.Num();

	int32 ASCCount = 0;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->FindComponentByClass<UEscapeAbilitySystemComponent>())
			{
				++ASCCount;
			}
		}
	}
	PerformanceSnapshot.AbilitySystemComponentCount = ASCCount;
	PruneInvalidEvents();
}

void UCombatDebugSubsystem::PruneInvalidEvents()
{
	if (RecentEvents.Num() > MaxRecentEventCount)
	{
		RecentEvents.SetNum(MaxRecentEventCount, false);
	}
}

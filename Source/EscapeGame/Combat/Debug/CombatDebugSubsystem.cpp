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
		// 调试快照以 4 Hz 更新，避免可视化工具本身制造明显性能开销。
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
	// 保留最近事件并从头部裁剪旧记录，使内存占用具有固定上限。
	RecentEvents.Add(Event);
	if (RecentEvents.Num() > MaxRecentEventCount)
	{
		RecentEvents.RemoveAt(0, RecentEvents.Num() - MaxRecentEventCount, EAllowShrinking::No);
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
	// 此处展示最近一帧的近似值；正式性能结论应使用 Benchmark 或 Unreal Insights。
	const float DeltaSeconds = FApp::GetDeltaTime();
	PerformanceSnapshot.FrameTimeMs = DeltaSeconds > SMALL_NUMBER ? DeltaSeconds * 1000.f : 0.f;
	PerformanceSnapshot.FPS = PerformanceSnapshot.FrameTimeMs > SMALL_NUMBER
		? 1000.f / PerformanceSnapshot.FrameTimeMs
		: 0.f;
	PerformanceSnapshot.RecentEventCount = RecentEvents.Num();

	// 全世界遍历只在低频调试采样中执行，不进入正式战斗的逐帧热路径。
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
		RecentEvents.SetNum(MaxRecentEventCount, EAllowShrinking::No);
	}
}

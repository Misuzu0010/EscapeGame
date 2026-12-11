#include "AI/Spawning/FreeRoamEnemySpawner.h"

#include "AI/AICharacter_1.h"
#include "AI/Spawning/EscapeWorldZoneSubsystem.h"
#include "Combat/Loot/EnemyLootDropComponent.h"
#include "Combat/Loot/LootTableAsset.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

AFreeRoamEnemySpawner::AFreeRoamEnemySpawner()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);
}

void AFreeRoamEnemySpawner::BeginPlay()
{
	Super::BeginPlay();

	if (bSpawnOnBeginPlay)
	{
		ScheduleNextCheckTimer(true);
	}
}

void AFreeRoamEnemySpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SpawnerCheckTimerHandle);
	}
	SpawnerCheckTimerHandle.Invalidate();

	for (const TWeakObjectPtr<AAICharacter_1>& EnemyPtr : ActiveEnemies)
	{
		if (AAICharacter_1* Enemy = EnemyPtr.Get(true))
		{
			UnbindEnemyDelegates(Enemy);
		}
	}
	ActiveEnemies.Reset();
	PendingRespawnReadyTimes.Reset();

	Super::EndPlay(EndPlayReason);
}

int32 AFreeRoamEnemySpawner::GetActiveEnemyCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AAICharacter_1>& EnemyPtr : ActiveEnemies)
	{
		if (EnemyPtr.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

void AFreeRoamEnemySpawner::EvaluateSpawnerTick()
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !EnemyClass)
	{
		return;
	}

	ActiveEnemies.RemoveAll([](const TWeakObjectPtr<AAICharacter_1>& Entry)
	{
		return !Entry.IsValid();
	});

	const double NowSeconds = World->GetTimeSeconds();
	PendingRespawnReadyTimes.RemoveAll([NowSeconds](const double ReadyTime)
	{
		return NowSeconds >= ReadyTime;
	});

	const int32 OccupiedSlots = ActiveEnemies.Num() + PendingRespawnReadyTimes.Num();
	const int32 MissingCount = FMath::Max(0, MaxAliveCount) - OccupiedSlots;
	if (MissingCount <= 0)
	{
		ResetSamplingBackoff();
		return;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!IsValid(NavSys))
	{
		HandleSamplingFailure(TEXT("世界缺少有效 UNavigationSystemV1 / NavMesh"));
		return;
	}

	const UEscapeWorldZoneSubsystem* ZoneSubsystem = World->GetSubsystem<UEscapeWorldZoneSubsystem>();
	constexpr int32 MaxSampleAttempts = 12;
	int32 SpawnedThisCycle = 0;

	for (int32 SlotIdx = 0; SlotIdx < MissingCount; ++SlotIdx)
	{
		bool bFoundValidLocation = false;
		FVector ChosenLocation = FVector::ZeroVector;

		for (int32 Attempt = 0; Attempt < MaxSampleAttempts; ++Attempt)
		{
			FNavLocation NavResult;
			if (!NavSys->GetRandomReachablePointInRadius(GetActorLocation(), SpawnRadius, NavResult))
			{
				continue;
			}

			if (ZoneSubsystem && ZoneSubsystem->IsLocationExcludedFromFreeRoamSpawn(NavResult.Location))
			{
				continue;
			}

			if (!IsFarEnoughFromAllPlayers(NavResult.Location))
			{
				continue;
			}

			ChosenLocation = NavResult.Location + FVector(0.0f, 0.0f, 96.0f);
			bFoundValidLocation = true;
			break;
		}

		if (bFoundValidLocation)
		{
			if (AAICharacter_1* SpawnedEnemy = SpawnManagedEnemyAt(ChosenLocation))
			{
				ActiveEnemies.Add(SpawnedEnemy);
				++SpawnedThisCycle;
			}
		}
	}

	if (SpawnedThisCycle > 0)
	{
		ResetSamplingBackoff();
	}
	else
	{
		HandleSamplingFailure(TEXT("12 次导航采样均未能找到满足安全区/禁刷区与玩家距离约束的合法刷怪点"));
	}
}

AAICharacter_1* AFreeRoamEnemySpawner::SpawnManagedEnemyAt(const FVector& SpawnLocation)
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !EnemyClass)
	{
		return nullptr;
	}

	const FRotator SpawnRotation(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
	const FTransform SpawnTransform(SpawnRotation, SpawnLocation, FVector::OneVector);

	AAICharacter_1* DeferredEnemy = World->SpawnActorDeferred<AAICharacter_1>(
		EnemyClass,
		SpawnTransform,
		this,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!IsValid(DeferredEnemy))
	{
		return nullptr;
	}

	// 在 FinishSpawning（BeginPlay）之前完成所有配置注入，确保 GAS 倍率与归位原点一次到位。
	if (EnemyTypeTag.IsValid())
	{
		DeferredEnemy->EnemyTypeTag = EnemyTypeTag;
	}
	DeferredEnemy->SetHomeLocation(GetActorLocation());
	DeferredEnemy->SoftLeashRadius = SoftLeashRadius;
	DeferredEnemy->AggroRadiusOverride = AggroRadiusOverride;
	DeferredEnemy->HealthScaleMultiplier = HealthScaleMultiplier;
	DeferredEnemy->AttackPowerScaleMultiplier = AttackPowerScaleMultiplier;

	if (IsValid(OverrideLootTable))
	{
		UEnemyLootDropComponent* LootComp = DeferredEnemy->FindComponentByClass<UEnemyLootDropComponent>();
		if (!IsValid(LootComp))
		{
			LootComp = NewObject<UEnemyLootDropComponent>(DeferredEnemy, TEXT("SpawnerLootDropComponent"));
			if (IsValid(LootComp))
			{
				DeferredEnemy->AddInstanceComponent(LootComp);
				LootComp->RegisterComponent();
			}
		}
		if (IsValid(LootComp))
		{
			LootComp->LootTable = OverrideLootTable;
		}
	}

	UGameplayStatics::FinishSpawningActor(DeferredEnemy, SpawnTransform);

	DeferredEnemy->OnEnemyDefeated.AddUniqueDynamic(this, &AFreeRoamEnemySpawner::HandleSpawnedEnemyDefeated);
	DeferredEnemy->OnDestroyed.AddUniqueDynamic(this, &AFreeRoamEnemySpawner::HandleSpawnedEnemyDestroyed);
	return DeferredEnemy;
}

bool AFreeRoamEnemySpawner::IsFarEnoughFromAllPlayers(const FVector& CandidateLocation) const
{
	if (MinPlayerDistance <= 0.0f)
	{
		return true;
	}

	const UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return true;
	}

	const float MinDistSq = FMath::Square(MinPlayerDistance);
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
		if (IsValid(PlayerPawn) && FVector::DistSquared(CandidateLocation, PlayerPawn->GetActorLocation()) < MinDistSq)
		{
			return false;
		}
	}
	return true;
}

void AFreeRoamEnemySpawner::ScheduleNextCheckTimer(const bool bUseInitialJitter)
{
	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}

	const float BaseInterval = bInBackoffMode ? FMath::Max(1.0f, BackoffIntervalSeconds) : FMath::Max(0.5f, CheckIntervalSeconds);
	const float IntervalWithJitter = BaseInterval + FMath::FRandRange(0.0f, 0.75f);
	const float FirstDelay = bUseInitialJitter ? FMath::FRandRange(0.25f, 0.75f) : IntervalWithJitter;

	World->GetTimerManager().SetTimer(
		SpawnerCheckTimerHandle,
		this,
		&AFreeRoamEnemySpawner::EvaluateSpawnerTick,
		IntervalWithJitter,
		true,
		FirstDelay);
}

void AFreeRoamEnemySpawner::HandleSamplingFailure(const TCHAR* ReasonText)
{
	++ConsecutiveSampleFailures;
	if (ConsecutiveSampleFailures >= 3 && !bInBackoffMode)
	{
		bInBackoffMode = true;
		ScheduleNextCheckTimer(false);
		if (!bHasLoggedBackoffWarning)
		{
			bHasLoggedBackoffWarning = true;
			UE_LOG(LogTemp, Warning,
				TEXT("[FreeRoamEnemySpawner] %s 连续 %d 周期采样失败（%s），已自动退避至 %.1fs 检查周期。"),
				*GetName(),
				ConsecutiveSampleFailures,
				ReasonText,
				BackoffIntervalSeconds);
		}
	}
}

void AFreeRoamEnemySpawner::ResetSamplingBackoff()
{
	const bool bWasInBackoff = bInBackoffMode;
	ConsecutiveSampleFailures = 0;
	bInBackoffMode = false;
	bHasLoggedBackoffWarning = false;
	if (bWasInBackoff)
	{
		ScheduleNextCheckTimer(false);
	}
}

void AFreeRoamEnemySpawner::HandleSpawnedEnemyDefeated(AAICharacter_1* DefeatedEnemy, FGameplayTag DefeatedEnemyTypeTag)
{
	UnbindEnemyDelegates(DefeatedEnemy);
	ActiveEnemies.RemoveAll([DefeatedEnemy](const TWeakObjectPtr<AAICharacter_1>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == DefeatedEnemy;
	});

	if (RespawnCooldownSeconds > 0.0f)
	{
		if (const UWorld* World = GetWorld())
		{
			PendingRespawnReadyTimes.Add(World->GetTimeSeconds() + RespawnCooldownSeconds);
		}
	}
}

void AFreeRoamEnemySpawner::HandleSpawnedEnemyDestroyed(AActor* DestroyedActor)
{
	AAICharacter_1* Enemy = Cast<AAICharacter_1>(DestroyedActor);
	UnbindEnemyDelegates(Enemy);
	ActiveEnemies.RemoveAll([DestroyedActor](const TWeakObjectPtr<AAICharacter_1>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == DestroyedActor;
	});
	// 非致死销毁不写入 PendingRespawnReadyTimes，允许下个检查周期立即补刷。
}

void AFreeRoamEnemySpawner::UnbindEnemyDelegates(AAICharacter_1* Enemy)
{
	if (IsValid(Enemy))
	{
		Enemy->OnEnemyDefeated.RemoveDynamic(this, &AFreeRoamEnemySpawner::HandleSpawnedEnemyDefeated);
		Enemy->OnDestroyed.RemoveDynamic(this, &AFreeRoamEnemySpawner::HandleSpawnedEnemyDestroyed);
	}
}

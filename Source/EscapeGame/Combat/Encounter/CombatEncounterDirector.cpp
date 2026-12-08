#include "Combat/Encounter/CombatEncounterDirector.h"

#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AbilitySystemInterface.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Abilities/GameplayAbility.h"
#include "Core/EscapeGameplayTags.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

UCombatEncounterDirector::UCombatEncounterDirector()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCombatEncounterDirector::BeginPlay()
{
	Super::BeginPlay();
	// 遭遇进度计时器改为在 StartEncounter 时按需启动，避免未开战关卡常驻轮询。
}

void UCombatEncounterDirector::StartProgressMonitoring()
{
	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(ProgressTimerHandle))
		{
			World->GetTimerManager().SetTimer(
				ProgressTimerHandle,
				this,
				&UCombatEncounterDirector::CheckEncounterProgress,
				0.25f,
				true);
		}
	}
}

void UCombatEncounterDirector::StopProgressMonitoring()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ProgressTimerHandle);
	}
}

void UCombatEncounterDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SyncPlayerEncounterCombatThreat(false);
	StopProgressMonitoring();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
		World->GetTimerManager().ClearTimer(BossPhase3TransitionTimerHandle);
	}
	bWaveSpawningInProgress = false;
	NextWaveSpawnIndex = 0;

	Super::EndPlay(EndPlayReason);
}

void UCombatEncounterDirector::StartEncounter()
{
	ResetEncounter();
	CurrentWaveIndex = INDEX_NONE;
	bBossPhase3Triggered = false;
	SetPhase(ECombatEncounterPhase::Phase1_Waves);
	StartProgressMonitoring();
	StartNextWave();
}

void UCombatEncounterDirector::ResetEncounter()
{
	StopProgressMonitoring();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
		World->GetTimerManager().ClearTimer(BossPhase3TransitionTimerHandle);
	}
	bWaveSpawningInProgress = false;
	NextWaveSpawnIndex = 0;

	ClearSpawnedActors();
	BossActor = nullptr;
	bBossBrainPausedForTransition = false;
	CurrentWaveIndex = INDEX_NONE;
	bBossPhase3Triggered = false;
	SetPhase(ECombatEncounterPhase::Completed);
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(TEXT("Completed"), INDEX_NONE, 0);
		}
	}
#endif
}

void UCombatEncounterDirector::StartNextWave()
{
	if (CurrentPhase != ECombatEncounterPhase::Phase1_Waves)
	{
		// 非小怪阶段不允许继续推进波次，防止计时器或外部调用重复生成。
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
	}

	++CurrentWaveIndex;
	if (!WaveDefinitions.IsValidIndex(CurrentWaveIndex))
	{
		// 所有配置波次结束后直接进入 Boss 生成流程。
		SpawnBoss();
		return;
	}

	// 上一波已经确认清场，只清空追踪数组；死亡对象的销毁由角色死亡流程负责。
	SpawnedWaveActors.Reset();
	NextWaveSpawnIndex = 0;
	bWaveSpawningInProgress = false;

	// 先广播新波次，使 UI 和调试工具可在实际生成前重置显示。
	OnWaveChanged.Broadcast(CurrentWaveIndex);

#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(TEXT("Phase1_Waves"), CurrentWaveIndex, SpawnedWaveActors.Num());
		}
	}
#endif
	SpawnCurrentWave();
}

void UCombatEncounterDirector::SpawnCurrentWave()
{
	if (!GetWorld() || !WaveDefinitions.IsValidIndex(CurrentWaveIndex))
	{
		// World 或索引失效时无法安全读取配置和生成 Actor。
		return;
	}

	const FCombatWaveDefinition& Wave = WaveDefinitions[CurrentWaveIndex];
	if (!Wave.EnemyClass || Wave.SpawnCount <= 0 || Wave.SpawnTransforms.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Encounter 波次配置无效：WaveIndex=%d。"), CurrentWaveIndex);
		return;
	}

	NextWaveSpawnIndex = 0;
	bWaveSpawningInProgress = true;

	if (Wave.SpawnInterval <= 0.f)
	{
		// 非正间隔保持原有同帧生成行为，但仍通过单个生成入口统一更新状态。
		while (bWaveSpawningInProgress)
		{
			SpawnNextWaveActor();
		}
	}
	else
	{
		// 分时生成首个敌人立即出现，后续每次计时只生成一个敌人。
		SpawnNextWaveActor();
		if (bWaveSpawningInProgress)
		{
			GetWorld()->GetTimerManager().SetTimer(
				WaveSpawnTimerHandle,
				this,
				&UCombatEncounterDirector::SpawnNextWaveActor,
				Wave.SpawnInterval,
				true);
		}
	}
}

void UCombatEncounterDirector::SpawnNextWaveActor()
{
	UWorld* World = GetWorld();
	if (!World || !WaveDefinitions.IsValidIndex(CurrentWaveIndex))
	{
		bWaveSpawningInProgress = false;
		if (World)
		{
			World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
		}
		return;
	}

	const FCombatWaveDefinition& Wave = WaveDefinitions[CurrentWaveIndex];
	if (!Wave.EnemyClass || Wave.SpawnCount <= 0 || Wave.SpawnTransforms.Num() == 0 ||
		NextWaveSpawnIndex >= Wave.SpawnCount)
	{
		bWaveSpawningInProgress = false;
		World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
		return;
	}

	const FTransform& SpawnTransform = Wave.SpawnTransforms[NextWaveSpawnIndex % Wave.SpawnTransforms.Num()];
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	// 只追踪成功生成的 Actor，后续存活统计不会包含生成失败的空槽位。
	if (AActor* SpawnedActor = World->SpawnActor<AActor>(Wave.EnemyClass, SpawnTransform, SpawnParameters))
	{
		SpawnedWaveActors.Add(SpawnedActor);
	}
	++NextWaveSpawnIndex;

	if (NextWaveSpawnIndex >= Wave.SpawnCount)
	{
		bWaveSpawningInProgress = false;
		World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
	}

#if !UE_BUILD_SHIPPING
	if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
	{
		DebugSubsystem->UpdateEncounterState(TEXT("Phase1_Waves"), CurrentWaveIndex, SpawnedWaveActors.Num());
	}
#endif
}

void UCombatEncounterDirector::CheckEncounterProgress()
{
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(
				UEnum::GetValueAsString(CurrentPhase),
				CurrentWaveIndex,
				CountAliveWaveActors() + (IsValid(BossActor) ? 1 : 0));
		}
	}
#endif

	if (CurrentPhase == ECombatEncounterPhase::Phase1_Waves &&
		!bWaveSpawningInProgress && !HasAliveWaveActors())
	{
		StartNextWave();
		return;
	}

	if (CurrentPhase == ECombatEncounterPhase::Phase2_Boss && IsValid(BossActor))
	{
		// Director 只依赖标准 GAS 接口，不依赖具体 Boss 类；接口先返回基类 ASC，再校验为项目 ASC。
		const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor);
		const UEscapeAbilitySystemComponent* ASC = AbilityInterface
			? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
			: nullptr;
		// 从项目 ASC 查询项目 AttributeSet，读取 Boss 的实际 GAS Health，而不是旧生命组件。
		const UEscapeAttributeSet* Attributes = ASC
			? ASC->GetSet<UEscapeAttributeSet>()
			: nullptr;

		if (Attributes && Attributes->GetHealth() <= 0.f)
		{
			SetPhase(ECombatEncounterPhase::Completed);
		}
		// 处决与转阶段锁持有双方动画和 AI；延后转阶段，避免无敌与 Brain 恢复交叉覆盖。
		else if (Attributes && !ASC->IsExecutionLocked() &&
			!ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition) &&
			Attributes->GetMaxHealth() > 0.f &&
			Attributes->GetHealth() / Attributes->GetMaxHealth() <= BossPhase3HealthThreshold)
		{
			EnterBossPhase3();
		}
	}
	else if (CurrentPhase == ECombatEncounterPhase::Phase3_BossEnraged)
	{
		if (!IsValid(BossActor))
		{
			// Boss 被销毁等同于本次 Demo 遭遇结束；当前枚举没有单独的失败终态。
			SetPhase(ECombatEncounterPhase::Completed);
		}
		else if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
		{
			const UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent());
			const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
			if (Attributes && Attributes->GetHealth() <= 0.f)
			{
				SetPhase(ECombatEncounterPhase::Completed);
			}
		}
	}
}

void UCombatEncounterDirector::SpawnBoss()
{
	if (!GetWorld() || !BossClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("Encounter Boss 生成失败：BossClass 或 World 无效。"));
		SetPhase(ECombatEncounterPhase::Completed);
		return;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	BossActor = GetWorld()->SpawnActor<AActor>(BossClass, BossSpawnTransform, SpawnParameters);
	if (!BossActor)
	{
		SetPhase(ECombatEncounterPhase::Completed);
		return;
	}
	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::Boss_Phase_2);
		}
	}
	if (APawn* BossPawn = Cast<APawn>(BossActor))
	{
		// Blackboard 切换行为树分支；暂停 Brain 和停止移动可避免过渡期间继续决策或追击。
		if (AAIController* AIController = Cast<AAIController>(BossPawn->GetController()))
		{
			if (UBlackboardComponent* Blackboard = AIController->GetBlackboardComponent())
			{
				Blackboard->SetValueAsBool(TEXT("bBossPhase3"), false);
			}
		}
	}

	SetPhase(ECombatEncounterPhase::Phase2_Boss);
}

void UCombatEncounterDirector::EnterBossPhase3()
{
	if (bBossPhase3Triggered || !IsValid(BossActor))
	{
		return;
	}

	bBossPhase3Triggered = true;
	if (APawn* BossPawn = Cast<APawn>(BossActor))
	{
		if (UBossTacticalBrainComponent* BossBrain = BossPawn->FindComponentByClass<UBossTacticalBrainComponent>())
		{
			BossBrain->NotifyExternalPhaseTransition(3, true);
		}
		if (AAIController* AIController = Cast<AAIController>(BossPawn->GetController()))
		{
			if (UBlackboardComponent* Blackboard = AIController->GetBlackboardComponent())
			{
				Blackboard->SetValueAsBool(TEXT("bBossPhase3"), true);
			}
			if (AIController->GetBrainComponent())
			{
				AIController->GetBrainComponent()->PauseLogic(TEXT("Boss phase transition"));
				bBossBrainPausedForTransition = true;
			}
			AIController->StopMovement();
		}
	}
	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			// 过渡标签负责无敌/霸体，阶段标签供 Ability 与 AI 条件查询。
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::Boss_Phase_2);
			ASC->AddLooseGameplayTag(EscapeGameplayTags::Boss_Phase_3);

			// 阶段三只追加配置中的新 Ability；阶段二已有 Ability 保留不变。
			for (const TSubclassOf<UGameplayAbility>& AbilityClass : Phase3BossAbilities)
			{
				if (AbilityClass)
				{
					ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, BossActor));
				}
			}
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			BossPhase3TransitionTimerHandle,
			this,
			&UCombatEncounterDirector::FinishBossPhase3Transition,
			FMath::Max(0.f, Phase3TransitionInvulnerabilityDuration),
			false);
#if !UE_BUILD_SHIPPING
		// 一次性计时器在过渡时长结束后移除无敌并恢复 Boss Brain。
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->RecordCombatEvent(TEXT("BossPhase3Transition"), BossActor, nullptr);
		}
#endif
	}
	OnBossPhaseTransition.Broadcast(BossActor);
	SetPhase(ECombatEncounterPhase::Phase3_BossEnraged);
}

void UCombatEncounterDirector::FinishBossPhase3Transition()
{
	if (!IsValid(BossActor))
	{
		return;
	}

	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			if (!bKeepPhase3SuperArmor)
			{
				ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
			}
		}
	}

	if (bBossBrainPausedForTransition)
	{
		if (APawn* BossPawn = Cast<APawn>(BossActor))
		{
			if (AAIController* AIController = Cast<AAIController>(BossPawn->GetController()))
			{
			if (AIController->GetBrainComponent())
			{
					AIController->GetBrainComponent()->ResumeLogic(TEXT("Boss phase transition complete"));
				}
			}
		}
		bBossBrainPausedForTransition = false;
	}
}

void UCombatEncounterDirector::SetPhase(ECombatEncounterPhase NewPhase)
{
	if (CurrentPhase == NewPhase)
	{
		return;
	}
	if (NewPhase != ECombatEncounterPhase::Phase1_Waves)
	{
		// 离开波次阶段时立即停止分时生成，避免旧计时器跨阶段回调。
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(WaveSpawnTimerHandle);
		}
		bWaveSpawningInProgress = false;
	}

	CurrentPhase = NewPhase;
	if (NewPhase == ECombatEncounterPhase::Completed)
	{
		// 遭遇进入终态后立即停止进度轮询计时器。
		StopProgressMonitoring();
	}
	const bool bThreatActive =
		NewPhase == ECombatEncounterPhase::Phase1_Waves ||
		NewPhase == ECombatEncounterPhase::Phase2_Boss ||
		NewPhase == ECombatEncounterPhase::Phase3_BossEnraged;
	SyncPlayerEncounterCombatThreat(bThreatActive);
	OnPhaseChanged.Broadcast(NewPhase);
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(
				UEnum::GetValueAsString(NewPhase),
				CurrentWaveIndex,
				CountAliveWaveActors() + (IsWaveActorAlive(BossActor) ? 1 : 0));
		}
	}
#endif
}

bool UCombatEncounterDirector::HasAliveWaveActors() const
{
	for (const TObjectPtr<AActor>& Actor : SpawnedWaveActors)
	{
		if (IsWaveActorAlive(Actor))
		{
			return true;
		}
	}
	return false;
}

bool UCombatEncounterDirector::IsWaveActorAlive(AActor* Actor) const
{
	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
	{
		return false;
	}

	const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(Actor);
	const UAbilitySystemComponent* ASC = AbilityInterface
		? AbilityInterface->GetAbilitySystemComponent()
		: nullptr;
	if (!ASC)
	{
		return true;
	}
	if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return false;
	}
	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	return !Attributes || Attributes->GetHealth() > 0.f;
}

int32 UCombatEncounterDirector::CountAliveWaveActors() const
{
	// 当前规模按 0.25 秒轮询数组成本可控；若扩展到高数量常驻实体，可改为死亡事件维护计数器。
	int32 AliveCount = 0;
	for (const TObjectPtr<AActor>& Actor : SpawnedWaveActors)
	{
		if (IsWaveActorAlive(Actor))
		{
			++AliveCount;
		}
	}
	return AliveCount;
}

void UCombatEncounterDirector::ClearSpawnedActors()
{
	// ResetEncounter 明确拥有清场语义，因此统一销毁仍由本 Director 持有的生成对象。
	for (TObjectPtr<AActor>& Actor : SpawnedWaveActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	SpawnedWaveActors.Reset();

	if (IsValid(BossActor))
	{
		BossActor->Destroy();
	}
}

void UCombatEncounterDirector::SyncPlayerEncounterCombatThreat(bool bThreatActive)
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!IsValid(PlayerPawn))
	{
		return;
	}
	if (UCombatActionArbiterComponent* Arbiter = PlayerPawn->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		Arbiter->SetExternalCombatThreatActive(bThreatActive);
	}
}

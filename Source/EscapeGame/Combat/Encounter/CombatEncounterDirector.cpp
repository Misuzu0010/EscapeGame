#include "Combat/Encounter/CombatEncounterDirector.h"

#include "AI/AICharacter_1.h"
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
#include "Kismet/GameplayStatics.h"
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
	// StartEncounter 前置清场不向外广播 OnEncounterReset，避免误触发外层控制器关雾墙。
	ResetEncounterInternal(false);
	CurrentWaveIndex = INDEX_NONE;
	bBossPhase3Triggered = false;

	// 无前置小怪波次时直入 Boss 战，避免无效闪播 Phase1_Waves。
	if (WaveDefinitions.IsEmpty())
	{
		StartProgressMonitoring();
		SpawnBoss();
		return;
	}

	SetPhase(ECombatEncounterPhase::Phase1_Waves);
	StartProgressMonitoring();
	StartNextWave();
}

void UCombatEncounterDirector::ResetEncounter()
{
	ResetEncounterInternal(true);
}

void UCombatEncounterDirector::ResetEncounterInternal(const bool bBroadcastReset)
{
	if (bIsResettingEncounter)
	{
		return;
	}

	UWorld* World = GetWorld();
	const bool bHasActiveTimers = IsValid(World) && (
		World->GetTimerManager().IsTimerActive(ProgressTimerHandle) ||
		World->GetTimerManager().IsTimerActive(WaveSpawnTimerHandle) ||
		World->GetTimerManager().IsTimerActive(BossPhase3TransitionTimerHandle));
	const bool bAlreadyCleanCompleted =
		CurrentPhase == ECombatEncounterPhase::Completed &&
		!IsValid(BossActor) &&
		SpawnedWaveActors.IsEmpty() &&
		!bHasActiveTimers &&
		!bBossBrainPausedForTransition &&
		!bWaveSpawningInProgress &&
		!bBossPhase3Triggered;

	if (bBroadcastReset && bAlreadyCleanCompleted)
	{
		// 幂等保护：已经处于干净 Completed 态时直接返回，绝不重复广播 OnEncounterReset。
		return;
	}

	TGuardValue<bool> ResetGuard(bIsResettingEncounter, true);

	// 严格先稳定全部内部状态与计时器，最后再对外广播委托，杜绝重入观测到半清理态。
	StopProgressMonitoring();
	if (IsValid(World))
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
	SyncPlayerEncounterCombatThreat(false);
	SetPhase(ECombatEncounterPhase::Completed);

#if !UE_BUILD_SHIPPING
	if (IsValid(World))
	{
		if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
		{
			DebugSubsystem->UpdateEncounterState(TEXT("Completed"), INDEX_NONE, 0);
		}
	}
#endif

	if (bBroadcastReset && OnEncounterReset.IsBound())
	{
		OnEncounterReset.Broadcast();
	}
}

bool UCombatEncounterDirector::IsBossPhase3TransitionActive() const
{
	const UWorld* World = GetWorld();
	const bool bTimerActive = IsValid(World) && World->GetTimerManager().IsTimerActive(BossPhase3TransitionTimerHandle);
	return bTimerActive || bBossBrainPausedForTransition;
}

bool UCombatEncounterDirector::IsBossTrulyDefeated(AActor* InBoss) const
{
	if (!IsValid(InBoss))
	{
		return false;
	}

	if (const AAICharacter_1* BossAIChar = Cast<AAICharacter_1>(InBoss))
	{
		if (BossAIChar->IsDeathHandled())
		{
			return true;
		}
	}

	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(InBoss))
	{
		if (const UAbilitySystemComponent* ASC = AbilityInterface->GetAbilitySystemComponent())
		{
			if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
			{
				return true;
			}
			if (const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>())
			{
				if (Attributes->GetHealth() <= 0.f)
				{
					return true;
				}
			}
		}
	}

	return false;
}

void UCombatEncounterDirector::CompleteBossDefeat()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BossPhase3TransitionTimerHandle);
	}
	if (IsValid(BossActor))
	{
		if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
		{
			if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
			{
				if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition))
				{
					ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
				}
			}
		}
		if (UBossTacticalBrainComponent* BossBrain = BossActor->FindComponentByClass<UBossTacticalBrainComponent>())
		{
			BossBrain->FinishExternalPhaseTransition(false);
		}
	}
	bBossBrainPausedForTransition = false;
	StopProgressMonitoring();
	SyncPlayerEncounterCombatThreat(false);

	AActor* DefeatedBoss = BossActor;
	if (OnBossDefeated.IsBound())
	{
		OnBossDefeated.Broadcast(DefeatedBoss);
	}
	SetPhase(ECombatEncounterPhase::Completed);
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

	if (CurrentPhase == ECombatEncounterPhase::Phase2_Boss)
	{
		if (!IsValid(BossActor))
		{
			// 非致死异常销毁：重置遭遇并允许重开，绝不误判 Boss 胜利。
			ResetEncounter();
			return;
		}

		if (IsBossTrulyDefeated(BossActor))
		{
			CompleteBossDefeat();
			return;
		}

		// Director 只依赖标准 GAS 接口，不依赖具体 Boss 类；接口先返回基类 ASC，再校验为项目 ASC。
		const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor);
		const UEscapeAbilitySystemComponent* ASC = AbilityInterface
			? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
			: nullptr;
		const UEscapeAttributeSet* Attributes = ASC
			? ASC->GetSet<UEscapeAttributeSet>()
			: nullptr;

		// 处决、转阶段锁以及倒地/破势/眩晕/可处决硬控期间延后转阶段，防止吼叫蒙太奇打断倒地状态引发硬控异常。
		const UCombatActionArbiterComponent* BossArbiter = BossActor->FindComponentByClass<UCombatActionArbiterComponent>();
		const bool bBossHardControlledOrLocked =
			(BossArbiter && BossArbiter->IsHardControlledOrDead()) ||
			(ASC && (ASC->IsExecutionLocked() ||
				ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition) ||
				ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown) ||
				ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun) ||
				ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak) ||
				ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Parried) ||
				ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable)));
		if (Attributes && ASC && !bBossHardControlledOrLocked &&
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
			// 转阶段计时器或三阶段期间 Boss 发生非致死异常销毁：清理全部计时器并走重置通路降雾墙允许重开。
			ResetEncounter();
			return;
		}

		if (IsBossTrulyDefeated(BossActor))
		{
			CompleteBossDefeat();
			return;
		}
	}
}

void UCombatEncounterDirector::SpawnBoss()
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !BossClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("Encounter Boss 生成失败：BossClass 或 World 无效。"));
		SetPhase(ECombatEncounterPhase::Completed);
		return;
	}

	// 采用 SpawnActorDeferred，在 Boss 执行 BeginPlay 前注入类型标签、全盆地索敌半径与外部唯一三阶段控制权。
	AActor* DeferredBoss = World->SpawnActorDeferred<AActor>(
		BossClass,
		BossSpawnTransform,
		GetOwner(),
		nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!IsValid(DeferredBoss))
	{
		SetPhase(ECombatEncounterPhase::Completed);
		return;
	}

	if (AAICharacter_1* BossAIChar = Cast<AAICharacter_1>(DeferredBoss))
	{
		if (BossEnemyTypeTag.IsValid())
		{
			BossAIChar->EnemyTypeTag = BossEnemyTypeTag;
		}
		BossAIChar->AggroRadiusOverride = BossAggroRadiusOverride;
		BossAIChar->SoftLeashRadius = 0.0f;
	}
	if (UBossTacticalBrainComponent* BossBrain = DeferredBoss->FindComponentByClass<UBossTacticalBrainComponent>())
	{
		BossBrain->bAllowAutonomousPhase3 = false;
	}

	UGameplayStatics::FinishSpawningActor(DeferredBoss, BossSpawnTransform);
	BossActor = DeferredBoss;

	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::Boss_Phase_2);
		}
	}
	if (APawn* BossPawn = Cast<APawn>(BossActor))
	{
		if (AAIController* AIController = Cast<AAIController>(BossPawn->GetController()))
		{
			if (UBlackboardComponent* Blackboard = AIController->GetBlackboardComponent())
			{
				if (Blackboard->GetKeyID(TEXT("bBossPhase3")) != FBlackboard::InvalidKey)
				{
					Blackboard->SetValueAsBool(TEXT("bBossPhase3"), false);
				}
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
	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			// 先干净取消活跃主动攻击并加挂转阶段锁/无敌/霸体，防止旧攻击蒙太奇中断与转场期被破防打断。
			FGameplayTagContainer CombatCancelTags;
			CombatCancelTags.AddTag(EscapeGameplayTags::Ability_Combat);
			ASC->CancelAbilities(&CombatCancelTags);

			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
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
	if (CurrentPhase != ECombatEncounterPhase::Phase3_BossEnraged || !IsValid(BossActor) || IsBossTrulyDefeated(BossActor))
	{
		if (IsValid(BossActor))
		{
			if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
			{
				if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
				{
					if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition))
					{
						ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
					}
				}
			}
			if (UBossTacticalBrainComponent* BossBrain = BossActor->FindComponentByClass<UBossTacticalBrainComponent>())
			{
				BossBrain->FinishExternalPhaseTransition(false);
			}
		}
		bBossBrainPausedForTransition = false;
		return;
	}

	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(BossActor))
	{
		if (UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent()))
		{
			if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition))
			{
				ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
			}
			if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible))
			{
				ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			}
			if (!bKeepPhase3SuperArmor && ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_SuperArmor))
			{
				ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
			}
		}
	}

	if (UBossTacticalBrainComponent* BossBrain = BossActor->FindComponentByClass<UBossTacticalBrainComponent>())
	{
		// 复位 BossBrain 战术意图并平滑淡出残留转场吼叫蒙太奇，避免恢复 AI 移动后滑步吼叫。
		BossBrain->FinishExternalPhaseTransition(true);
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

#include "AI/Boss/BossTacticalBrainComponent.h"

#include "AI/Boss/BossCombatProfile.h"
#include "AIController.h"
#include "AbilitySystemInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Combat/Debug/CombatDebugSubsystem.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGame.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"

namespace
{
	constexpr float MaxCooldownElapsedSeconds = 3600.f;
	constexpr float BehindBossAngleThresholdDeg = 110.f;
}

UBossTacticalBrainComponent::UBossTacticalBrainComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UBossTacticalBrainComponent::OnRegister()
{
	Super::OnRegister();
	if (const UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		BindOwnerDelegates();
	}
}

void UBossTacticalBrainComponent::BeginPlay()
{
	Super::BeginPlay();
	BindOwnerDelegates();

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		if (CurrentPhase <= 2 && !ASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_2) &&
			!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_3))
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::Boss_Phase_2);
		}
	}
}

void UBossTacticalBrainComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutonomousPhase3TimerHandle);
	}
	if (bInAutonomousPhaseTransition)
	{
		bInAutonomousPhaseTransition = false;
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
		}
	}
	UnbindOwnerDelegates();
	Super::EndPlay(EndPlayReason);
}

void UBossTacticalBrainComponent::OnUnregister()
{
	UnbindOwnerDelegates();
	Super::OnUnregister();
}

void UBossTacticalBrainComponent::BindOwnerDelegates()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	CachedCharacter = Cast<ACharacter>(Owner);
	CachedArbiter = Owner->FindComponentByClass<UCombatActionArbiterComponent>();
	if (const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(Owner))
	{
		CachedASC = Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent());
	}
	if (!CachedASC.IsValid())
	{
		CachedASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>();
	}
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		CachedAttributes = const_cast<UEscapeAttributeSet*>(ASC->GetSet<UEscapeAttributeSet>());
	}

	if (UCombatActionArbiterComponent* Arbiter = CachedArbiter.Get())
	{
		Arbiter->OnPassivePreempted.AddUniqueDynamic(this, &UBossTacticalBrainComponent::HandleArbiterPassivePreempted);
		Arbiter->OnAdditiveHitReactionRequested.AddUniqueDynamic(this, &UBossTacticalBrainComponent::HandleAdditiveHitReactionRequested);
	}
	if (UEscapeAttributeSet* Attributes = CachedAttributes.Get())
	{
		Attributes->OnHealthChanged.AddUniqueDynamic(this, &UBossTacticalBrainComponent::HandleOwnerHealthChanged);
	}
}

void UBossTacticalBrainComponent::UnbindOwnerDelegates()
{
	if (UCombatActionArbiterComponent* Arbiter = CachedArbiter.Get())
	{
		Arbiter->OnPassivePreempted.RemoveDynamic(this, &UBossTacticalBrainComponent::HandleArbiterPassivePreempted);
		Arbiter->OnAdditiveHitReactionRequested.RemoveDynamic(this, &UBossTacticalBrainComponent::HandleAdditiveHitReactionRequested);
	}
	if (UEscapeAttributeSet* Attributes = CachedAttributes.Get())
	{
		Attributes->OnHealthChanged.RemoveDynamic(this, &UBossTacticalBrainComponent::HandleOwnerHealthChanged);
	}
}

void UBossTacticalBrainComponent::SetRandomSeed(int32 Seed)
{
	RandomStream.Initialize(Seed);
	bUseDeterministicStream = true;
}

float UBossTacticalBrainComponent::NextRandomFraction()
{
	return bUseDeterministicStream ? RandomStream.GetFraction() : FMath::FRand();
}

const FBossMoveDefinition* UBossTacticalBrainComponent::FindMoveDefinition(FName MoveId) const
{
	return CombatProfile ? CombatProfile->FindMoveById(MoveId) : nullptr;
}

const FBossMoveDefinition* UBossTacticalBrainComponent::GetPlannedMoveDefinition() const
{
	return FindMoveDefinition(GetPlannedMoveId());
}

float UBossTacticalBrainComponent::GetMoveElapsedSinceUse(FName MoveId) const
{
	if (const float* Found = MoveElapsedSinceUse.Find(MoveId))
	{
		return *Found;
	}
	return MaxCooldownElapsedSeconds;
}

float UBossTacticalBrainComponent::GetEffectiveMoveCooldown(const FBossMoveDefinition& Move) const
{
	float Cooldown = FMath::Max(0.f, Move.CooldownSeconds);
	if (CombatProfile && CurrentPhase >= 3)
	{
		Cooldown *= FMath::Clamp(CombatProfile->Phase3CooldownScale, 0.1f, 2.0f);
	}
	return Cooldown;
}

float UBossTacticalBrainComponent::ComputeSignedHorizontalAngleDeg(const AActor* BossActor, const AActor* TargetActor)
{
	if (!IsValid(BossActor) || !IsValid(TargetActor))
	{
		return 0.f;
	}

	const FVector Forward = BossActor->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = BossActor->GetActorRightVector().GetSafeNormal2D();
	const FVector ToTarget = (TargetActor->GetActorLocation() - BossActor->GetActorLocation()).GetSafeNormal2D();
	if (Forward.IsNearlyZero() || ToTarget.IsNearlyZero())
	{
		return 0.f;
	}

	const float ForwardDot = FMath::Clamp(FVector::DotProduct(Forward, ToTarget), -1.f, 1.f);
	const float RightDot = FVector::DotProduct(Right, ToTarget);
	const float AbsAngleDeg = FMath::RadiansToDegrees(FMath::Acos(ForwardDot));
	return RightDot >= 0.f ? AbsAngleDeg : -AbsAngleDeg;
}

bool UBossTacticalBrainComponent::DoesTargetMatchObservationTrigger(
	const AActor* BossActor,
	const AActor* TargetActor,
	EBossPlayerObservationTrigger Trigger,
	float AbsAngleDeg)
{
	if (!IsValid(TargetActor) || Trigger == EBossPlayerObservationTrigger::None)
	{
		return false;
	}

	if (Trigger == EBossPlayerObservationTrigger::PlayerBehindBoss)
	{
		return AbsAngleDeg >= BehindBossAngleThresholdDeg;
	}

	const UCombatActionArbiterComponent* TargetArbiter = TargetActor->FindComponentByClass<UCombatActionArbiterComponent>();
	const IAbilitySystemInterface* TargetASI = Cast<IAbilitySystemInterface>(TargetActor);
	const UAbilitySystemComponent* TargetASC = TargetASI ? TargetASI->GetAbilitySystemComponent() : nullptr;

	switch (Trigger)
	{
	case EBossPlayerObservationTrigger::PlayerUsingItem:
		return (TargetArbiter && TargetArbiter->GetMasterState() == EMasterCombatState::UsingItem) ||
			(TargetASC && (TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_UsingItem) ||
				TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Master_UsingItem)));

	case EBossPlayerObservationTrigger::PlayerDodgingOrRolling:
		return (TargetArbiter && TargetArbiter->GetMasterState() == EMasterCombatState::Dodging) ||
			(TargetASC && (TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dodging) ||
				TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Rolling) ||
				TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Master_Dodging)));

	case EBossPlayerObservationTrigger::PlayerStance:
		return (TargetArbiter && TargetArbiter->GetMasterState() == EMasterCombatState::Stance) ||
			(TargetASC && (TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Stance) ||
				TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Master_Stance)));

	case EBossPlayerObservationTrigger::PlayerAttacking:
		return (TargetArbiter && TargetArbiter->GetMasterState() == EMasterCombatState::Attacking) ||
			(TargetASC && (TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking) ||
				TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Master_Attacking)));

	default:
		return false;
	}
}

void UBossTacticalBrainComponent::TickTacticalPerception(float DeltaSeconds, AActor* TargetActor)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}

	// 1. 推进所有招式冷却计时器（对标法环 UpdateAttackCooldownTimers，封顶 3600s）。
	for (TPair<FName, float>& Entry : MoveElapsedSinceUse)
	{
		Entry.Value = FMath::Min(Entry.Value + DeltaSeconds, MaxCooldownElapsedSeconds);
	}

	// 2. 推进读指令规则独立冷却。
	for (auto It = RuleCooldownRemaining.CreateIterator(); It; ++It)
	{
		It.Value() -= DeltaSeconds;
		if (It.Value() <= 0.f)
		{
			It.RemoveCurrent();
		}
	}

	// 3. 推进招后对峙倒计时。
	if (StrafeRemainingSeconds > 0.f)
	{
		StrafeRemainingSeconds = FMath::Max(0.f, StrafeRemainingSeconds - DeltaSeconds);
	}

	// 4. 若之前因处决锁暂缓了自主三阶段切换，在解锁后立刻补发。
	if (bPendingAutonomousPhase3 && !bPhase3Triggered)
	{
		TryTriggerAutonomousPhase3();
	}

	// 5. 宿主硬控/死亡/正在转阶段或目标无效时清空读指令观测计时。
	const UCombatActionArbiterComponent* Arbiter = CachedArbiter.Get();
	if (!IsValid(TargetActor) || !CombatProfile || bInAutonomousPhaseTransition ||
		(Arbiter && Arbiter->IsHardControlledOrDead()))
	{
		TriggerObservedDuration.Reset();
		EvaluatedRulesDuringCurrentTrigger.Reset();
		return;
	}

	const AActor* OwnerActor = GetOwner();
	const float TargetDistance = OwnerActor
		? FVector::Dist2D(OwnerActor->GetActorLocation(), TargetActor->GetActorLocation())
		: TNumericLimits<float>::Max();
	const float AbsAngleDeg = FMath::Abs(ComputeSignedHorizontalAngleDeg(OwnerActor, TargetActor));

	// 6. 更新公开状态读指令评估（仅在未处于攻击承诺期且尚未挂起反制招时触发新反制）。
	const bool bOwnerAttacking = Arbiter && Arbiter->GetMasterState() == EMasterCombatState::Attacking;
	UpdateReactionRules(DeltaSeconds, TargetActor, TargetDistance, AbsAngleDeg);
	if (bOwnerAttacking)
	{
		// 出招中途不覆盖正在执行的招式，招中派生由 Window.AI.ComboBranch 独立裁决。
		return;
	}
}

void UBossTacticalBrainComponent::UpdateReactionRules(
	float DeltaSeconds,
	AActor* TargetActor,
	float TargetDistance,
	float AbsAngleDeg)
{
	if (!CombatProfile || CombatProfile->ReactionRules.IsEmpty())
	{
		return;
	}

	const AActor* OwnerActor = GetOwner();
	const UCombatActionArbiterComponent* Arbiter = CachedArbiter.Get();
	const bool bCanScheduleCounter = PendingCounterMoveId.IsNone() &&
		(!Arbiter || Arbiter->GetMasterState() != EMasterCombatState::Attacking);

	// 先统计各类触发器当前是否仍处于激活观测态。
	static const EBossPlayerObservationTrigger AllTriggers[] = {
		EBossPlayerObservationTrigger::PlayerUsingItem,
		EBossPlayerObservationTrigger::PlayerDodgingOrRolling,
		EBossPlayerObservationTrigger::PlayerStance,
		EBossPlayerObservationTrigger::PlayerAttacking,
		EBossPlayerObservationTrigger::PlayerBehindBoss
	};

	for (const EBossPlayerObservationTrigger Trigger : AllTriggers)
	{
		const bool bMatched = DoesTargetMatchObservationTrigger(OwnerActor, TargetActor, Trigger, AbsAngleDeg);
		if (bMatched)
		{
			float& Observed = TriggerObservedDuration.FindOrAdd(Trigger);
			Observed += DeltaSeconds;
		}
		else
		{
			TriggerObservedDuration.Remove(Trigger);
			// 玩家退出该状态后，解除本轮观测防重复掷骰记录。
			for (const FBossReactionRule& Rule : CombatProfile->ReactionRules)
			{
				if (Rule.Trigger == Trigger)
				{
					EvaluatedRulesDuringCurrentTrigger.Remove(Rule.RuleName);
				}
			}
		}
	}

	if (!bCanScheduleCounter)
	{
		return;
	}

	for (const FBossReactionRule& Rule : CombatProfile->ReactionRules)
	{
		if (Rule.Trigger == EBossPlayerObservationTrigger::None || Rule.CounterMoveId.IsNone())
		{
			continue;
		}
		if (CurrentPhase < Rule.MinPhase || CurrentPhase > Rule.MaxPhase)
		{
			continue;
		}
		if (TargetDistance < Rule.MinRange || TargetDistance > Rule.MaxRange || AbsAngleDeg > Rule.MaxHalfAngle)
		{
			continue;
		}
		if (RuleCooldownRemaining.Contains(Rule.RuleName))
		{
			continue;
		}
		if (EvaluatedRulesDuringCurrentTrigger.Contains(Rule.RuleName))
		{
			continue;
		}
		const float* ObservedPtr = TriggerObservedDuration.Find(Rule.Trigger);
		if (!ObservedPtr || *ObservedPtr < Rule.ReactionDelaySeconds)
		{
			continue;
		}
		const FBossMoveDefinition* CounterMove = CombatProfile->FindMoveById(Rule.CounterMoveId);
		if (!CounterMove || CurrentPhase < CounterMove->MinPhase || CurrentPhase > CounterMove->MaxPhase)
		{
			continue;
		}

		// 达到拟人反应延迟后仅在本次状态窗口掷一次概率骰。
		EvaluatedRulesDuringCurrentTrigger.Add(Rule.RuleName);
		if (NextRandomFraction() <= FMath::Clamp(Rule.TriggerProbability, 0.f, 1.f))
		{
			PendingCounterMoveId = Rule.CounterMoveId;
			PlannedMoveId = Rule.CounterMoveId;
			if (Rule.RuleCooldownSeconds > 0.f)
			{
				RuleCooldownRemaining.Add(Rule.RuleName, Rule.RuleCooldownSeconds);
			}
			if (Rule.bInterruptStrafe)
			{
				StrafeRemainingSeconds = 0.f;
			}
			CurrentIntent = EBossTacticalIntent::ReactiveCounter;
			OnReactiveCounterTriggered.Broadcast(Rule.RuleName, Rule.CounterMoveId);
			OnMoveSelected.Broadcast(Rule.CounterMoveId);

			UE_LOG(
				LogEscapeGame,
				Verbose,
				TEXT("[BossBrain] 读指令反制触发：Owner=%s Rule=%s CounterMove=%s Observed=%.2fs Dist=%.0f"),
				*GetNameSafe(OwnerActor),
				*Rule.RuleName.ToString(),
				*Rule.CounterMoveId.ToString(),
				*ObservedPtr,
				TargetDistance);
#if !UE_BUILD_SHIPPING
			if (UWorld* World = GetWorld())
			{
				if (UCombatDebugSubsystem* DebugSubsystem = World->GetSubsystem<UCombatDebugSubsystem>())
				{
					DebugSubsystem->RecordCombatEvent(TEXT("BossReactiveCounter"), GetOwner(), TargetActor);
				}
			}
#endif
			break;
		}
	}
}

FName UBossTacticalBrainComponent::RollWeightedMove(float TargetDistance, float AbsAngleDeg, bool bRelaxedApproach)
{
	if (!CombatProfile || CombatProfile->Moves.IsEmpty())
	{
		return NAME_None;
	}

	const float ApproachBuffer = bRelaxedApproach ? FMath::Max(0.f, CombatProfile->ApproachSelectionBuffer) : 0.f;

	struct FCandidateMove
	{
		FName MoveId;
		float Weight = 0.f;
	};

	TArray<FCandidateMove> Candidates;
	Candidates.Reserve(CombatProfile->Moves.Num());
	float TotalWeight = 0.f;

	for (const FBossMoveDefinition& Move : CombatProfile->Moves)
	{
		if (Move.MoveId.IsNone() || Move.bOnlyFollowUpOrCounter)
		{
			continue;
		}
		if (CurrentPhase < Move.MinPhase || CurrentPhase > Move.MaxPhase)
		{
			continue;
		}

		// 精确模式校验实时距离与角度；宽容模式允许通过逼近与转向进入射程，但仍过滤远超可追范围的招式。
		if (!bRelaxedApproach)
		{
			if (TargetDistance < Move.MinRange || TargetDistance > Move.MaxRange)
			{
				continue;
			}
			if (AbsAngleDeg < Move.MinHalfAngle || AbsAngleDeg > Move.MaxHalfAngle)
			{
				continue;
			}
		}
		else
		{
			if (TargetDistance > Move.MaxRange + ApproachBuffer)
			{
				continue;
			}
			// 宽容模式下忽略最小半角，除非是纯身后专属反击招。
			if (Move.MinHalfAngle > 0.f && AbsAngleDeg < Move.MinHalfAngle)
			{
				continue;
			}
		}

		// 防连续复读检查。
		if (Move.MoveId == LastExecutedMoveId && ConsecutiveUseCount >= FMath::Max(1, Move.MaxConsecutiveUses))
		{
			continue;
		}

		// 法环 SetCoolTime 冷却降权：严格大于 EffectiveCooldown 才恢复 BaseWeight，否则按 CooldownWeight 降权。
		const float EffectiveCooldown = GetEffectiveMoveCooldown(Move);
		const float Elapsed = GetMoveElapsedSinceUse(Move.MoveId);
		const float Weight = (EffectiveCooldown > 0.f && Elapsed <= EffectiveCooldown)
			? FMath::Max(0.f, Move.CooldownWeight)
			: FMath::Max(0.f, Move.BaseWeight);

		if (Weight <= 0.f)
		{
			continue;
		}

		Candidates.Add(FCandidateMove{ Move.MoveId, Weight });
		TotalWeight += Weight;
	}

	if (Candidates.IsEmpty() || TotalWeight <= 0.f)
	{
		return NAME_None;
	}

	const float Roll = NextRandomFraction() * TotalWeight;
	float Cumulative = 0.f;
	for (const FCandidateMove& Candidate : Candidates)
	{
		Cumulative += Candidate.Weight;
		if (Roll <= Cumulative)
		{
			return Candidate.MoveId;
		}
	}
	return Candidates.Last().MoveId;
}

bool UBossTacticalBrainComponent::SelectNextMove(
	AActor* TargetActor,
	float TargetDistance,
	float SignedAngleDeg,
	FName& OutSelectedMoveId)
{
	OutSelectedMoveId = NAME_None;
	if (!CombatProfile || CombatProfile->Moves.IsEmpty())
	{
		return false;
	}

	// 1. 调试强制选招优先（对标法环 DbgGetForceActIdx）。
	if (!DebugForcedMoveId.IsNone())
	{
		if (const FBossMoveDefinition* ForcedMove = CombatProfile->FindMoveById(DebugForcedMoveId))
		{
			PlannedMoveId = ForcedMove->MoveId;
			PendingCounterMoveId = NAME_None;
			OutSelectedMoveId = PlannedMoveId;
			CurrentIntent = EBossTacticalIntent::Approach;
			OnMoveSelected.Broadcast(OutSelectedMoveId);
			return true;
		}
	}

	// 2. 已锁定的读指令惩罚招最高优先级直接执行。
	if (!PendingCounterMoveId.IsNone())
	{
		if (CombatProfile->FindMoveById(PendingCounterMoveId) != nullptr)
		{
			PlannedMoveId = PendingCounterMoveId;
			OutSelectedMoveId = PendingCounterMoveId;
			CurrentIntent = EBossTacticalIntent::ReactiveCounter;
			return true;
		}
		PendingCounterMoveId = NAME_None;
	}

	const float AbsAngleDeg = FMath::Abs(SignedAngleDeg);

	// 3. 第一轮：严格当前距离与夹角内加权抽招。
	FName ChosenMove = RollWeightedMove(TargetDistance, AbsAngleDeg, false);

	// 4. 第二轮：当前距离外，在逼近宽容半径内抽一招准备追击并出招。
	if (ChosenMove.IsNone())
	{
		ChosenMove = RollWeightedMove(TargetDistance, AbsAngleDeg, true);
	}

	// 5. 兜底：若目标距离极远，选取本阶段最大射程突进招来追击拉近，防止 AI 发呆。
	if (ChosenMove.IsNone())
	{
		float BestMaxRange = -1.f;
		for (const FBossMoveDefinition& Move : CombatProfile->Moves)
		{
			if (Move.MoveId.IsNone() || Move.bOnlyFollowUpOrCounter ||
				CurrentPhase < Move.MinPhase || CurrentPhase > Move.MaxPhase ||
				Move.MinHalfAngle > 0.f)
			{
				continue;
			}
			if (Move.MaxRange > BestMaxRange && Move.BaseWeight > 0.f)
			{
				BestMaxRange = Move.MaxRange;
				ChosenMove = Move.MoveId;
			}
		}
	}

	if (ChosenMove.IsNone())
	{
		return false;
	}

	PlannedMoveId = ChosenMove;
	OutSelectedMoveId = ChosenMove;
	CurrentIntent = EBossTacticalIntent::Approach;
	OnMoveSelected.Broadcast(OutSelectedMoveId);

	UE_LOG(
		LogEscapeGame,
		Verbose,
		TEXT("[BossBrain] 加权选招完成：Owner=%s Phase=%d Move=%s Dist=%.0f Angle=%.1f"),
		*GetNameSafe(GetOwner()),
		CurrentPhase,
		*ChosenMove.ToString(),
		TargetDistance,
		SignedAngleDeg);
	return true;
}

FName UBossTacticalBrainComponent::EvaluateComboBranch(FName CurrentMoveId, AActor* TargetActor)
{
	if (!CombatProfile || CurrentMoveId.IsNone() || !IsValid(TargetActor))
	{
		return NAME_None;
	}

	const FBossMoveDefinition* CurrentMove = CombatProfile->FindMoveById(CurrentMoveId);
	if (!CurrentMove || CurrentMove->ComboBranches.IsEmpty())
	{
		return NAME_None;
	}

	const AActor* OwnerActor = GetOwner();
	const float TargetDistance = OwnerActor
		? FVector::Dist2D(OwnerActor->GetActorLocation(), TargetActor->GetActorLocation())
		: 0.f;
	const float AbsAngleDeg = FMath::Abs(ComputeSignedHorizontalAngleDeg(OwnerActor, TargetActor));

	TArray<const FBossComboBranchRule*> MatchingBranches;
	float TotalWeight = 0.f;
	for (const FBossComboBranchRule& Branch : CurrentMove->ComboBranches)
	{
		if (Branch.NextMoveId.IsNone() || CurrentPhase < Branch.MinPhase)
		{
			continue;
		}
		if (TargetDistance < Branch.MinRange || TargetDistance > Branch.MaxRange || AbsAngleDeg > Branch.MaxHalfAngle)
		{
			continue;
		}
		if (Branch.RequiredPlayerState != EBossPlayerObservationTrigger::None &&
			!DoesTargetMatchObservationTrigger(OwnerActor, TargetActor, Branch.RequiredPlayerState, AbsAngleDeg))
		{
			continue;
		}
		if (!CombatProfile->FindMoveById(Branch.NextMoveId))
		{
			continue;
		}
		if (Branch.BranchWeight <= 0.f)
		{
			continue;
		}
		MatchingBranches.Add(&Branch);
		TotalWeight += Branch.BranchWeight;
	}

	if (MatchingBranches.IsEmpty() || TotalWeight <= 0.f)
	{
		return NAME_None;
	}

	const float Roll = NextRandomFraction() * TotalWeight;
	float Cumulative = 0.f;
	const FBossComboBranchRule* Selected = MatchingBranches.Last();
	for (const FBossComboBranchRule* Branch : MatchingBranches)
	{
		Cumulative += Branch->BranchWeight;
		if (Roll <= Cumulative)
		{
			Selected = Branch;
			break;
		}
	}

	if (NextRandomFraction() > FMath::Clamp(Selected->TriggerChance, 0.f, 1.f))
	{
		return NAME_None;
	}

	UE_LOG(
		LogEscapeGame,
		Verbose,
		TEXT("[BossBrain] 招中动态派生命中：Owner=%s %s -> %s (Dist=%.0f Angle=%.1f)"),
		*GetNameSafe(OwnerActor),
		*CurrentMoveId.ToString(),
		*Selected->NextMoveId.ToString(),
		TargetDistance,
		AbsAngleDeg);
	return Selected->NextMoveId;
}

void UBossTacticalBrainComponent::NotifyMoveStarted(FName MoveId)
{
	if (MoveId.IsNone())
	{
		return;
	}

	// 重置该招式冷却经过时间为 0（对标法环 StartAttackPassedTimer）。
	MoveElapsedSinceUse.Add(MoveId, 0.f);

	if (MoveId == LastExecutedMoveId)
	{
		++ConsecutiveUseCount;
	}
	else
	{
		LastExecutedMoveId = MoveId;
		ConsecutiveUseCount = 1;
	}

	if (PendingCounterMoveId == MoveId)
	{
		PendingCounterMoveId = NAME_None;
	}
	CurrentIntent = EBossTacticalIntent::CommitAttack;
}

void UBossTacticalBrainComponent::NotifyMoveFinished(FName MoveId, bool bWasCancelled)
{
	PlannedMoveId = NAME_None;
	if (PendingCounterMoveId == MoveId)
	{
		PendingCounterMoveId = NAME_None;
	}

	if (bWasCancelled)
	{
		StrafeRemainingSeconds = 0.f;
		CurrentIntent = EBossTacticalIntent::Idle;
		return;
	}

	// 对标法环 afterActOdds：招式完整收尾后按概率进入魂系绕行对峙期，保持进攻张弛节奏。
	if (CombatProfile)
	{
		float Odds = 0.45f;
		float BaseDuration = CombatProfile->StrafeMinDuration;
		if (const FBossMoveDefinition* FinishedMove = CombatProfile->FindMoveById(MoveId))
		{
			Odds = FinishedMove->AfterActSpacingOdds;
			BaseDuration = FinishedMove->PostMoveSpacingDuration;
		}
		if (CurrentPhase >= 3)
		{
			Odds *= FMath::Clamp(CombatProfile->Phase3SpacingOddsScale, 0.f, 2.f);
		}
		if (NextRandomFraction() <= FMath::Clamp(Odds, 0.f, 1.f))
		{
			const float MinDur = FMath::Max(0.2f, CombatProfile->StrafeMinDuration);
			const float MaxDur = FMath::Max(MinDur, CombatProfile->StrafeMaxDuration);
			const float RandomDur = FMath::Lerp(MinDur, MaxDur, NextRandomFraction());
			StrafeRemainingSeconds = BaseDuration > 0.f ? FMath::Clamp(BaseDuration, MinDur, MaxDur) : RandomDur;
			CurrentIntent = NextRandomFraction() < 0.5f ? EBossTacticalIntent::StrafeLeft : EBossTacticalIntent::StrafeRight;
			return;
		}
	}

	CurrentIntent = EBossTacticalIntent::Idle;
}

void UBossTacticalBrainComponent::ClearPlannedMove(bool bAlsoClearReactiveCounter)
{
	PlannedMoveId = NAME_None;
	if (bAlsoClearReactiveCounter)
	{
		PendingCounterMoveId = NAME_None;
	}
	if (CurrentIntent == EBossTacticalIntent::Approach ||
		CurrentIntent == EBossTacticalIntent::CommitAttack ||
		(bAlsoClearReactiveCounter && CurrentIntent == EBossTacticalIntent::ReactiveCounter))
	{
		CurrentIntent = EBossTacticalIntent::Idle;
	}
}

void UBossTacticalBrainComponent::ClearStrafeState()
{
	StrafeRemainingSeconds = 0.f;
	if (CurrentIntent == EBossTacticalIntent::StrafeLeft ||
		CurrentIntent == EBossTacticalIntent::StrafeRight ||
		CurrentIntent == EBossTacticalIntent::Retreat)
	{
		CurrentIntent = EBossTacticalIntent::Idle;
	}
}

void UBossTacticalBrainComponent::HandleArbiterPassivePreempted(
	EDamageReactionType ReactionType,
	const FGameplayTag& IncomingAttackTag)
{
	// 遭受弹反/破势/倒地/处决等被动抢占时，立即清空待发计划并清对峙，待硬直结束重新决策。
	ClearPlannedMove(true);
	ClearStrafeState();
	UE_LOG(
		LogEscapeGame,
		Verbose,
		TEXT("[BossBrain] 收到被动抢占通知，已重置决策计划触发 Replan：Owner=%s Reaction=%d Incoming=%s"),
		*GetNameSafe(GetOwner()),
		static_cast<int32>(ReactionType),
		*IncomingAttackTag.ToString());
}

void UBossTacticalBrainComponent::HandleAdditiveHitReactionRequested(
	FGameplayTag AttackTag,
	AActor* InstigatorActor,
	float PostureDamageRatio)
{
	if (!CombatProfile || CombatProfile->AdditiveHitReactMontage.IsNull())
	{
		return;
	}

	ACharacter* BossCharacter = CachedCharacter.Get();
	USkeletalMeshComponent* Mesh = BossCharacter ? BossCharacter->GetMesh() : nullptr;
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return;
	}

	if (UAnimMontage* AdditiveMontage = CombatProfile->AdditiveHitReactMontage.LoadSynchronous())
	{
		// 在叠加槽位播放霸体晃动（若该蒙太奇配置于 AdditiveSlot，不会中断 DefaultSlot 主攻击动画）。
		AnimInstance->Montage_Play(AdditiveMontage, 1.f);
	}
}

void UBossTacticalBrainComponent::HandleOwnerHealthChanged(float CurrentHealth, float MaxHealth)
{
	if (!bAllowAutonomousPhase3 || bPhase3Triggered || !CombatProfile || MaxHealth <= 0.f || CurrentHealth <= 0.f)
	{
		return;
	}

	if (CurrentHealth / MaxHealth <= CombatProfile->Phase3HealthThreshold)
	{
		TryTriggerAutonomousPhase3();
	}
}

void UBossTacticalBrainComponent::TryTriggerAutonomousPhase3()
{
	if (bPhase3Triggered || !CombatProfile)
	{
		return;
	}

	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	const UCombatActionArbiterComponent* Arbiter = CachedArbiter.Get();
	if (ASC)
	{
		if (ASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_3))
		{
			// 已被外部 EncounterDirector 接管切入三阶段，只同步大脑阶段即可。
			NotifyExternalPhaseTransition(3, false);
			return;
		}
		// 严格避让处决锁、转阶段锁以及倒地/破势/眩晕/可处决窗口，防止吼叫蒙太奇打断倒地状态导致硬控异常。
		const bool bBusyOrHardControlled =
			ASC->IsExecutionLocked() ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Knockdown) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_HitBreak) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Parried) ||
			ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable) ||
			(Arbiter && Arbiter->IsHardControlledOrDead());
		if (bBusyOrHardControlled)
		{
			bPendingAutonomousPhase3 = true;
			return;
		}
	}

	bPendingAutonomousPhase3 = false;
	bPhase3Triggered = true;
	bInAutonomousPhaseTransition = true;
	CurrentPhase = 3;
	CurrentIntent = EBossTacticalIntent::PhaseTransition;
	ClearPlannedMove(true);
	ClearStrafeState();

	if (ASC)
	{
		// 先取消当前活跃攻击能力，再加挂转阶段锁/无敌/霸体，避免旧攻击蒙太奇被吼叫中断引发状态回弹。
		FGameplayTagContainer CombatCancelTags;
		CombatCancelTags.AddTag(EscapeGameplayTags::Ability_Combat);
		ASC->CancelAbilities(&CombatCancelTags);

		ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
		ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
		ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
		ASC->RemoveLooseGameplayTag(EscapeGameplayTags::Boss_Phase_2);
		ASC->AddLooseGameplayTag(EscapeGameplayTags::Boss_Phase_3);
	}

	SyncPhaseToBlackboard(true);
	if (ACharacter* BossChar = CachedCharacter.Get())
	{
		if (AAIController* AICon = Cast<AAIController>(BossChar->GetController()))
		{
			AICon->StopMovement();
			if (UBrainComponent* BrainComp = AICon->GetBrainComponent())
			{
				BrainComp->PauseLogic(TEXT("Boss autonomous phase 3 transition"));
			}
		}
	}

	PlayPhaseTransitionMontageIfConfigured();
	OnPhaseChanged.Broadcast(CurrentPhase);

	const float TransitionDuration = FMath::Max(0.1f, CombatProfile->Phase3TransitionDuration);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			AutonomousPhase3TimerHandle,
			this,
			&UBossTacticalBrainComponent::FinishAutonomousPhase3Transition,
			TransitionDuration,
			false);
	}
	else
	{
		FinishAutonomousPhase3Transition();
	}
}

void UBossTacticalBrainComponent::FinishAutonomousPhase3Transition()
{
	bInAutonomousPhaseTransition = false;
	if (CurrentIntent == EBossTacticalIntent::PhaseTransition)
	{
		CurrentIntent = EBossTacticalIntent::Idle;
	}

	StopPhaseTransitionMontageIfPlaying(0.25f);

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition);
		ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
		ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
	}

	if (ACharacter* BossChar = CachedCharacter.Get())
	{
		if (AAIController* AICon = Cast<AAIController>(BossChar->GetController()))
		{
			if (UBrainComponent* BrainComp = AICon->GetBrainComponent())
			{
				BrainComp->ResumeLogic(TEXT("Boss autonomous phase 3 complete"));
			}
		}
	}
}

void UBossTacticalBrainComponent::NotifyExternalPhaseTransition(int32 NewPhase, bool bPlayTransitionMontage)
{
	if (NewPhase >= 3)
	{
		bPhase3Triggered = true;
		bPendingAutonomousPhase3 = false;
	}
	const bool bPhaseChanged = (CurrentPhase != NewPhase);
	CurrentPhase = FMath::Max(1, NewPhase);
	ClearPlannedMove(true);
	ClearStrafeState();
	SyncPhaseToBlackboard(CurrentPhase >= 3);

	if (bPlayTransitionMontage)
	{
		CurrentIntent = EBossTacticalIntent::PhaseTransition;
		PlayPhaseTransitionMontageIfConfigured();
	}
	if (bPhaseChanged)
	{
		OnPhaseChanged.Broadcast(CurrentPhase);
	}
}

void UBossTacticalBrainComponent::FinishExternalPhaseTransition(bool bStopTransitionMontage)
{
	if (CurrentIntent == EBossTacticalIntent::PhaseTransition)
	{
		CurrentIntent = EBossTacticalIntent::Idle;
	}
	if (bStopTransitionMontage)
	{
		StopPhaseTransitionMontageIfPlaying(0.25f);
	}
}

void UBossTacticalBrainComponent::SyncPhaseToBlackboard(bool bPhase3Active) const
{
	if (const ACharacter* BossChar = CachedCharacter.Get())
	{
		if (const AAIController* AICon = Cast<AAIController>(BossChar->GetController()))
		{
			if (UBlackboardComponent* Blackboard = const_cast<UBlackboardComponent*>(AICon->GetBlackboardComponent()))
			{
				Blackboard->SetValueAsBool(TEXT("bBossPhase3"), bPhase3Active);
			}
		}
	}
}

void UBossTacticalBrainComponent::PlayPhaseTransitionMontageIfConfigured()
{
	if (!CombatProfile || CombatProfile->Phase3TransitionMontage.IsNull())
	{
		return;
	}

	ACharacter* BossChar = CachedCharacter.Get();
	USkeletalMeshComponent* Mesh = BossChar ? BossChar->GetMesh() : nullptr;
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return;
	}

	if (UAnimMontage* TransitionMontage = CombatProfile->Phase3TransitionMontage.LoadSynchronous())
	{
		AnimInstance->Montage_Play(TransitionMontage, 1.f);
	}
}

void UBossTacticalBrainComponent::StopPhaseTransitionMontageIfPlaying(float BlendOutTime)
{
	if (!CombatProfile || CombatProfile->Phase3TransitionMontage.IsNull())
	{
		return;
	}

	UAnimMontage* TransitionMontage = CombatProfile->Phase3TransitionMontage.Get();
	if (!TransitionMontage)
	{
		return;
	}

	ACharacter* BossChar = CachedCharacter.Get();
	USkeletalMeshComponent* Mesh = BossChar ? BossChar->GetMesh() : nullptr;
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (AnimInstance && AnimInstance->Montage_IsPlaying(TransitionMontage))
	{
		AnimInstance->Montage_Stop(FMath::Max(0.f, BlendOutTime), TransitionMontage);
	}
}

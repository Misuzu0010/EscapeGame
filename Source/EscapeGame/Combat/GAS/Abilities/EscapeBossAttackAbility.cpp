#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"

#include "AI/Boss/BossCombatProfile.h"
#include "AI/Boss/BossTacticalBrainComponent.h"
#include "AIController.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Attack/EscapeAttackHitResolver.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeCombatTraceLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "TimerManager.h"

namespace
{
	constexpr float BossTurnTrackingIntervalSeconds = 1.f / 60.f;
	constexpr float BossMeleeMaxSampleSpacing = 14.f;
	constexpr int32 BossMeleeSoftQueryBudget = 256;
}

UEscapeBossAttackAbility::UEscapeBossAttackAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_BossAttack);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

UBossTacticalBrainComponent* UEscapeBossAttackAbility::GetBossTacticalBrain(const FGameplayAbilityActorInfo* ActorInfoOverride) const
{
	AActor* Avatar = ActorInfoOverride ? ActorInfoOverride->AvatarActor.Get() : GetEscapeAvatarActor();
	return Avatar ? Avatar->FindComponentByClass<UBossTacticalBrainComponent>() : nullptr;
}

void UEscapeBossAttackAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	AddPreloadMontagePath(OutPaths, AttackMontage);
	if (const UBossTacticalBrainComponent* Brain = GetBossTacticalBrain())
	{
		if (const UBossCombatProfile* Profile = Brain->CombatProfile)
		{
			Profile->GatherAllPreloadMontagePaths(OutPaths);
		}
	}
}

bool UEscapeBossAttackAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	OUT FGameplayTagContainer* OptionalRelevantTags) const
{
	bool bHasValidMontage = !AttackMontage.IsNull();
	if (const UBossTacticalBrainComponent* Brain = GetBossTacticalBrain(ActorInfo))
	{
		if (const FBossMoveDefinition* PlannedMove = Brain->GetPlannedMoveDefinition())
		{
			if (!PlannedMove->AttackMontage.IsNull())
			{
				bHasValidMontage = true;
			}
		}
	}

	if (!bHasValidMontage)
	{
		return false;
	}
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

void UEscapeBossAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bAttackTraceWindowActive = false;
	bComboBranchEvaluatedThisSegment = false;
	ActiveMeleeDetectionMontageInstanceId = INDEX_NONE;
	AttackWindowSegmentIndex = 0;
	bDrivenByBrain = false;
	ActiveMontage = nullptr;
	EndActiveWindowAttack();

	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 优先从战术大脑读取数据驱动招式定义；无大脑模式完全回退至旧 CDO 默认字段，保持兼容。
	FBossMoveDefinition ResolvedMove;
	if (UBossTacticalBrainComponent* Brain = GetBossTacticalBrain(ActorInfo))
	{
		if (const FBossMoveDefinition* PlannedMove = Brain->GetPlannedMoveDefinition())
		{
			ResolvedMove = *PlannedMove;
			bDrivenByBrain = true;
		}
	}

	if (!bDrivenByBrain)
	{
		if (AttackMontage.IsNull())
		{
			EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
			return;
		}
		ResolvedMove.MoveId = TEXT("LegacyBossAttack");
		ResolvedMove.AttackMontage = AttackMontage;
		ResolvedMove.PlayRate = PlayRate;
		ResolvedMove.DamageMultiplier = DamageMultiplier;
		ResolvedMove.PostureDamage = PostureDamage;
		ResolvedMove.HitSize = HitSize;
		ResolvedMove.HitDetectionMode = EBossHitDetectionMode::LegacyTargetSweep;
		ResolvedMove.DetectionRadius = TraceRadius;
		ResolvedMove.MaxHalfAngle = MaxTargetAngle;
	}

	// 仅在 Ability 生命周期内接收该 Boss 动画发出的窗口与判定事件。
	ASC->OnCombatTraceRequested.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatTraceRequested);
	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowEnd);
	ASC->OnMeleeDetectionWindowBegin.AddDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionBegin);
	ASC->OnMeleeDetectionWindowEnd.AddDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionEnd);

	if (!StartMoveSegment(ResolvedMove, false))
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (IsActive() && !IsEndingEscapeAbility())
	{
		NotifyArbiterAbilityActivated(EMasterCombatState::Attacking);
	}
}

bool UEscapeBossAttackAbility::StartMoveSegment(const FBossMoveDefinition& MoveDef, bool bIsComboBranch)
{
	if (MoveDef.AttackMontage.IsNull())
	{
		return false;
	}

	UAnimMontage* Montage = ResolvePreloadedMontage(MoveDef.AttackMontage);
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Boss Attack 激活失败：招式 %s 的 Montage 加载失败。"), *MoveDef.MoveId.ToString());
		return false;
	}

	// 切入派生招式前先收尾旧窗口、旧攻击实例与旧局部霸体；保留 DefaultSlot 自然交叉淡化不硬停旧 Montage。
	bAttackTraceWindowActive = false;
	bComboBranchEvaluatedThisSegment = false;
	bCurrentSegmentIsComboBranch = bIsComboBranch;
	bHasEnteredHitWindowThisSegment = false;
	ActiveMeleeDetectionMontageInstanceId = INDEX_NONE;
	EndActiveWindowAttack();
	SetWindowSuperArmorActive(false);

	if (MontageTask)
	{
		StopAbilityMontageTask(MontageTask, false);
	}

	ActiveMoveDef = MoveDef;
	ActiveMontage = Montage;
	SetMoveSuperArmorActive(ActiveMoveDef.bGrantSuperArmorDuringMove);

	if (bDrivenByBrain)
	{
		if (UBossTacticalBrainComponent* Brain = GetBossTacticalBrain())
		{
			Brain->NotifyMoveStarted(ActiveMoveDef.MoveId);
		}
	}

	// 仅在首次起手且为数据驱动招式时停止残留寻路速度，避免 AI 移动与 RootMotion 叠加。
	if (!bIsComboBranch && bDrivenByBrain)
	{
		if (APawn* BossPawn = Cast<APawn>(GetEscapeAvatarActor()))
		{
			if (AAIController* AICon = Cast<AAIController>(BossPawn->GetController()))
			{
				AICon->StopMovement();
			}
		}
		if (!IsActive() || IsEndingEscapeAbility())
		{
			return false;
		}
	}

	MontageTask = CreateAbilityMontageTask(Montage, FMath::Max(0.1f, ActiveMoveDef.PlayRate), NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		return false;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();

	StartTurnTrackingTimer();
	return true;
}

void UEscapeBossAttackAbility::OnEscapeAbilityEnd(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	bAttackTraceWindowActive = false;
	bComboBranchEvaluatedThisSegment = false;
	bCurrentSegmentIsComboBranch = false;
	bHasEnteredHitWindowThisSegment = false;
	ActiveMeleeDetectionMontageInstanceId = INDEX_NONE;
	StopTurnTrackingTimer();
	UnbindCombatDelegates();
	EndActiveWindowAttack();
	SetWindowSuperArmorActive(false);
	SetMoveSuperArmorActive(false);

	// 走基类 TaskOwnerEnded 停播路径，修复旧 EndTask() 跳过 Montage 停播的缺陷。
	StopAbilityMontageTask(MontageTask);
	ActiveMontage = nullptr;

	if (bDrivenByBrain)
	{
		if (UBossTacticalBrainComponent* Brain = GetBossTacticalBrain(ActorInfo))
		{
			Brain->NotifyMoveFinished(ActiveMoveDef.MoveId, bWasCancelled);
		}
		bDrivenByBrain = false;
	}
}

void UEscapeBossAttackAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatTraceRequested.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatTraceRequested);
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowEnd);
		ASC->OnMeleeDetectionWindowBegin.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionBegin);
		ASC->OnMeleeDetectionWindowEnd.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionEnd);
	}
}

UEscapeAttackRuntimeComponent* UEscapeBossAttackAbility::GetBossAttackRuntime() const
{
	AActor* BossActor = GetEscapeAvatarActor();
	return BossActor ? BossActor->FindComponentByClass<UEscapeAttackRuntimeComponent>() : nullptr;
}

AActor* UEscapeBossAttackAbility::ResolveBlackboardTargetActor() const
{
	const APawn* BossPawn = Cast<APawn>(GetEscapeAvatarActor());
	const AAIController* AIController = BossPawn ? Cast<AAIController>(BossPawn->GetController()) : nullptr;
	if (AIController && AIController->GetBlackboardComponent())
	{
		return Cast<AActor>(AIController->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor")));
	}
	return nullptr;
}

void UEscapeBossAttackAbility::EndActiveWindowAttack()
{
	if (ActiveWindowAttackHandle.IsValid())
	{
		if (UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime())
		{
			Runtime->EndAttack(ActiveWindowAttackHandle);
		}
		ActiveWindowAttackHandle = FEscapeAttackHandle();
	}
}

void UEscapeBossAttackAbility::SetMoveSuperArmorActive(bool bActive)
{
	if (bMoveSuperArmorApplied == bActive)
	{
		return;
	}
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		if (bActive)
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
		}
		else
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
		}
		bMoveSuperArmorApplied = bActive;
	}
}

void UEscapeBossAttackAbility::SetWindowSuperArmorActive(bool bActive)
{
	if (bWindowSuperArmorApplied == bActive)
	{
		return;
	}
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		if (bActive)
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
		}
		else
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_SuperArmor);
		}
		bWindowSuperArmorApplied = bActive;
	}
}

void UEscapeBossAttackAbility::StartTurnTrackingTimer()
{
	StopTurnTrackingTimer();
	const bool bNeedTracking =
		!ActiveMoveDef.TurnSpeedSegments.IsEmpty() ||
		DefaultWindupTurnRateDegPerSec > KINDA_SMALL_NUMBER ||
		(bCurrentSegmentIsComboBranch && ComboBranchMinTurnRateDegPerSec > KINDA_SMALL_NUMBER);
	if (!bNeedTracking)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		LastTurnTrackingWorldTime = World->GetTimeSeconds();
		World->GetTimerManager().SetTimer(
			TurnTrackingTimerHandle,
			this,
			&UEscapeBossAttackAbility::TickTurnTracking,
			BossTurnTrackingIntervalSeconds,
			true);
	}
}

void UEscapeBossAttackAbility::StopTurnTrackingTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TurnTrackingTimerHandle);
	}
}

void UEscapeBossAttackAbility::TickTurnTracking()
{
	if (!IsActive() || IsEndingEscapeAbility() || !ActiveMontage)
	{
		StopTurnTrackingTimer();
		return;
	}

	ACharacter* BossChar = Cast<ACharacter>(GetEscapeAvatarActor());
	UWorld* World = GetWorld();
	if (!BossChar || !World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const float DeltaSeconds = FMath::Clamp(static_cast<float>(Now - LastTurnTrackingWorldTime), 0.f, 0.1f);
	LastTurnTrackingWorldTime = Now;
	if (DeltaSeconds <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// 命中判定窗口激活期间锁定朝向，保证挥斧落点公平可闪避/弹反，不在挥刀中强行磁吸自转。
	if (ActiveMeleeDetectionMontageInstanceId != INDEX_NONE || bAttackTraceWindowActive)
	{
		return;
	}

	USkeletalMeshComponent* Mesh = BossChar->GetMesh();
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance || !AnimInstance->Montage_IsPlaying(ActiveMontage))
	{
		return;
	}

	const float Position = AnimInstance->Montage_GetPosition(ActiveMontage);
	float CurrentTurnRate = 0.f;
	for (const FBossTurnSpeedSegment& Seg : ActiveMoveDef.TurnSpeedSegments)
	{
		if (Position >= Seg.StartTime && Position <= Seg.EndTime)
		{
			CurrentTurnRate = Seg.TurnSpeedDegPerSec;
			break;
		}
	}

	if (!bHasEnteredHitWindowThisSegment)
	{
		if (ActiveMoveDef.TurnSpeedSegments.IsEmpty())
		{
			CurrentTurnRate = DefaultWindupTurnRateDegPerSec;
		}
		else if (bCurrentSegmentIsComboBranch && Position <= 0.85f)
		{
			// 招中动态派生跳过 ApproachAndFace，起手前摇保证足够回转速率对准绕侧玩家。
			CurrentTurnRate = FMath::Max(CurrentTurnRate, ComboBranchMinTurnRateDegPerSec);
		}
	}

	if (CurrentTurnRate <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	AActor* TargetActor = ResolveBlackboardTargetActor();
	if (!IsValid(TargetActor))
	{
		return;
	}

	const FVector ToTarget = (TargetActor->GetActorLocation() - BossChar->GetActorLocation()).GetSafeNormal2D();
	if (ToTarget.IsNearlyZero())
	{
		return;
	}

	// 关键：动作自身在 [0, Position] 累积的 RootMotion 偏航旋转属于招式蓄力/旋身的一部分，
	// 真正决定突进方向与落斧方向的是第 0 帧起手轴（ActorYaw - AnimRootYaw）。
	// 追踪必须把 ActorYaw 对准 TargetYaw + AnimRootYaw，绝不能强行抹平动画内自带旋转，否则后续 RootMotion 位移会严重偏转甚至反向倒冲。
	float AnimRootYawDeg = 0.f;
	if (ActiveMontage->HasRootMotion() && Position > KINDA_SMALL_NUMBER)
	{
		const FAnimExtractContext ExtractContext;
		const FTransform CumulativeRootMotion = ActiveMontage->ExtractRootMotionFromTrackRange(0.f, Position, ExtractContext);
		AnimRootYawDeg = CumulativeRootMotion.GetRotation().Rotator().Yaw;
	}

	const FRotator CurrentRot = BossChar->GetActorRotation();
	const FRotator TargetRot(0.f, FRotator::NormalizeAxis(ToTarget.Rotation().Yaw + AnimRootYawDeg), 0.f);
	const FRotator NewRot = FMath::RInterpConstantTo(CurrentRot, TargetRot, DeltaSeconds, CurrentTurnRate);
	BossChar->SetActorRotation(FRotator(CurrentRot.Pitch, NewRot.Yaw, CurrentRot.Roll));
}

FEscapeAttackContext UEscapeBossAttackAbility::BuildActiveAttackContext(AActor* RestrictedTarget) const
{
	AActor* BossActor = GetEscapeAvatarActor();
	FEscapeAttackContext Context;
	Context.Attacker = BossActor;
	Context.DamageCauser = BossActor;
	Context.SourceASC = GetEscapeAbilitySystemComponent();
	Context.ActionTag = AbilityTag;
	Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_BossAttack;
	Context.DamageMultiplier = ActiveMoveDef.DamageMultiplier;
	Context.PostureDamage = ActiveMoveDef.PostureDamage;
	Context.HitSize = ActiveMoveDef.HitSize;
	if (RestrictedTarget)
	{
		Context.bRestrictToTarget = true;
		Context.RestrictedTarget = RestrictedTarget;
	}
	return Context;
}

void UEscapeBossAttackAbility::ExecuteAreaSphereHitCheck()
{
	AActor* BossActor = GetEscapeAvatarActor();
	UWorld* World = GetWorld();
	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	if (!BossActor || !World || !OwnerASC)
	{
		return;
	}

	const FVector Center = BossActor->GetActorLocation() +
		BossActor->GetActorForwardVector().GetSafeNormal2D() * ActiveMoveDef.AoeForwardOffset;
	const float Radius = FMath::Max(10.f, ActiveMoveDef.DetectionRadius);

	// 零长度球形 Sweep（用微小偏移保证 Chaos 命中法线有效）覆盖震地/风暴旋风范围。
	TArray<FHitResult> Hits;
	if (!UEscapeCombatTraceLibrary::SweepCombatTargets(
		World, BossActor, Center, Center + FVector(0.f, 0.f, 1.f), Radius, Hits))
	{
		return;
	}

	UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime();
	const FEscapeAttackContext Context = BuildActiveAttackContext(nullptr);

	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (!IsValid(HitActor) || HitActor == BossActor || !HitActor->Implements<UEscapeCombatDamageable>())
		{
			continue;
		}
		if (UEscapeAttackRuntimeComponent::AreCombatActorsFriendly(BossActor, HitActor))
		{
			continue;
		}

		if (Runtime)
		{
			if (!ActiveWindowAttackHandle.IsValid())
			{
				ActiveWindowAttackHandle = Runtime->CreateAttack(Context, AttackWindowSegmentIndex);
			}
			if (ActiveWindowAttackHandle.IsValid())
			{
				Runtime->SubmitDirectHitCandidate(ActiveWindowAttackHandle, Hit);
			}
		}
		else
		{
			FEscapeAttackCandidate Candidate;
			Candidate.Hit = Hit;
			FEscapeAttackHitResolver::Resolve(Context, Candidate, [this]()
			{
				return IsValid(this) && IsActive() && !IsEndingEscapeAbility() && bAttackTraceWindowActive;
			});
		}
	}
}

void UEscapeBossAttackAbility::HandleMeleeDetectionBegin(
	USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation,
	int32 MontageInstanceId)
{
	if (!IsActive() || IsEndingEscapeAbility() ||
		ActiveMoveDef.HitDetectionMode != EBossHitDetectionMode::WeaponSockets)
	{
		return;
	}
	if (ActiveMeleeDetectionMontageInstanceId != INDEX_NONE ||
		!ValidateActiveMontageDetectionWindow(SourceMesh, Animation, ActiveMontage.Get(), MontageInstanceId))
	{
		return;
	}

	UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime();
	ACharacter* BossChar = Cast<ACharacter>(GetEscapeAvatarActor());
	USkeletalMeshComponent* BossMesh = BossChar ? BossChar->GetMesh() : nullptr;
	if (!Runtime || !IsValid(BossMesh))
	{
		return;
	}

	EndActiveWindowAttack();
	++AttackWindowSegmentIndex;

	const FEscapeAttackContext Context = BuildActiveAttackContext(nullptr);
	ActiveWindowAttackHandle = Runtime->CreateAttack(Context, AttackWindowSegmentIndex);
	if (!ActiveWindowAttackHandle.IsValid())
	{
		return;
	}

	if (Runtime->BeginMeleeWeaponDetection(
		ActiveWindowAttackHandle,
		BossMesh,
		ActiveMoveDef.WeaponStartSocket,
		ActiveMoveDef.WeaponEndSocket,
		FMath::Max(5.f, ActiveMoveDef.DetectionRadius),
		BossMeleeMaxSampleSpacing,
		BossMeleeSoftQueryBudget))
	{
		bHasEnteredHitWindowThisSegment = true;
		ActiveMeleeDetectionMontageInstanceId = MontageInstanceId;
	}
	else
	{
		EndActiveWindowAttack();
	}
}

void UEscapeBossAttackAbility::HandleMeleeDetectionEnd(
	USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation,
	int32 MontageInstanceId)
{
	if (ActiveMeleeDetectionMontageInstanceId == INDEX_NONE ||
		MontageInstanceId != ActiveMeleeDetectionMontageInstanceId)
	{
		return;
	}
	ActiveMeleeDetectionMontageInstanceId = INDEX_NONE;
	EndActiveWindowAttack();
}

void UEscapeBossAttackAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	if (!IsActive() || IsEndingEscapeAbility())
	{
		return;
	}

	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		bHasEnteredHitWindowThisSegment = true;
		bAttackTraceWindowActive = true;
		EndActiveWindowAttack();
		++AttackWindowSegmentIndex;

		if (ActiveMoveDef.HitDetectionMode == EBossHitDetectionMode::AreaSphere)
		{
			ExecuteAreaSphereHitCheck();
		}
		return;
	}

	if (WindowTag == EscapeGameplayTags::Window_Combat_SuperArmor)
	{
		SetWindowSuperArmorActive(true);
		return;
	}

	if (WindowTag == EscapeGameplayTags::Window_Combat_MoveCancel)
	{
		NotifyArbiterBlendOut();
		return;
	}

	if (WindowTag == EscapeGameplayTags::Window_AI_ComboBranch && bDrivenByBrain && !bComboBranchEvaluatedThisSegment)
	{
		bComboBranchEvaluatedThisSegment = true;
		if (UBossTacticalBrainComponent* Brain = GetBossTacticalBrain())
		{
			AActor* TargetActor = ResolveBlackboardTargetActor();
			const FName NextMoveId = Brain->EvaluateComboBranch(ActiveMoveDef.MoveId, TargetActor);
			if (!NextMoveId.IsNone())
			{
				if (const FBossMoveDefinition* NextMove = Brain->FindMoveDefinition(NextMoveId))
				{
					StartMoveSegment(*NextMove, true);
				}
			}
		}
	}
}

void UEscapeBossAttackAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		bAttackTraceWindowActive = false;
		EndActiveWindowAttack();
		return;
	}

	if (WindowTag == EscapeGameplayTags::Window_Combat_SuperArmor)
	{
		SetWindowSuperArmorActive(false);
	}
}

void UEscapeBossAttackAbility::HandleMontageCompleted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeBossAttackAbility::HandleMontageBlendOut()
{
	NotifyArbiterBlendOut();
}

void UEscapeBossAttackAbility::HandleMontageInterrupted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBossAttackAbility::HandleMontageCancelled()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBossAttackAbility::HandleCombatTraceRequested(FName DamageSourceBone)
{
	if (!IsActive() || IsEndingEscapeAbility() || !bAttackTraceWindowActive)
	{
		return;
	}

	if (ActiveMoveDef.HitDetectionMode == EBossHitDetectionMode::AreaSphere)
	{
		ExecuteAreaSphereHitCheck();
		return;
	}

	// 兼容旧单目标 Sweep 模式（如无大脑的 Legacy BossAttack 资产与回归测试）。
	AActor* BossActor = GetEscapeAvatarActor();
	AActor* TargetActor = ResolveBlackboardTargetActor();
	if (!IsValid(BossActor) || !IsValid(TargetActor) || !TargetActor->Implements<UEscapeCombatDamageable>())
	{
		return;
	}

	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	if (!OwnerASC)
	{
		return;
	}

	const FVector Start = BossActor->GetActorLocation();
	const FVector ToTarget = TargetActor->GetActorLocation() - Start;
	if (ToTarget.IsNearlyZero())
	{
		return;
	}
	const float TargetDistance = ToTarget.Size();
	if (TraceDistance > 0.f && TargetDistance > TraceDistance)
	{
		return;
	}
	const float EffectiveMaxAngle = bDrivenByBrain ? ActiveMoveDef.MaxHalfAngle : MaxTargetAngle;
	if (EffectiveMaxAngle < 180.f)
	{
		const FVector Forward = BossActor->GetActorForwardVector().GetSafeNormal2D();
		const FVector DirectionToTarget = ToTarget.GetSafeNormal2D();
		const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(EffectiveMaxAngle, 0.f, 180.f)));
		if (Forward.IsNearlyZero() || DirectionToTarget.IsNearlyZero() ||
			FVector::DotProduct(Forward, DirectionToTarget) < CosineLimit)
		{
			return;
		}
	}

	const float EffectiveRadius = bDrivenByBrain ? ActiveMoveDef.DetectionRadius : TraceRadius;
	TArray<FHitResult> Hits;
	if (!UEscapeCombatTraceLibrary::SweepCombatTargets(
		GetWorld(), BossActor, Start, TargetActor->GetActorLocation(), FMath::Max(0.f, EffectiveRadius), Hits))
	{
		return;
	}

	bool bTargetWasHit = false;
	FHitResult TargetHit;
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() == TargetActor)
		{
			bTargetWasHit = true;
			TargetHit = Hit;
			break;
		}
	}
	if (!bTargetWasHit)
	{
		return;
	}

	const FEscapeAttackContext Context = BuildActiveAttackContext(TargetActor);

	if (UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime())
	{
		if (!ActiveWindowAttackHandle.IsValid())
		{
			ActiveWindowAttackHandle = Runtime->CreateAttack(Context, AttackWindowSegmentIndex);
		}
		if (ActiveWindowAttackHandle.IsValid())
		{
			Runtime->SubmitDirectHitCandidate(ActiveWindowAttackHandle, TargetHit);
			return;
		}
	}

	if (UEscapeAttackRuntimeComponent::AreCombatActorsFriendly(BossActor, TargetActor))
	{
		return;
	}
	FEscapeAttackCandidate Candidate;
	Candidate.Hit = TargetHit;
	FEscapeAttackHitResolver::Resolve(Context, Candidate, [this]()
	{
		return IsValid(this) && IsActive() && !IsEndingEscapeAbility() && bAttackTraceWindowActive;
	});
}

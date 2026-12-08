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
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "TimerManager.h"

namespace
{
	constexpr float BossTurnTrackingIntervalSeconds = 1.f / 60.f;
	constexpr float BossHitWindowAssistIntervalSeconds = 1.f / 60.f;
	constexpr float BossMeleeMaxSampleSpacing = 14.f;
	constexpr int32 BossMeleeSoftQueryBudget = 256;
	constexpr float BossDefaultCloseRangeTorsoOffsetZ = 96.f;
	constexpr float BossCloseRangeVerticalReachAboveFoot = 220.f;
	constexpr float BossCloseRangeVerticalToleranceBelowFoot = 35.f;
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
	AttackWindowSegmentIndex = 0;
	MeleeWindowOrdinalInSegment = 0;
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

	// 仅在 Ability 生命周期内接收该 Boss 动画发出的窗口与判定事件（使用分部位近战检测委托支持多槽位/多肢体）。
	ASC->OnCombatTraceRequested.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatTraceRequested);
	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowEnd);
	ASC->OnMeleeDetectionChannelWindowBegin.AddDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionBegin);
	ASC->OnMeleeDetectionChannelWindowEnd.AddDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionEnd);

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
	MeleeWindowOrdinalInSegment = 0;
	StopHitWindowAssistTimer();
	EndActiveWindowAttack();
	SetWindowSuperArmorActive(false);

	if (MontageTask)
	{
		StopAbilityMontageTask(MontageTask, false);
	}

	ActiveMoveDef = MoveDef;
	ActiveMontage = Montage;
	const bool bShouldGrantMoveSuperArmor =
		ActiveMoveDef.bGrantSuperArmorDuringMove ||
		(bDrivenByBrain && bGrantDefaultSuperArmorDuringBrainMoves);
	SetMoveSuperArmorActive(bShouldGrantMoveSuperArmor);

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
	MeleeWindowOrdinalInSegment = 0;
	StopTurnTrackingTimer();
	StopHitWindowAssistTimer();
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
		ASC->OnMeleeDetectionChannelWindowBegin.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionBegin);
		ASC->OnMeleeDetectionChannelWindowEnd.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleMeleeDetectionEnd);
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
	UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime();
	if (ActiveWindowAttackHandle.IsValid())
	{
		const FEscapeAttackHandle HandleToClose = ActiveWindowAttackHandle;
		ActiveWindowAttackHandle = FEscapeAttackHandle();
		if (Runtime)
		{
			Runtime->EndAttack(HandleToClose);
		}
	}

	if (!ActiveMeleeWindows.IsEmpty())
	{
		TArray<FActiveBossMeleeWindow> ClosingWindows = MoveTemp(ActiveMeleeWindows);
		ActiveMeleeWindows.Reset();
		if (Runtime)
		{
			for (const FActiveBossMeleeWindow& Window : ClosingWindows)
			{
				if (Window.AttackHandle.IsValid())
				{
					Runtime->EndAttack(Window.AttackHandle);
				}
			}
		}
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
	if (HasActiveMeleeDetectionWindow() || bAttackTraceWindowActive)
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

bool UEscapeBossAttackAbility::IsTargetWithinCloseRangeSector(
	const FBossMoveDefinition& MoveDef,
	const FVector& BossLocation,
	const FVector& BossForward2D,
	float BossCapsuleRadius,
	float BossCapsuleHalfHeight,
	const FVector& TargetLocation,
	float TargetCapsuleRadius,
	float TargetCapsuleHalfHeight)
{
	const float SafeBossRadius = FMath::Max(0.f, BossCapsuleRadius);
	const float SafeTargetRadius = FMath::Max(0.f, TargetCapsuleRadius);
	const float EffectiveReach = MoveDef.CloseRangeReach > 0.f
		? MoveDef.CloseRangeReach
		: (SafeBossRadius + FMath::Max(MoveDef.DetectionRadius * 2.2f, 150.f));

	const FVector ToTarget = TargetLocation - BossLocation;
	const float Dist2D = ToTarget.Size2D();
	if (Dist2D > EffectiveReach + SafeTargetRadius * 0.5f)
	{
		return false;
	}

	// 垂直高度带校验：按双方足底/头顶区间交集判断，避免高空跳离或错层地形误判。
	const float BossFootZ = BossLocation.Z - FMath::Max(0.f, BossCapsuleHalfHeight);
	const float TargetHalfH = TargetCapsuleHalfHeight > 0.f ? TargetCapsuleHalfHeight : 90.f;
	const float TargetFootZ = TargetLocation.Z - TargetHalfH;
	const float TargetHeadZ = TargetLocation.Z + TargetHalfH;
	if (TargetHeadZ < BossFootZ - BossCloseRangeVerticalToleranceBelowFoot ||
		TargetFootZ > BossFootZ + BossCloseRangeVerticalReachAboveFoot)
	{
		return false;
	}

	const FVector ForwardDir = BossForward2D.GetSafeNormal2D();
	const FVector TargetDir = ToTarget.GetSafeNormal2D();
	if (ForwardDir.IsNearlyZero() || TargetDir.IsNearlyZero())
	{
		return MoveDef.MinHalfAngle <= 0.f;
	}

	const float CosAngle = FMath::Clamp(FVector::DotProduct(ForwardDir, TargetDir), -1.f, 1.f);
	const float AbsAngleDeg = FMath::RadiansToDegrees(FMath::Acos(CosAngle));

	if (MoveDef.MinHalfAngle > 0.f)
	{
		const float MaxSector = MoveDef.CloseRangeHalfAngle > 0.f
			? MoveDef.CloseRangeHalfAngle
			: MoveDef.MaxHalfAngle;
		return AbsAngleDeg >= MoveDef.MinHalfAngle && AbsAngleDeg <= FMath::Max(MoveDef.MinHalfAngle, MaxSector);
	}

	float AllowedHalfAngle = MoveDef.CloseRangeHalfAngle > 0.f
		? MoveDef.CloseRangeHalfAngle
		: (MoveDef.MaxHalfAngle >= 175.f ? 180.f : FMath::Clamp(MoveDef.MaxHalfAngle, 55.f, 110.f));

	// 贴胸近乎零距重叠时略放宽侧角容差，避免挤进胸口两侧角度刚过 90° 时穿透免疫。
	if (Dist2D <= SafeBossRadius + SafeTargetRadius + 15.f)
	{
		AllowedHalfAngle = FMath::Max(AllowedHalfAngle, 115.f);
	}
	return AbsAngleDeg <= AllowedHalfAngle;
}

void UEscapeBossAttackAbility::ResolveHitboxChannelsForWindow(
	const FBossMoveDefinition& MoveDef,
	FName RequestedChannelName,
	int32 WindowOrdinalInSegment,
	TArray<FBossHitboxChannel>& OutResolvedChannels)
{
	OutResolvedChannels.Reset();
	const float FallbackRadius = FMath::Max(5.f, MoveDef.DetectionRadius);

	auto AppendNormalizedChannel = [&OutResolvedChannels, FallbackRadius](const FBossHitboxChannel& Source)
	{
		if (Source.StartSocket.IsNone())
		{
			return;
		}
		FBossHitboxChannel Resolved = Source;
		if (Resolved.Radius <= 0.f)
		{
			Resolved.Radius = FallbackRadius;
		}
		OutResolvedChannels.Add(Resolved);
	};

	if (!RequestedChannelName.IsNone())
	{
		// 1. 蒙太奇 ANS 显式指定了部位标识：匹配所有同名通道（支持同一部位如长尾拆成多段胶囊并共享去重）。
		for (const FBossHitboxChannel& Channel : MoveDef.HitboxChannels)
		{
			if (Channel.ChannelName == RequestedChannelName)
			{
				AppendNormalizedChannel(Channel);
			}
		}
		// 2. 若招式表未配置该标识，允许直接在 ANS 中填写骨骼/插槽名作为单点球形扫掠快捷通道。
		if (OutResolvedChannels.IsEmpty())
		{
			FBossHitboxChannel DirectSocketChannel;
			DirectSocketChannel.ChannelName = RequestedChannelName;
			DirectSocketChannel.StartSocket = RequestedChannelName;
			DirectSocketChannel.EndSocket = NAME_None;
			DirectSocketChannel.Radius = FallbackRadius;
			OutResolvedChannels.Add(DirectSocketChannel);
		}
		return;
	}

	// 3. 匿名 ANS（HitboxChannelName 留空）：按段内窗口序号收集全部匹配通道（ActiveWindowIndex < 0 表示全段启用）。
	for (const FBossHitboxChannel& Channel : MoveDef.HitboxChannels)
	{
		if (Channel.ActiveWindowIndex < 0 || Channel.ActiveWindowIndex == WindowOrdinalInSegment)
		{
			AppendNormalizedChannel(Channel);
		}
	}

	// 4. 若招式未配置 HitboxChannels 或当前序号无匹配项，无缝回退至旧单武器插槽配置。
	if (OutResolvedChannels.IsEmpty() && !MoveDef.WeaponStartSocket.IsNone())
	{
		FBossHitboxChannel LegacyWeaponChannel;
		LegacyWeaponChannel.ChannelName = NAME_None;
		LegacyWeaponChannel.StartSocket = MoveDef.WeaponStartSocket;
		LegacyWeaponChannel.EndSocket = MoveDef.WeaponEndSocket;
		LegacyWeaponChannel.Radius = FallbackRadius;
		OutResolvedChannels.Add(LegacyWeaponChannel);
	}
}

void UEscapeBossAttackAbility::StartHitWindowAssistTimer()
{
	StopHitWindowAssistTimer();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			HitWindowAssistTimerHandle,
			this,
			&UEscapeBossAttackAbility::TickHitWindowAssist,
			BossHitWindowAssistIntervalSeconds,
			true);
	}
}

void UEscapeBossAttackAbility::StopHitWindowAssistTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitWindowAssistTimerHandle);
	}
}

void UEscapeBossAttackAbility::TickHitWindowAssist()
{
	if (!IsActive() || IsEndingEscapeAbility())
	{
		StopHitWindowAssistTimer();
		return;
	}

	if (ActiveMoveDef.HitDetectionMode == EBossHitDetectionMode::WeaponSockets)
	{
		if (ActiveMeleeWindows.IsEmpty())
		{
			StopHitWindowAssistTimer();
			return;
		}
		ExecuteCloseRangeInnerHitCheck();
		return;
	}

	if (ActiveMoveDef.HitDetectionMode == EBossHitDetectionMode::AreaSphere)
	{
		if (!bAttackTraceWindowActive)
		{
			StopHitWindowAssistTimer();
			return;
		}
		ExecuteAreaSphereHitCheck();
		return;
	}

	StopHitWindowAssistTimer();
}

void UEscapeBossAttackAbility::ExecuteCloseRangeInnerHitCheck()
{
	if (!IsActive() || IsEndingEscapeAbility() ||
		ActiveMoveDef.HitDetectionMode != EBossHitDetectionMode::WeaponSockets ||
		!ActiveMoveDef.bEnableCloseRangeInnerSweep ||
		ActiveMeleeWindows.IsEmpty())
	{
		return;
	}

	const FEscapeAttackHandle PrimaryHandle = ActiveMeleeWindows[0].AttackHandle;
	AActor* BossActor = GetEscapeAvatarActor();
	UWorld* World = GetWorld();
	UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime();
	if (!IsValid(BossActor) || !World || !Runtime || !PrimaryHandle.IsValid() || !Runtime->IsAttackActive(PrimaryHandle))
	{
		return;
	}

	float BossCapsuleRadius = 72.f;
	float BossCapsuleHalfHeight = 155.f;
	if (const ACharacter* BossChar = Cast<ACharacter>(BossActor))
	{
		if (const UCapsuleComponent* Capsule = BossChar->GetCapsuleComponent())
		{
			BossCapsuleRadius = Capsule->GetScaledCapsuleRadius();
			BossCapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}

	const float EffectiveReach = ActiveMoveDef.CloseRangeReach > 0.f
		? ActiveMoveDef.CloseRangeReach
		: (BossCapsuleRadius + FMath::Max(ActiveMoveDef.DetectionRadius * 2.2f, 150.f));

	const FVector BossLoc = BossActor->GetActorLocation();
	const FVector Forward2D = BossActor->GetActorForwardVector().GetSafeNormal2D();
	const float BossFootZ = BossLoc.Z - BossCapsuleHalfHeight;
	const FVector SweepCenter(BossLoc.X, BossLoc.Y, BossFootZ + BossDefaultCloseRangeTorsoOffsetZ);

	TArray<FHitResult> Hits;
	if (!UEscapeCombatTraceLibrary::SweepCombatTargets(
		World, BossActor, SweepCenter, SweepCenter + FVector(0.f, 0.f, 1.f), EffectiveReach, Hits))
	{
		return;
	}

	for (FHitResult Hit : Hits)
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

		float TargetRadius = 0.f;
		float TargetHalfHeight = 90.f;
		if (const ACharacter* TargetChar = Cast<ACharacter>(HitActor))
		{
			if (const UCapsuleComponent* TargetCapsule = TargetChar->GetCapsuleComponent())
			{
				TargetRadius = TargetCapsule->GetScaledCapsuleRadius();
				TargetHalfHeight = TargetCapsule->GetScaledCapsuleHalfHeight();
			}
		}

		if (!IsTargetWithinCloseRangeSector(
			ActiveMoveDef,
			BossLoc,
			Forward2D,
			BossCapsuleRadius,
			BossCapsuleHalfHeight,
			HitActor->GetActorLocation(),
			TargetRadius,
			TargetHalfHeight))
		{
			continue;
		}

		if (Hit.ImpactPoint.IsNearlyZero())
		{
			Hit.ImpactPoint = HitActor->GetActorLocation();
		}

		Runtime->SubmitDirectHitCandidate(PrimaryHandle, Hit);
		if (!IsActive() || IsEndingEscapeAbility() || !Runtime->IsAttackActive(PrimaryHandle))
		{
			return;
		}
	}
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

	// 将 AOE 球心高度对齐至 Boss 地面上方标准人形躯干高度，避免大体型 Boss 胶囊中心悬空削减地面实际覆盖半径。
	FVector BaseLoc = BossActor->GetActorLocation();
	if (const ACharacter* BossChar = Cast<ACharacter>(BossActor))
	{
		if (const UCapsuleComponent* Capsule = BossChar->GetCapsuleComponent())
		{
			BaseLoc.Z = BaseLoc.Z - Capsule->GetScaledCapsuleHalfHeight() + BossDefaultCloseRangeTorsoOffsetZ;
		}
	}
	const FVector Center = BaseLoc +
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
	int32 MontageInstanceId,
	FName HitboxChannelName)
{
	if (!IsActive() || IsEndingEscapeAbility() ||
		ActiveMoveDef.HitDetectionMode != EBossHitDetectionMode::WeaponSockets)
	{
		return;
	}
	if (!ValidateActiveMontageDetectionWindow(SourceMesh, Animation, ActiveMontage.Get(), MontageInstanceId))
	{
		return;
	}

	const bool bAlreadyActiveForChannel = ActiveMeleeWindows.ContainsByPredicate(
		[MontageInstanceId, HitboxChannelName](const FActiveBossMeleeWindow& Entry)
		{
			return Entry.MontageInstanceId == MontageInstanceId && Entry.ChannelName == HitboxChannelName;
		});
	if (bAlreadyActiveForChannel)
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

	const int32 WindowOrdinal = MeleeWindowOrdinalInSegment;
	TArray<FBossHitboxChannel> Channels;
	ResolveHitboxChannelsForWindow(ActiveMoveDef, HitboxChannelName, WindowOrdinal, Channels);
	if (Channels.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("Boss 近战检测未启动：招式 [%s] 部位 [%s] 无可用检测通道。"),
			*ActiveMoveDef.MoveId.ToString(), *HitboxChannelName.ToString());
		return;
	}

	++AttackWindowSegmentIndex;
	const FEscapeAttackContext Context = BuildActiveAttackContext(nullptr);
	const FEscapeAttackHandle WindowHandle = Runtime->CreateAttack(Context, AttackWindowSegmentIndex);
	if (!WindowHandle.IsValid())
	{
		return;
	}

	const bool bWasEmptyBeforeThisWindow = ActiveMeleeWindows.IsEmpty();
	// 先登记窗口句柄再启动首帧 Sweep，保证若首帧触发弹反同步取消技能，OnEscapeAbilityEnd 也能完整回收句柄。
	FActiveBossMeleeWindow ActiveWindow;
	ActiveWindow.MontageInstanceId = MontageInstanceId;
	ActiveWindow.ChannelName = HitboxChannelName;
	ActiveWindow.AttackHandle = WindowHandle;
	ActiveMeleeWindows.Add(ActiveWindow);

	int32 StartedDetectorCount = 0;
	for (const FBossHitboxChannel& Channel : Channels)
	{
		if (!IsActive() || IsEndingEscapeAbility() || !Runtime->IsAttackActive(WindowHandle))
		{
			break;
		}
		const float EffectiveRadius = FMath::Max(5.f, Channel.Radius > 0.f ? Channel.Radius : ActiveMoveDef.DetectionRadius);
		if (Runtime->AddMeleeWeaponDetection(
			WindowHandle,
			BossMesh,
			Channel.StartSocket,
			Channel.EndSocket,
			EffectiveRadius,
			BossMeleeMaxSampleSpacing,
			BossMeleeSoftQueryBudget))
		{
			++StartedDetectorCount;
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("Boss 近战部位通道启动失败：招式 [%s] 部位 [%s] 骨骼/插槽 [%s -> %s]。"),
				*ActiveMoveDef.MoveId.ToString(),
				*Channel.ChannelName.ToString(),
				*Channel.StartSocket.ToString(),
				*Channel.EndSocket.ToString());
		}
	}

	if (StartedDetectorCount == 0)
	{
		ActiveMeleeWindows.RemoveAll(
			[WindowHandle](const FActiveBossMeleeWindow& Entry)
			{
				return Entry.AttackHandle == WindowHandle;
			});
		if (Runtime->IsAttackActive(WindowHandle))
		{
			Runtime->EndAttack(WindowHandle);
		}
		return;
	}

	bHasEnteredHitWindowThisSegment = true;
	++MeleeWindowOrdinalInSegment;

	if (!IsActive() || IsEndingEscapeAbility() || !Runtime->IsAttackActive(WindowHandle))
	{
		return;
	}

	if (ActiveMoveDef.bEnableCloseRangeInnerSweep && bWasEmptyBeforeThisWindow)
	{
		ExecuteCloseRangeInnerHitCheck();
		if (IsActive() && !IsEndingEscapeAbility() && !ActiveMeleeWindows.IsEmpty())
		{
			StartHitWindowAssistTimer();
		}
	}
}

void UEscapeBossAttackAbility::HandleMeleeDetectionEnd(
	USkeletalMeshComponent* SourceMesh,
	UAnimSequenceBase* Animation,
	int32 MontageInstanceId,
	FName HitboxChannelName)
{
	UEscapeAttackRuntimeComponent* Runtime = GetBossAttackRuntime();
	for (int32 Index = ActiveMeleeWindows.Num() - 1; Index >= 0; --Index)
	{
		if (ActiveMeleeWindows[Index].MontageInstanceId == MontageInstanceId &&
			ActiveMeleeWindows[Index].ChannelName == HitboxChannelName)
		{
			const FEscapeAttackHandle HandleToClose = ActiveMeleeWindows[Index].AttackHandle;
			ActiveMeleeWindows.RemoveAt(Index);
			if (Runtime && HandleToClose.IsValid())
			{
				Runtime->EndAttack(HandleToClose);
			}
			break;
		}
	}

	if (ActiveMeleeWindows.IsEmpty())
	{
		StopHitWindowAssistTimer();
	}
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
		StopHitWindowAssistTimer();
		EndActiveWindowAttack();
		++AttackWindowSegmentIndex;

		if (ActiveMoveDef.HitDetectionMode == EBossHitDetectionMode::AreaSphere)
		{
			ExecuteAreaSphereHitCheck();
			if (IsActive() && !IsEndingEscapeAbility() && bAttackTraceWindowActive)
			{
				StartHitWindowAssistTimer();
			}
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
		StopHitWindowAssistTimer();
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

	if (ActiveMoveDef.HitDetectionMode == EBossHitDetectionMode::WeaponSockets)
	{
		// WeaponSockets 模式统一由 ANS_MeleeWeaponDetection 驱动，防止混配 AN_CombatTrace 落入旧 Sweep。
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

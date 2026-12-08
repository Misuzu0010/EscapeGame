// Fill out your copyright notice in the Description page of Project Settings.


#include "Character/Animation/CharacterAnimInstance.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Character/Components/WindSimulationComponent.h" // 用于获取风力数据
#include "Kismet/KismetMathLibrary.h" // 用于数学计算
#include "Character/Components/ClothLODControllerComponent.h"
#include "Character/Components/SprintComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_StateMachine.h"
#include "AnimNodes/AnimNode_BlendSpacePlayer.h"

namespace
{
	/** 循环动画中离线生成的停步起播位置曲线。 */
	const FName YunoStopEntryCurveName(TEXT("Yuno_StopEntryPhase"));
	/** 与现有状态机对应的停步状态名称。 */
	const FName RunEndStateName(TEXT("Run_End"));
}

void UCharacterAnimInstance::NativeInitializeAnimation()
{
    UAnimInstance::NativeInitializeAnimation();
    LocomotionTransitionPolicy = ECharacterLocomotionTransitionPolicy::AllowAll;
    bJumpedFromRunLoop = false;
    bWasMovingOnGround = false;
	PendingDodgeRunPhase = -1.f;
	StopGroundSpeed = 0.f;
	StopLocomotionAngle = 0.f;
    // 缓存所有者，只会执行一次
    OwnerCharacter = Cast<ACharacter>(GetOwningActor());

	RunStopEntryPhase = -1.f;
	RunStopSourceStateIndex = INDEX_NONE;
	RunStopPlayerNodeIndex = GetInstanceAssetPlayerIndex(DodgeRunStateMachineName, RunEndStateName);
	if (RunStopPlayerNodeIndex != INDEX_NONE)
	{
		if (const FBakedAnimationStateMachine* Description = GetStateMachineInstanceDesc(DodgeRunStateMachineName))
		{
			RunStopSourceStateIndex = Description->States.IndexOfByPredicate([this](const FBakedAnimationState& State)
			{
				return State.StateName == DodgeRunLoopStateName;
			});
			if (RunStopSourceStateIndex != INDEX_NONE)
			{
				FName ExistingBindingName;
				if (!HasNativeStateEntryBinding(DodgeRunStateMachineName, RunEndStateName, ExistingBindingName))
				{
					AddNativeStateEntryBinding(DodgeRunStateMachineName, RunEndStateName,
						FOnGraphStateChanged::CreateUObject(this, &ThisClass::OnRunStopEntered));
				}
			}
		}
	}
    
    if (OwnerCharacter)
    {
        MovementComponent = OwnerCharacter->GetCharacterMovement();

        WindComponent = OwnerCharacter->FindComponentByClass<UWindSimulationComponent>();

        // 【新增】获取我们的布料LOD控制器
		ClothLODComponent = OwnerCharacter->FindComponentByClass<UClothLODControllerComponent>();
        
        SprintComp=OwnerCharacter->FindComponentByClass<USprintComponent>();
		CachedASC = OwnerCharacter->FindComponentByClass<UEscapeAbilitySystemComponent>();
		CombatArbiterComp = OwnerCharacter->FindComponentByClass<UCombatActionArbiterComponent>();
    }
}

void UCharacterAnimInstance::OnRunStopEntered(const FAnimNode_StateMachine&, int32 PreviousState, int32)
{
	if (PreviousState != RunStopSourceStateIndex || RunStopEntryPhase <= 0.f)
	{
		return;
	}

	FAnimInstanceProxy& Proxy = GetProxyOnAnyThread<FAnimInstanceProxy>();
	if (FAnimNode_BlendSpacePlayer* Player = Proxy.GetMutableNodeFromIndex<FAnimNode_BlendSpacePlayer>(RunStopPlayerNodeIndex))
	{
		// BlendSpace 播放时间用 0–1 表示；此后仍由播放器正常推进到片尾。
		Player->SetAccumulatedTime(RunStopEntryPhase);
		Player->SnapToPosition(FVector(StopGroundSpeed, StopLocomotionAngle, 0.f));
	}
}

void UCharacterAnimInstance::SetLocomotionTransitionPolicy(
	ECharacterLocomotionTransitionPolicy NewPolicy)
{
	LocomotionTransitionPolicy = NewPolicy;
}

bool UCharacterAnimInstance::CanTransitionGroundLocomotion() const
{
	return LocomotionTransitionPolicy == ECharacterLocomotionTransitionPolicy::AllowAll;
}

bool UCharacterAnimInstance::CanTransitionJumpLocomotion() const
{
	return LocomotionTransitionPolicy != ECharacterLocomotionTransitionPolicy::BlockAllTransitions;
}

bool UCharacterAnimInstance::QueueDodgeRunHandoff(float NormalizedPhase)
{
	if (!FMath::IsFinite(NormalizedPhase) || NormalizedPhase < 0.f || NormalizedPhase >= 1.f ||
		!CanTransitionGroundLocomotion())
	{
		return false;
	}
	// GameThread 访问器等待上一轮并行动画工作完成；这里只查索引，不改变节点。
	FAnimInstanceProxy& Proxy = GetProxyOnGameThread<FAnimInstanceProxy>();
	// 使用 AnimInstance 的公共封装；Proxy 上对应的两个查询接口是 protected。
	DodgeRunMachineNodeIndex = GetStateMachineIndex(DodgeRunStateMachineName);
	const FBakedAnimationStateMachine* Description = GetStateMachineInstanceDesc(DodgeRunStateMachineName);
	DodgeRunStateIndex = Description ? Description->States.IndexOfByPredicate(
		[this](const FBakedAnimationState& State) { return State.StateName == DodgeRunLoopStateName; }) : INDEX_NONE;
	DodgeRunPlayerNodeIndex = Proxy.GetInstanceAssetPlayerIndex(DodgeRunStateMachineName, DodgeRunLoopStateName);
	const FAnimNode_StateMachine* Machine = Proxy.GetStateMachineInstanceFromName(DodgeRunStateMachineName);
	if (DodgeRunMachineNodeIndex == INDEX_NONE || DodgeRunStateIndex == INDEX_NONE ||
		!Machine || Machine->GetCurrentState() == INDEX_NONE ||
		!Proxy.GetMutableNodeFromIndex<FAnimNode_BlendSpacePlayer>(DodgeRunPlayerNodeIndex))
	{
		return false;
	}
	PendingDodgeRunPhase = NormalizedPhase;
	return true;
}

void UCharacterAnimInstance::ApplyDodgeRunHandoff()
{
	if (PendingDodgeRunPhase < 0.f)
	{
		return;
	}
	const float Phase = PendingDodgeRunPhase;
	PendingDodgeRunPhase = -1.f;
	// 松方向、受击、离地或其他动作限制发生在交接和动画更新之间时，丢弃请求。
	if (!bIsRunning || bIsStunned || bIsFalling || !CanTransitionGroundLocomotion())
	{
		return;
	}
	FAnimInstanceProxy& Proxy = GetProxyOnAnyThread<FAnimInstanceProxy>();
	FAnimNode_StateMachine* Machine = Proxy.GetMutableNodeFromIndex<FAnimNode_StateMachine>(DodgeRunMachineNodeIndex);
	FAnimNode_BlendSpacePlayer* Player = Proxy.GetMutableNodeFromIndex<FAnimNode_BlendSpacePlayer>(DodgeRunPlayerNodeIndex);
	if (!Machine || !Player)
	{
		return;
	}
	if (Machine->GetCurrentState() != DodgeRunStateIndex)
	{
		FAnimationTransitionBetweenStates Transition;
		Transition.PreviousState = Machine->GetCurrentState();
		Transition.NextState = DodgeRunStateIndex;
		Transition.CrossfadeDuration = 0.f;
		// 基础姿势直接准备为 RunLoop，外层 Slot 已承担可配置的交接混合。
		Machine->TransitionToState(FAnimationUpdateContext(&Proxy, 0.f), Transition);
	}
	// BlendSpace 的累计时间是 0–1，而非秒；只重定位这一次，不持续锁住脚步。
	Player->SetAccumulatedTime(Phase);
	Player->SnapToPosition(FVector(GroundSpeed, LocomotionAngle, 0.f));
}

// ==========================================
// 基础写法：在游戏线程更新 (Game Thread)
// 逻辑：【绝对安全】在这里只做一件事：从组件提取数据并存入 Cached 变量！绝不做复杂运算！
// ==========================================

void UCharacterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    UAnimInstance::NativeUpdateAnimation(DeltaSeconds);

	// 在游戏线程缓存世界时间，供 NativeThreadSafeUpdateAnimation 并行线程无锁读取。
	if (const UWorld* World = GetWorld())
	{
		CachedWorldTimeSeconds = World->GetTimeSeconds();
	}

    // 1. 安全提取速度，存入普通变量
    if (MovementComponent)
    {
		// 保存上一轮已用于移动姿势的参数。松键这一帧物理速度可能已经大幅衰减，
		// 不能用它重新选走路停步；停步期间不再刷新，重新移动后自然更新。
		if (bShouldMove && !bIsFalling)
		{
			StopGroundSpeed = GroundSpeed;
			StopLocomotionAngle = LocomotionAngle;
		}
        CachedVelocity = MovementComponent->Velocity;
		VerticalVelocity = CachedVelocity.Z;
		GroundSpeed = CachedVelocity.Size2D();
		const bool bWasFalling = bIsFalling;
		const bool bNowFalling = MovementComponent->IsFalling();
		bShouldMove = (MovementComponent->GetCurrentAcceleration().Size2D() > 0.f) && (GroundSpeed > 3.0f);

		// 在离地的第一帧锁存起跳来源，避免落地后输入变化覆盖起跳前状态。
		if (!bWasFalling && bNowFalling)
		{
			bJumpedFromRunLoop = bWasMovingOnGround;
		}
		bIsFalling = bNowFalling;

		// 松键时读取最后一次已经输出的循环姿势。曲线是离线逐帧匹配的结果，
		// 运行时无需逐帧采样序列，也不会等到下一次落脚才响应松键。
		RunStopEntryPhase = -1.f;
		if (!bShouldMove && !bIsFalling && RunStopSourceStateIndex != INDEX_NONE)
		{
			float MatchedPhase = 0.f;
			if (GetCurveValue(YunoStopEntryCurveName, MatchedPhase) && FMath::IsFinite(MatchedPhase))
			{
				RunStopEntryPhase = FMath::Clamp(MatchedPhase, 0.f, 0.5f);
			}
		}

		// 只在地面更新来源缓存；空中和 Jump_End 期间保留本次跳跃的来源值。
		if (!bNowFalling)
		{
			bWasMovingOnGround = bShouldMove;
		}
        if (SprintComp.IsValid())
        {
            // 用你写好的状态判断，直接驱动动画蓝图的变量
            bIsRunning = SprintComp->ReturnSprintState();
			if (PendingDodgeRunPhase >= 0.f && (!bIsRunning || !SprintComp->IsSprintRequested() ||
				!SprintComp->CanStartSprintingAfterDodge() || GetCurrentActiveMontage()))
			{
				PendingDodgeRunPhase = -1.f;
			}
			if (PendingDodgeRunPhase >= 0.f && bIsRunning && !bNowFalling)
			{
				bShouldMove = true;
			}
        }
        else
        {
            // 容错降级逻辑
            bIsRunning = bShouldMove && (GroundSpeed > 300.0f);
        }
        CachedRotation = OwnerCharacter->GetActorRotation();
    }
	// 仅在独立眩晕（State.Debuff.Stun）期间为 true，HitBreak（State.Debuff.HitBreak）与 Parried 不会误触发 ABP MainLocomotion::Stunned。
	bIsStunned = CachedASC.IsValid() && CachedASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun);
	bIsCrouching = OwnerCharacter && OwnerCharacter->bIsCrouched;
	bIsInCombat = CombatArbiterComp.IsValid() && CombatArbiterComp->IsInCombat();

    // 2. 安全提取风力，弱指针必须用 IsValid() 判断
    if (WindComponent.IsValid())
    {
		float KawaiiMultiplier = 5.0f;// 这个值可以根据需要调整，增加风力的影响程度
        KawaiiWind = WindComponent->GetfinalWind()*KawaiiMultiplier;
    }
    if (ClothLODComponent.IsValid())
    {
        CachedClothLODFactor = ClothLODComponent->GetLODFactor();
    }
}

void UCharacterAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaTime)
{
    UAnimInstance::NativeThreadSafeUpdateAnimation(DeltaTime);
    
    const float Speed = CachedVelocity.Size2D();
    const float BounceSpeedSpan = HairRunBounceMaxSpeed - HairRunBounceMinSpeed;
    const float SpeedAlpha = (BounceSpeedSpan > KINDA_SMALL_NUMBER)
        ? FMath::Clamp((Speed - HairRunBounceMinSpeed) / BounceSpeedSpan, 0.0f, 1.0f)
        : (Speed >= HairRunBounceMaxSpeed ? 1.0f : 0.0f);
    const float BounceZ = FMath::Sin(CachedWorldTimeSeconds * HairRunBounceFrequency * TWO_PI) * HairRunBounceStrength * SpeedAlpha;
    HairRunBounceForce = FVector(0.f, 0.f, BounceZ);
    const float TargetDamping = (Speed > 10.0f) ? HairDampingHighSpeed : HairDampingLowSpeed;
    RuntimeHairDamping = FMath::FInterpTo(RuntimeHairDamping, TargetDamping, DeltaTime, 5.0f);
    float TargetPhysicsAlpha = 1.0f;
	//传送检测：如果速度过快，直接关闭物理模拟，防止布料乱飞
    if (Speed > 2000.0f)
    {
        PhysicsAlpha = 0.0f;
    }
    else
    {
        // 使用缓存的 LOD Factor，不再调用外部组件的方法
        float LODMultiplier = 1.0f - CachedClothLODFactor;
        TargetPhysicsAlpha *= LODMultiplier;
    }
    PhysicsAlpha = FMath::FInterpTo(PhysicsAlpha, TargetPhysicsAlpha, DeltaTime, 2.0f);
    
    if (GroundSpeed > 3.0f && AuthoredRunSpeed > KINDA_SMALL_NUMBER)
    {
        // 限制倍率范围，防止动画抽搐 (0.5倍到2.0倍之间)
        LocomotionPlayRate = FMath::Clamp(GroundSpeed / AuthoredRunSpeed, 0.5f, 2.0f);
    }
    else
    {
        LocomotionPlayRate = 1.0f;
    }
    // 2. 线程安全的局部移动角度计算 (替代 CalculateDirection)
    // 逻辑：使用四元数逆变换，将世界空间的 Velocity 转换到角色的局部空间
    if (GroundSpeed > 3.0f)
    {
        FVector LocalVelocity = CachedRotation.UnrotateVector(CachedVelocity);
        
        // 利用 Atan2 计算出 X 和 Y 的夹角，并转换为角度 (-180 到 180)
        // 这样计算完全脱离了引擎的 Actor 引用，完美线程安全！
        LocomotionAngle = FMath::RadiansToDegrees(FMath::Atan2(LocalVelocity.Y, LocalVelocity.X));
    }
	ApplyDodgeRunHandoff();
};

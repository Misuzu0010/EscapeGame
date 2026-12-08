// Fill out your copyright notice in the Description page of Project Settings.


#include "Character/Components/StateMachineComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

// Sets default values for this component's properties
UStateMachineComponent::UStateMachineComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	CurrentState = ECharacterState::Idle;
	// ...
}
// Called when the game starts
void UStateMachineComponent::BeginPlay()
{
	Super::BeginPlay();
	BindPostureChangeDelegate();
}

void UStateMachineComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEscapeAbilitySystemComponent* ASC = BoundPostureASC.Get())
	{
		if (PostureChangedDelegateHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetPostureAttribute())
				.Remove(PostureChangedDelegateHandle);
		}
	}
	BoundPostureASC.Reset();
	PostureChangedDelegateHandle.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_Stun);
	}
	ClearHitReaction();
	ClearKnockDown(true);
	ClearAirLargeHitChain(true);
	RestoreMoveInputAfterHardControl();
	Super::EndPlay(EndPlayReason);
}


// Called every frame
void UStateMachineComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TryFinishKnockDownLoop();
	TryProgressAirLargeHitChain();
}

void UStateMachineComponent::SetState(ECharacterState NewState)
{
	// Block 必须经受击流程进入，确保同时启动后摇和退出计时。
	if (NewState != ECharacterState::Block)
	{
		SetStateInternal(NewState, false);
	}
}

void UStateMachineComponent::SyncMirrorStateFromArbiter(ECharacterState NewMirrorState)
{
	// 只更新面向 AnimBP 的只读镜像，绝不干涉被动反应执行态或短路 ApplyDeath()。
	if (CurrentState == NewMirrorState || bDeathApplied)
	{
		return;
	}

	const ECharacterState OldState = CurrentState;
	CurrentState = NewMirrorState;
	if (OnStateChanged.IsBound())
	{
		OnStateChanged.Broadcast(NewMirrorState, OldState);
	}
}

void UStateMachineComponent::ExecuteDeathShutdown()
{
	// 保留本组件持有的输入锁，组件结束或复活时成对归还。
	LockMoveInputForHardControl();
	ACharacter* OwnCharacter = Cast<ACharacter>(GetOwner());
	if (OwnCharacter)
	{
		// 死亡状态是最高优先级状态，进入后立即停止角色移动，避免死亡后继续滑行或响应输入。
		UCharacterMovementComponent* CharMoveComp = OwnCharacter->GetCharacterMovement();
		if (CharMoveComp)
		{
			CharMoveComp->DisableMovement();
			CharMoveComp->StopMovementImmediately();
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("进入死亡状态时未找到 CharacterMovementComponent：Owner=%s。"), *GetNameSafe(OwnCharacter));
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("进入死亡状态时 Owner 不是 ACharacter：Owner=%s。"), *GetNameSafe(GetOwner()));
	}
}

void UStateMachineComponent::SetStateInternal(ECharacterState NewState, bool bFinishedBlockRecovery)
{
	if (CurrentState == NewState && !(NewState == ECharacterState::Dead && !bDeathApplied))
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("状态切换被忽略：已经处于 %s。"), *UEnum::GetValueAsString(CurrentState));
		return;
	}

	ECharacterState OldState = CurrentState;

	//状态保护逻辑
	//如果已经完成真实死亡收尾，不能切换到其他状态（仅 ResetForRespawn 可解封）
	if (bDeathApplied || (CurrentState == ECharacterState::Dead && NewState != ECharacterState::Dead))
	{
		UE_LOG(LogTemp, Warning, TEXT("状态切换被拒绝：角色已经死亡，无法从 %s 切换到 %s。"),
			*UEnum::GetValueAsString(CurrentState),
			*UEnum::GetValueAsString(NewState));
		return;
	}

	// 眩晕结束后可恢复站立或移动；倒地和死亡仍可抢占。
	if (CurrentState == ECharacterState::Stunned && NewState != ECharacterState::Dead &&
		NewState != ECharacterState::Idle && NewState != ECharacterState::Moving &&
		NewState != ECharacterState::KnockDown)
	{
		UE_LOG(LogTemp, Warning, TEXT("状态切换被拒绝：眩晕状态只能恢复 Idle/Moving、进入 KnockDown 或 Dead，当前请求=%s。"),
			*UEnum::GetValueAsString(NewState));
		return;
	}

	if (CurrentState == ECharacterState::KnockDown && NewState != ECharacterState::Dead && NewState != ECharacterState::Idle)
	{
		UE_LOG(LogTemp, Warning, TEXT("状态切换被拒绝：倒地状态只能恢复 Idle 或进入 Dead，当前请求=%s。"),
			*UEnum::GetValueAsString(NewState));
		return;
	}

	if (CurrentState == ECharacterState::HitReact && NewState != ECharacterState::Dead &&
		NewState != ECharacterState::Idle && NewState != ECharacterState::Moving &&
		NewState != ECharacterState::Stunned && NewState != ECharacterState::KnockDown &&
		NewState != ECharacterState::Block)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("状态切换被拒绝：HitReact 期间忽略普通移动/攻击状态请求，当前请求=%s。"),
			*UEnum::GetValueAsString(NewState));
		return;
	}
	if (CurrentState == ECharacterState::Block && NewState != ECharacterState::Dead &&
		NewState != ECharacterState::Stunned && NewState != ECharacterState::KnockDown &&
		!bFinishedBlockRecovery)
	{
		return;
	}
	if (bStunActive || CurrentState == ECharacterState::Stunned)
	{
		bStunActive = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TimerHandle_Stun);
		}
		if (NewState == ECharacterState::Idle || NewState == ECharacterState::Moving)
		{
			RestoreMoveInputAfterHardControl();
		}
	}
	if (bHitReactionActive || CurrentState == ECharacterState::HitReact || CurrentState == ECharacterState::Block)
	{
		bResumeAirLargeHitAfterHitBreak = false;
		ClearHitReaction();
		if (NewState == ECharacterState::Dead)
		{
			LockMoveInputForHardControl();
		}
	}
	if ((bKnockDownActive || CurrentState == ECharacterState::KnockDown) && NewState != ECharacterState::KnockDown)
	{
		ClearKnockDown(NewState != ECharacterState::Dead);
	}
	if (NewState == ECharacterState::Dead || NewState == ECharacterState::KnockDown)
	{
		ClearAirLargeHitChain(true);
	}

	//更新状态镜像
	CurrentState = NewState;

	//广播状态变化事件
	if (OldState != NewState && OnStateChanged.IsBound())
	{
		OnStateChanged.Broadcast(NewState, OldState);
	}
	if (NewState == ECharacterState::KnockDown)
	{
		StartKnockDown();
	}

	if (NewState == ECharacterState::Dead)
	{
		if (!bDeathApplied)
		{
			bDeathApplied = true;
			ExecuteDeathShutdown();
		}
	}
	else if (NewState == ECharacterState::Idle && OldState == ECharacterState::KnockDown)
	{
		RestoreMoveInputAfterHardControl();
	}
}

void UStateMachineComponent::RequestDamageReaction(
	const FCombatDamageContext& DamageContext,
	const FCombatDamageResult& DamageResult)
{
	FDamageReactionSelection Selection;
	Selection.HitSize = DamageContext.HitSize;
	const bool bIsParry = DamageContext.ActionTag == EscapeGameplayTags::Ability_Combat_Parry;
	if (bIsParry && !DamageResult.bPostureDamageApplied && !BlockHitBreakMontage)
	{
		// 未装配被弹反后摇的角色继续沿用原规则，不为零架势伤害额外启动普通受击。
		return;
	}

	AActor* OwnerActor = GetOwner();
	UEscapeAbilitySystemComponent* AbilitySystem = OwnerActor
		? OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	const UEscapeAttributeSet* Attributes = AbilitySystem
		? AbilitySystem->GetSet<UEscapeAttributeSet>()
		: nullptr;
	const float CurrentPosture = Attributes ? Attributes->GetPosture() : -1.f;
	const float PreviousPosture = CurrentPosture >= 0.f
		? CurrentPosture + DamageResult.ActualPostureDamage
		: -1.f;
	BindPostureChangeDelegate(PreviousPosture);
	if (OwnerActor && IsValid(DamageContext.InstigatorActor) && DamageContext.InstigatorActor != OwnerActor)
	{
		FVector ToSource = DamageContext.InstigatorActor->GetActorLocation() - OwnerActor->GetActorLocation();
		ToSource.Z = 0.f;
		const FVector Forward = OwnerActor->GetActorForwardVector().GetSafeNormal2D();
		ToSource = ToSource.GetSafeNormal2D();
		if (!Forward.IsNearlyZero() && !ToSource.IsNearlyZero())
		{
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(
				FVector::CrossProduct(Forward, ToSource).Z,
				FVector::DotProduct(Forward, ToSource)));
			const float AbsoluteAngle = FMath::Abs(Angle);
			if (AbsoluteAngle <= 45.f)
			{
				Selection.Direction = EDamageReactionDirection::Front;
			}
			else if (AbsoluteAngle >= 135.f)
			{
				Selection.Direction = EDamageReactionDirection::Back;
			}
			else
			{
				Selection.Direction = Angle > 0.f
					? EDamageReactionDirection::Right
					: EDamageReactionDirection::Left;
			}
		}
	}
	if (bPostureReactionEnabled && !Attributes)
	{
		UE_LOG(LogTemp, Error, TEXT("受击规则配置错误：%s 启用了架势反应，但没有可读取的 EscapeAttributeSet。"),
			*GetNameSafe(OwnerActor));
	}
	if (bPostureReactionEnabled && Attributes && HitBreakThreshold > 0.f &&
		CurrentPosture > HitBreakThreshold)
	{
		bHitBreakTriggered = false;
	}

	UCombatActionArbiterComponent* Arbiter = OwnerActor
		? OwnerActor->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr;
	const float PostureRatio = (Attributes && Attributes->GetMaxPosture() > 0.f)
		? (DamageResult.ActualPostureDamage / Attributes->GetMaxPosture())
		: 0.f;

	const bool bHasBlockReaction = (bHitReactionActive && ActiveDamageReactionType == EDamageReactionType::Block) ||
		CurrentState == ECharacterState::Block;
	const bool bHasHitBreakReaction = bHitReactionActive && ActiveDamageReactionType == EDamageReactionType::HitBreak;
	const bool bHasStandaloneStun = bStunActive ||
		(!bHitReactionActive && (CurrentState == ECharacterState::Stunned ||
		 (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(EscapeGameplayTags::State_Debuff_Stun))));

	if (DamageResult.bKilled || (Attributes && Attributes->GetHealth() <= 0.f) || bDeathApplied || CurrentState == ECharacterState::Dead)
	{
		if (Arbiter && AbilitySystem && AbilitySystem->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred))
		{
			// 处决/抓投演出锁期间延后致死结算，待锁解除后由仲裁器被动栈执行。
			Arbiter->RequestDeferredDeath();
			return;
		}
		const bool bWasKnockedDown = bKnockDownActive || CurrentState == ECharacterState::KnockDown || bPendingKnockDownDeathContext;
		if (Arbiter)
		{
			Arbiter->EnterPassiveReactionState(
				EDamageReactionType::Death, DamageContext.ActionTag, DamageContext.InstigatorActor, PostureRatio, false);
		}
		Selection.ReactionType = EDamageReactionType::Death;
		ClearAirLargeHitChain(true);
		UAnimMontage* KnockDownDeathMontage = bWasKnockedDown
			? GetKnockDownDeathMontage(Selection.Direction)
			: nullptr;
		UAnimMontage* StandingDeathMontage = bWasKnockedDown
			? nullptr
			: (Selection.HitSize == ECombatHitSize::Large ? LargeHitDeathMontage : NormalHitDeathMontage);
		Selection.ReactionMontage = bWasKnockedDown ? KnockDownDeathMontage : StandingDeathMontage;
		if (!bDeathApplied)
		{
			ApplyDeath();
		}
		bPendingKnockDownDeathContext = false;
		if (Selection.ReactionMontage)
		{
			if (ACharacter* OwnerCharacter = Cast<ACharacter>(OwnerActor))
			{
				OwnerCharacter->PlayAnimMontage(Selection.ReactionMontage);
			}
		}
	}
	else if (bKnockDownActive || CurrentState == ECharacterState::KnockDown)
	{
		Selection.ReactionType = EDamageReactionType::KnockDown;
		Selection.bShouldStartReaction = false;
	}
	else if (bPostureReactionEnabled && Attributes && DamageResult.bPostureDamageApplied &&
		PreviousPosture > 0.f && CurrentPosture <= 0.f && bKnockDownArmed)
	{
		// 处决锁等被动互斥由 Arbiter 裁定，接受后原子取消所有冲突主动能力再播放倒地。
		if (!Arbiter || Arbiter->EnterPassiveReactionState(
			EDamageReactionType::KnockDown, DamageContext.ActionTag, DamageContext.InstigatorActor, PostureRatio, false))
		{
			// 每次架势轮次只触发一次倒地，越过恢复阈值后才重新授权。
			bKnockDownArmed = false;
			Selection.ReactionType = EDamageReactionType::KnockDown;
			ClearAirLargeHitChain(true);
			bStunActive = false;
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(TimerHandle_Stun);
			}
			ClearHitReaction();
			RestoreMoveInputAfterHardControl();
			SetState(ECharacterState::KnockDown);
		}
		else
		{
			Selection.bShouldStartReaction = false;
		}
	}
	else if (bHasStandaloneStun)
	{
		// 独立眩晕期间不再被低等级普通受击或重复受击串扰，保留现有眩晕计时。
		Selection.ReactionType = EDamageReactionType::Stun;
		Selection.bShouldStartReaction = false;
	}
	else if (bHasBlockReaction)
	{
		// 被弹反后摇期间正常结算数值，但普通受击、破势与再次弹反不重播、不续期。
		Selection.ReactionType = EDamageReactionType::Block;
		Selection.bShouldStartReaction = false;
	}
	else if (bIsParry && BlockHitBreakMontage)
	{
		Selection.ReactionType = EDamageReactionType::Block;
		Selection.ReactionMontage = BlockHitBreakMontage;
	}
	else if (bHasHitBreakReaction)
	{
		// 已处于破势硬直期间不被普通 Hit 覆盖或降级，保留当前破势硬直。
		Selection.ReactionType = EDamageReactionType::HitBreak;
		Selection.bShouldStartReaction = false;
	}
	else if (bPostureReactionEnabled && DamageResult.bPostureDamageApplied && Attributes)
	{
		if (HitBreakThreshold <= 0.f)
		{
			UE_LOG(LogTemp, Error, TEXT("受击规则配置错误：%s 启用了架势反应，但 HitBreakThreshold 未配置为正数。"),
				*GetNameSafe(OwnerActor));
		}
		else
		{
			if (CurrentPosture < HitBreakThreshold && PreviousPosture >= HitBreakThreshold && !bHitBreakTriggered)
			{
				Selection.ReactionType = EDamageReactionType::HitBreak;
				Selection.ReactionMontage = HitBreakMontage;
				bHitBreakTriggered = true;
			}
		}
	}
	else if (bHitReactionActive || CurrentState == ECharacterState::HitReact)
	{
		Selection.ReactionType = ActiveDamageReactionType;
		Selection.bShouldStartReaction = false;
	}
	if ((bHitReactionActive || CurrentState == ECharacterState::HitReact) && Selection.ReactionType == EDamageReactionType::Hit)
	{
		Selection.ReactionType = ActiveDamageReactionType;
		Selection.bShouldStartReaction = false;
	}

	if (Selection.ReactionType == EDamageReactionType::Hit)
	{
		const ACharacter* OwnerCharacter = Cast<ACharacter>(OwnerActor);
		const UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
		Selection.bAirborneLargeHit = Selection.HitSize == ECombatHitSize::Large && Movement &&
			Movement->IsFalling() && AirLargeHitToAirMontage && AirLargeHitFloorLoopMontage && AirLargeHitFloorEndMontage;
		Selection.ReactionMontage = Selection.bAirborneLargeHit
			? AirLargeHitToAirMontage.Get()
			: GetHitReactionMontage(Selection.HitSize, Selection.Direction);
	}
	if (ActiveAirLargeHitStage != EAirLargeHitStage::Inactive && Selection.ReactionType == EDamageReactionType::Hit)
	{
		Selection.bShouldStartReaction = false;
	}
	if (ActiveAirLargeHitStage != EAirLargeHitStage::Inactive && Selection.ReactionType == EDamageReactionType::HitBreak)
	{
		const ACharacter* OwnerCharacter = Cast<ACharacter>(OwnerActor);
		const UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
		bResumeAirLargeHitAfterHitBreak = Movement && Movement->IsFalling();
		ClearAirLargeHitChain(false);
	}
	if (Selection.bShouldStartReaction &&
		(Selection.ReactionType == EDamageReactionType::Hit || Selection.ReactionType == EDamageReactionType::HitBreak ||
		 Selection.ReactionType == EDamageReactionType::Block))
	{
		if (Arbiter && !Arbiter->EnterPassiveReactionState(
			Selection.ReactionType, DamageContext.ActionTag, DamageContext.InstigatorActor, PostureRatio, false))
		{
			// 持 SuperArmor/HyperArmor 或处于处决锁定时，分流至叠加反应并保留当前动作，不触发全身打断。
			Selection.bShouldStartReaction = false;
		}
		else
		{
			StartHitReaction(Selection);
		}
	}

	OnDamageReactionRequested.Broadcast(DamageContext, DamageResult);
	OnDamageReactionSelected.Broadcast(DamageContext, DamageResult, Selection);
}

void UStateMachineComponent::ApplyStun(float Duration)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("眩晕申请被拒绝：Duration 必须为有限正数，Duration=%.2f。"), Duration);
		return;
	}
	if (bDeathApplied || CurrentState == ECharacterState::Dead)
	{
		UE_LOG(LogTemp, Warning, TEXT("眩晕申请被拒绝：角色已经死亡，Duration=%.2f。"), Duration);
		return;
	}
	if (bKnockDownActive || CurrentState == ECharacterState::KnockDown)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("眩晕申请被忽略：角色处于 KnockDown，Duration=%.2f。"), Duration);
		return;
	}
	if (bStunActive || (CurrentState == ECharacterState::Stunned && !bHitReactionActive))
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("眩晕申请被忽略：保留当前 Stun 状态和计时器，Duration=%.2f。"), Duration);
		return;
	}

	if (AActor* OwnerActor = GetOwner())
	{
		if (UCombatActionArbiterComponent* Arbiter = OwnerActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			if (!Arbiter->EnterPassiveReactionState(EDamageReactionType::Stun, FGameplayTag::EmptyTag, nullptr, 0.f, false))
			{
				return;
			}
		}
	}

	ClearHitReaction();
	if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
	{
		OwnerCharacter->StopAnimMontage();
	}
	bStunActive = true;
	SetState(ECharacterState::Stunned);
	LockMoveInputForHardControl();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TimerHandle_Stun, this, &UStateMachineComponent::OnStunFinished, Duration, false);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("眩晕计时器启动失败：World 为空，Duration=%.2f。"), Duration);
		OnStunFinished();
	}
}

void UStateMachineComponent::ApplyDeath()
{
	// 使用独立 bDeathApplied 幂等保护，绝不被 SyncMirrorStateFromArbiter 提前写入的 Dead 镜像短路。
	if (bDeathApplied)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("死亡申请被忽略：角色已完成死亡停机收尾。"));
		return;
	}
	bDeathApplied = true;
	bPendingKnockDownDeathContext = bKnockDownActive || CurrentState == ECharacterState::KnockDown;
	bStunActive = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_Stun);
	}
	ClearHitReaction();
	ClearKnockDown(false);
	ClearAirLargeHitChain(true);
	ExecuteDeathShutdown();

	const ECharacterState OldState = CurrentState;
	CurrentState = ECharacterState::Dead;
	if (OldState != ECharacterState::Dead && OnStateChanged.IsBound())
	{
		OnStateChanged.Broadcast(ECharacterState::Dead, OldState);
	}
}

void UStateMachineComponent::CancelActivePassiveReactions()
{
	bStunActive = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_Stun);
	}
	ClearHitReaction();
	ClearKnockDown(true);
	ClearAirLargeHitChain(true);
	if (!bDeathApplied)
	{
		RestoreMoveInputAfterHardControl();
	}
}

void UStateMachineComponent::ResetForRespawn()
{
	bDeathApplied = false;
	bHitReactionActive = false;
	bStunActive = false;
	bKnockDownActive = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_Stun);
		World->GetTimerManager().ClearTimer(TimerHandle_HitReaction);
		World->GetTimerManager().ClearTimer(TimerHandle_KnockDownLoopMinimum);
	}
	ClearHitReaction();
	ClearKnockDown(true);
	ClearAirLargeHitChain(true);
	RestoreMoveInputAfterHardControl();
	bPendingKnockDownDeathContext = false;
	bHitBreakTriggered = false;
	bKnockDownArmed = true;

	if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* CharMoveComp = OwnerCharacter->GetCharacterMovement();
			CharMoveComp && CharMoveComp->MovementMode == MOVE_None)
		{
			CharMoveComp->SetMovementMode(MOVE_Walking);
		}
	}

	const ECharacterState OldState = CurrentState;
	CurrentState = ECharacterState::Idle;
	if (OldState != ECharacterState::Idle && OnStateChanged.IsBound())
	{
		OnStateChanged.Broadcast(ECharacterState::Idle, OldState);
	}
}

void UStateMachineComponent::OnStunFinished()
{
	// 只有当前仍由本组件持有眩晕态且未死亡时才恢复。
	if (!bDeathApplied && (bStunActive || CurrentState == ECharacterState::Stunned))
	{
		bStunActive = false;
		RestoreMoveInputAfterHardControl();
		ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
		const bool bIsMoving = OwnerCharacter && OwnerCharacter->GetVelocity().SizeSquared2D() > 10.f;
		SetState(bIsMoving ? ECharacterState::Moving : ECharacterState::Idle);
		if (OwnerCharacter)
		{
			if (UCombatActionArbiterComponent* Arbiter = OwnerCharacter->FindComponentByClass<UCombatActionArbiterComponent>())
			{
				Arbiter->ExitPassiveReactionState(EMasterCombatState::Stunned);
			}
		}
	}
}

UAnimMontage* UStateMachineComponent::GetHitReactionMontage(
	ECombatHitSize HitSize,
	EDamageReactionDirection Direction) const
{
	const FHitReactionMontageSet& MontageSet = HitSize == ECombatHitSize::Large
		? LargeHitMontages
		: NormalHitMontages;
	switch (Direction)
	{
	case EDamageReactionDirection::Back:
		return MontageSet.Back;
	case EDamageReactionDirection::Left:
		return MontageSet.Left;
	case EDamageReactionDirection::Right:
		return MontageSet.Right;
	case EDamageReactionDirection::Front:
	default:
		return MontageSet.Front;
	}
}

void UStateMachineComponent::StartHitReaction(const FDamageReactionSelection& Selection)
{
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	const bool bIsBlock = Selection.ReactionType == EDamageReactionType::Block;
	const ECharacterState ReactionState = bIsBlock ? ECharacterState::Block : ECharacterState::HitReact;
	const bool bReplacingHitWithHitBreak = (bHitReactionActive || CurrentState == ECharacterState::HitReact) &&
		ActiveDamageReactionType == EDamageReactionType::Hit &&
		Selection.ReactionType == EDamageReactionType::HitBreak;
	const bool bHasBlockReaction = (bHitReactionActive && ActiveDamageReactionType == EDamageReactionType::Block) ||
		CurrentState == ECharacterState::Block;
	if (!OwnerCharacter || bDeathApplied || CurrentState == ECharacterState::Dead ||
		bKnockDownActive || CurrentState == ECharacterState::KnockDown ||
		bStunActive || (CurrentState == ECharacterState::Stunned && !bHitReactionActive) ||
		bHasBlockReaction ||
		((bHitReactionActive || CurrentState == ECharacterState::HitReact) && !bReplacingHitWithHitBreak && !bIsBlock))
	{
		return;
	}
	if (bReplacingHitWithHitBreak)
	{
		ClearHitReaction();
	}

	if (bIsBlock)
	{
		ClearAirLargeHitChain(true);
	}
	ActiveDamageReactionType = Selection.ReactionType;
	// 先进入不可出招状态，再广播取消旧攻击，避免行为树在取消回调内抢开新攻击。
	SetStateInternal(ReactionState, false);
	if (CurrentState != ReactionState)
	{
		return;
	}
	bHitReactionActive = true;
	LockMoveInputForHardControl();
	if (Selection.bAirborneLargeHit)
	{
		StartAirLargeHitChain(false);
	}

	const bool bIsHitBreak = Selection.ReactionType == EDamageReactionType::HitBreak;
	float Duration = (bIsBlock || bIsHitBreak)
		? (HitBreakDuration > 0.f ? HitBreakDuration : 0.5f)
		: HitReactionDuration;
	ActiveReactionMontage = Selection.bAirborneLargeHit ? nullptr : Selection.ReactionMontage;
	if (ActiveReactionMontage)
	{
		float PlayDuration = 0.f;
		if (bIsBlock || bIsHitBreak)
		{
			UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr;
			if (AnimInstance)
			{
				PlayDuration = AnimInstance->Montage_Play(ActiveReactionMontage, 1.f, EMontagePlayReturnType::Duration);
			}
		}
		else
		{
			PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveReactionMontage);
		}
		if (PlayDuration <= 0.f)
		{
			UE_LOG(LogTemp, Warning, TEXT("受击 Montage 播放失败：Owner=%s, Reaction=%s, Montage=%s；硬直仍按配置时长结束。"),
				*GetNameSafe(OwnerCharacter),
				*UEnum::GetValueAsString(Selection.ReactionType),
				*GetNameSafe(ActiveReactionMontage));
			ActiveReactionMontage = nullptr;
		}
		else if (bIsBlock || (bIsHitBreak && HitBreakDuration <= 0.f))
		{
			// 自动模式使用完整蒙太奇的实际时长（含 RateScale 折算与起身恢复段），不在半途硬切回待机。
			Duration = PlayDuration;
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("受击 Montage 未配置：Owner=%s, Reaction=%s；硬直仍按配置时长结束。"),
			*GetNameSafe(OwnerCharacter),
			*UEnum::GetValueAsString(Selection.ReactionType));
	}

	if (bIsBlock && BlockRecoveryDuration > 0.f)
	{
		// 独立覆盖行动锁定时间；不更改蒙太奇速率，播放失败时也使用显式配置。
		Duration = BlockRecoveryDuration;
	}
	if (CurrentState != ReactionState)
	{
		return;
	}
	// 空中大型受击走 ToAir -> FloorLoop(等落地) -> FloorEnd 三段生命周期，不再启动固定秒数计时器提前打断闭环。
	if (Selection.bAirborneLargeHit && ActiveAirLargeHitStage != EAirLargeHitStage::Inactive)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			TimerHandle_HitReaction,
			this,
			&UStateMachineComponent::OnHitReactionFinished,
			FMath::Max(0.01f, Duration),
			false);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("受击硬直计时器启动失败：World 为空，立即释放 HitReact 状态。"));
		OnHitReactionFinished();
	}
}

void UStateMachineComponent::OnHitReactionFinished()
{
	const bool bIsBlock = (bHitReactionActive && ActiveDamageReactionType == EDamageReactionType::Block) ||
		CurrentState == ECharacterState::Block;
	if (bDeathApplied || (!bHitReactionActive && CurrentState != ECharacterState::HitReact && !bIsBlock))
	{
		return;
	}

	const bool bShouldResumeAirLargeHit = bResumeAirLargeHitAfterHitBreak;
	bResumeAirLargeHitAfterHitBreak = false;
	const EMasterCombatState ExpectedArbiterState =
		(bIsBlock || ActiveDamageReactionType == EDamageReactionType::HitBreak)
		? EMasterCombatState::Stunned
		: EMasterCombatState::HitReact;
	ClearHitReaction();
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	const bool bIsMoving = OwnerCharacter && OwnerCharacter->GetVelocity().SizeSquared2D() > 10.f;
	SetStateInternal(bIsMoving ? ECharacterState::Moving : ECharacterState::Idle, bIsBlock);
	if (OwnerCharacter)
	{
		if (UCombatActionArbiterComponent* Arbiter = OwnerCharacter->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->ExitPassiveReactionState(ExpectedArbiterState);
		}
	}
	if (bShouldResumeAirLargeHit)
	{
		StartAirLargeHitChain(true);
	}
}

void UStateMachineComponent::ClearHitReaction()
{
	const bool bWasHitReaction = bHitReactionActive ||
		CurrentState == ECharacterState::HitReact || CurrentState == ECharacterState::Block;
	bHitReactionActive = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_HitReaction);
	}

	UAnimMontage* MontageToStop = ActiveReactionMontage;
	ActiveReactionMontage = nullptr;
	if (MontageToStop)
	{
		if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
		{
			OwnerCharacter->StopAnimMontage(MontageToStop);
		}
	}
	if (bWasHitReaction && !bDeathApplied && !bKnockDownActive && !bStunActive)
	{
		RestoreMoveInputAfterHardControl();
	}
	if (ActiveAirLargeHitStage != EAirLargeHitStage::Inactive && !bResumeAirLargeHitAfterHitBreak)
	{
		ClearAirLargeHitChain(true);
	}
}

void UStateMachineComponent::LockMoveInputForHardControl()
{
	if (bHasMoveInputLock)
	{
		return;
	}
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	AController* Controller = OwnerCharacter ? OwnerCharacter->GetController() : nullptr;
	if (!Controller)
	{
		return;
	}
	MoveInputLockController = Controller;
	bHasMoveInputLock = true;
	Controller->SetIgnoreMoveInput(true);
}

void UStateMachineComponent::RestoreMoveInputAfterHardControl()
{
	if (!bHasMoveInputLock)
	{
		return;
	}
	if (AController* Controller = MoveInputLockController.Get())
	{
		// SetIgnoreMoveInput 是计数接口；只释放本组件加上的一份，不清除其他系统的锁。
		Controller->SetIgnoreMoveInput(false);
	}
	MoveInputLockController.Reset();
	bHasMoveInputLock = false;
}

bool UStateMachineComponent::HasValidUnifiedKnockDownMontage() const
{
	return KnockDownMontage &&
		!KnockDownStartSectionName.IsNone() &&
		!KnockDownLoopSectionName.IsNone() &&
		!KnockDownEndSectionName.IsNone() &&
		KnockDownMontage->GetSectionIndex(KnockDownStartSectionName) != INDEX_NONE &&
		KnockDownMontage->GetSectionIndex(KnockDownLoopSectionName) != INDEX_NONE &&
		KnockDownMontage->GetSectionIndex(KnockDownEndSectionName) != INDEX_NONE;
}

void UStateMachineComponent::StartKnockDown()
{
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || bDeathApplied || CurrentState != ECharacterState::KnockDown)
	{
		return;
	}

	bKnockDownActive = true;
	bKnockDownLoopMinimumElapsed = false;
	bUsingUnifiedKnockDownMontage = false;
	ActiveKnockDownStage = EKnockDownStage::Inactive;
	bStunActive = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_Stun);
		World->GetTimerManager().ClearTimer(TimerHandle_HitReaction);
		World->GetTimerManager().ClearTimer(TimerHandle_KnockDownLoopMinimum);
	}
	ClearHitReaction();
	SetKnockDownPostureRecoveryPaused(true);
	LockMoveInputForHardControl();

	// 优先使用单 Montage 三段 Section（Start→Loop 自动衔接、Loop 自循环、条件满足后再切 End），彻底消除切段闪回 Idle。
	// 若存在倒地蒙太奇则直接通过 DefaultSlot 自然 BlendIn 交叉淡化，避免先 StopAnimMontage 造成姿态瞬弹。
	if (HasValidUnifiedKnockDownMontage())
	{
		bUsingUnifiedKnockDownMontage = true;
		ActiveKnockDownStage = EKnockDownStage::Start;
		ActiveKnockDownMontage = KnockDownMontage;
		const float PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveKnockDownMontage, 1.f, KnockDownStartSectionName);
		if (PlayDuration > 0.f)
		{
			if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
			{
				// 运行时兜底锁定 Start→Loop 与 Loop→Loop 链接，确保不会因资产默认设置提前 AutoBlendOut。
				AnimInstance->Montage_SetNextSection(KnockDownStartSectionName, KnockDownLoopSectionName, ActiveKnockDownMontage);
				AnimInstance->Montage_SetNextSection(KnockDownLoopSectionName, KnockDownLoopSectionName, ActiveKnockDownMontage);

				FOnMontageEnded MontageEndedDelegate;
				MontageEndedDelegate.BindUObject(this, &UStateMachineComponent::OnKnockDownMontageEnded);
				AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
			}

			const int32 StartSectionIdx = ActiveKnockDownMontage->GetSectionIndex(KnockDownStartSectionName);
			const float StartSectionLength = (StartSectionIdx != INDEX_NONE)
				? FMath::Max(0.f, ActiveKnockDownMontage->GetSectionLength(StartSectionIdx))
				: 0.f;
			const float MinimumLoopDuration = FMath::Max(2.f, KnockDownLoopMinimumDuration);
			const float TotalMinimumDuration = StartSectionLength + MinimumLoopDuration;
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					TimerHandle_KnockDownLoopMinimum,
					this,
					&UStateMachineComponent::OnKnockDownLoopMinimumElapsed,
					TotalMinimumDuration,
					false);
			}
			else
			{
				OnKnockDownLoopMinimumElapsed();
			}
			return;
		}

		UE_LOG(LogTemp, Warning, TEXT("整合倒地 Montage 播放失败：Owner=%s, Montage=%s；回退旧三段逻辑。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(ActiveKnockDownMontage));
		ActiveKnockDownMontage = nullptr;
		bUsingUnifiedKnockDownMontage = false;
		ActiveKnockDownStage = EKnockDownStage::Inactive;
	}
	else if (KnockDownMontage)
	{
		UE_LOG(LogTemp, Warning, TEXT("整合倒地 Montage 缺少 Start/Loop/End Section：Owner=%s, Montage=%s；回退旧三段逻辑。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(KnockDownMontage));
	}

	if (!KnockDownStartMontage)
	{
		OwnerCharacter->StopAnimMontage();
		StartKnockDownLoop();
		return;
	}

	ActiveKnockDownStage = EKnockDownStage::Start;
	ActiveKnockDownMontage = KnockDownStartMontage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveKnockDownMontage);
	if (PlayDuration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Knock Down Start 播放失败：Owner=%s, Montage=%s。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(ActiveKnockDownMontage));
		ActiveKnockDownMontage = nullptr;
		StartKnockDownLoop();
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		// 旧独立 Montage 路径在 BlendingOut 开始时立刻交叉融合切入 Loop，防止等到权重归零露出底层 Idle。
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &UStateMachineComponent::OnKnockDownMontageBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, ActiveKnockDownMontage);

		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UStateMachineComponent::OnKnockDownMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
	}
}

void UStateMachineComponent::StartKnockDownLoop()
{
	if (CurrentState != ECharacterState::KnockDown)
	{
		return;
	}

	ActiveKnockDownStage = EKnockDownStage::Loop;
	bKnockDownLoopMinimumElapsed = false;
	const float MinimumDuration = FMath::Max(2.f, KnockDownLoopMinimumDuration);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			TimerHandle_KnockDownLoopMinimum,
			this,
			&UStateMachineComponent::OnKnockDownLoopMinimumElapsed,
			MinimumDuration,
			false);
	}

	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || !KnockDownLoopMontage)
	{
		ActiveKnockDownMontage = nullptr;
		return;
	}
	PlayKnockDownLoopMontage();
}


void UStateMachineComponent::PlayKnockDownLoopMontage()
{
	if (CurrentState != ECharacterState::KnockDown || ActiveKnockDownStage == EKnockDownStage::Ending || !KnockDownLoopMontage)
	{
		return;
	}
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter)
	{
		return;
	}
	ActiveKnockDownStage = EKnockDownStage::Loop;
	ActiveKnockDownMontage = KnockDownLoopMontage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveKnockDownMontage);
	if (PlayDuration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Knock Down Loop 播放失败：Owner=%s, Montage=%s。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(ActiveKnockDownMontage));
		ActiveKnockDownMontage = nullptr;
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &UStateMachineComponent::OnKnockDownMontageBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, ActiveKnockDownMontage);

		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UStateMachineComponent::OnKnockDownMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
	}
}

void UStateMachineComponent::OnKnockDownLoopMinimumElapsed()
{
	if (CurrentState != ECharacterState::KnockDown)
	{
		return;
	}
	bKnockDownLoopMinimumElapsed = true;
	TryFinishKnockDownLoop();
}

void UStateMachineComponent::OnKnockDownMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (CurrentState != ECharacterState::KnockDown || bUsingUnifiedKnockDownMontage ||
		bInterrupted || Montage != ActiveKnockDownMontage)
	{
		return;
	}

	if (Montage == KnockDownStartMontage)
	{
		ActiveKnockDownMontage = nullptr;
		StartKnockDownLoop();
	}
	else if (Montage == KnockDownLoopMontage)
	{
		ActiveKnockDownMontage = nullptr;
		TryFinishKnockDownLoop();
		if (CurrentState == ECharacterState::KnockDown && ActiveKnockDownStage != EKnockDownStage::Ending && !ActiveKnockDownMontage)
		{
			PlayKnockDownLoopMontage();
		}
	}
}

void UStateMachineComponent::OnKnockDownMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (CurrentState != ECharacterState::KnockDown || Montage != ActiveKnockDownMontage)
	{
		return;
	}
	ActiveKnockDownMontage = nullptr;

	if (bUsingUnifiedKnockDownMontage)
	{
		if (!bInterrupted || ActiveKnockDownStage == EKnockDownStage::Ending)
		{
			FinishKnockDownToIdle();
		}
		else if (bKnockDownLoopMinimumElapsed)
		{
			TryFinishKnockDownLoop();
		}
		return;
	}

	if (Montage == KnockDownStartMontage)
	{
		StartKnockDownLoop();
	}
	else if (Montage == KnockDownLoopMontage)
	{
		TryFinishKnockDownLoop();
		if (CurrentState == ECharacterState::KnockDown && ActiveKnockDownStage != EKnockDownStage::Ending && !ActiveKnockDownMontage)
		{
			PlayKnockDownLoopMontage();
		}
	}
	else if (Montage == KnockDownEndMontage)
	{
		FinishKnockDownToIdle();
	}
}

void UStateMachineComponent::TryFinishKnockDownLoop()
{
	if (CurrentState != ECharacterState::KnockDown || !bKnockDownLoopMinimumElapsed ||
		ActiveKnockDownStage == EKnockDownStage::Ending)
	{
		return;
	}

	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround())
	{
		RefreshComponentTickEnabled();
		return;
	}

	if (bUsingUnifiedKnockDownMontage)
	{
		UAnimInstance* AnimInstance = (OwnerCharacter && OwnerCharacter->GetMesh())
			? OwnerCharacter->GetMesh()->GetAnimInstance()
			: nullptr;
		if (!AnimInstance || !ActiveKnockDownMontage || !AnimInstance->Montage_IsPlaying(ActiveKnockDownMontage))
		{
			FinishKnockDownToIdle();
			return;
		}

		const FName CurrentSection = AnimInstance->Montage_GetCurrentSection(ActiveKnockDownMontage);
		if (CurrentSection == KnockDownStartSectionName)
		{
			// 角色受时间膨胀等影响尚未离开 Start 时，待其自然进入 Loop 后再安排切 End。
			RefreshComponentTickEnabled();
			return;
		}

		ActiveKnockDownStage = EKnockDownStage::Ending;
		RefreshComponentTickEnabled();
		if (CurrentSection != KnockDownEndSectionName)
		{
			if (bWaitLoopCycleBeforeKnockDownEnd)
			{
				AnimInstance->Montage_SetNextSection(KnockDownLoopSectionName, KnockDownEndSectionName, ActiveKnockDownMontage);
			}
			else
			{
				AnimInstance->Montage_JumpToSection(KnockDownEndSectionName, ActiveKnockDownMontage);
			}
		}
		return;
	}

	ActiveKnockDownStage = EKnockDownStage::Ending;
	if (ActiveKnockDownMontage)
	{
		UAnimMontage* LoopMontageToStop = ActiveKnockDownMontage;
		ActiveKnockDownMontage = nullptr;
		if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
		{
			Character->StopAnimMontage(LoopMontageToStop);
		}
	}

	RefreshComponentTickEnabled();
	if (!OwnerCharacter || !KnockDownEndMontage)
	{
		FinishKnockDownToIdle();
		return;
	}

	ActiveKnockDownMontage = KnockDownEndMontage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveKnockDownMontage);
	if (PlayDuration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Knock Down End 播放失败：Owner=%s, Montage=%s；状态直接恢复 Idle。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(ActiveKnockDownMontage));
		FinishKnockDownToIdle();
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UStateMachineComponent::OnKnockDownMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
	}
}

void UStateMachineComponent::SetKnockDownPostureRecoveryPaused(bool bPaused)
{
	static const FName KnockDownPauseReason(TEXT("KnockDown"));
	if (AActor* OwnerActor = GetOwner())
	{
		if (UCombatPostureRecoveryComponent* Recovery = OwnerActor->FindComponentByClass<UCombatPostureRecoveryComponent>())
		{
			if (bPaused)
			{
				Recovery->AddRecoveryPauseReason(KnockDownPauseReason);
			}
			else
			{
				Recovery->RemoveRecoveryPauseReason(KnockDownPauseReason);
			}
		}
	}
}

void UStateMachineComponent::RestorePostureAfterKnockDown()
{
	if (!bPostureReactionEnabled || !bRestorePostureOnKnockDownRecover || KnockDownRecoverPostureRatio <= 0.f)
	{
		return;
	}

	AActor* OwnerActor = GetOwner();
	UEscapeAbilitySystemComponent* ASC = OwnerActor
		? OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!ASC || !Attributes || Attributes->GetHealth() <= 0.f ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return;
	}

	const float MaxPosture = Attributes->GetMaxPosture();
	if (MaxPosture <= 0.f)
	{
		return;
	}

	const float TargetPosture = MaxPosture * FMath::Clamp(KnockDownRecoverPostureRatio, 0.f, 1.f);
	const float RecoveryDelta = TargetPosture - Attributes->GetPosture();
	if (RecoveryDelta > KINDA_SMALL_NUMBER)
	{
		if (!ASC->ApplyPostureRecoveryEffect(RecoveryDelta))
		{
			ASC->ApplyModToAttribute(UEscapeAttributeSet::GetPostureAttribute(), EGameplayModOp::Additive, RecoveryDelta);
		}
	}

	if (Attributes->GetPosture() >= MaxPosture - KINDA_SMALL_NUMBER)
	{
		if (UCombatPostureRecoveryComponent* Recovery = OwnerActor->FindComponentByClass<UCombatPostureRecoveryComponent>())
		{
			Recovery->ResetRecoveryTimers();
		}
	}
}

void UStateMachineComponent::FinishKnockDownToIdle()
{
	if (CurrentState != ECharacterState::KnockDown)
	{
		return;
	}
	ActiveKnockDownStage = EKnockDownStage::Inactive;
	bUsingUnifiedKnockDownMontage = false;
	ActiveKnockDownMontage = nullptr;
	RefreshComponentTickEnabled();
	// 倒地起身结束后先解除暂停并恢复架势，立即清除 State.Status.Executable 并重臂下一轮破势/倒地，
	// 防止目标在起身回归 Idle 后仍因 0 架势被连续攻击永久卡死在不可行动状态。
	SetKnockDownPostureRecoveryPaused(false);
	RestorePostureAfterKnockDown();
	SetState(ECharacterState::Idle);
	if (AActor* OwnerActor = GetOwner())
	{
		if (UCombatActionArbiterComponent* Arbiter = OwnerActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->ExitPassiveReactionState(EMasterCombatState::KnockDown);
		}
	}
}

void UStateMachineComponent::ClearKnockDown(bool bRestoreMoveInput)
{
	bKnockDownActive = false;
	SetKnockDownPostureRecoveryPaused(false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_KnockDownLoopMinimum);
	}
	bKnockDownLoopMinimumElapsed = false;
	bUsingUnifiedKnockDownMontage = false;
	ActiveKnockDownStage = EKnockDownStage::Inactive;

	UAnimMontage* MontageToStop = ActiveKnockDownMontage;
	ActiveKnockDownMontage = nullptr;
	if (MontageToStop)
	{
		if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
		{
			OwnerCharacter->StopAnimMontage(MontageToStop);
		}
	}
	RefreshComponentTickEnabled();
	if (bRestoreMoveInput)
	{
		RestoreMoveInputAfterHardControl();
	}
}

void UStateMachineComponent::RefreshComponentTickEnabled()
{
	const bool bNeedsKnockDownTick = CurrentState == ECharacterState::KnockDown &&
		bKnockDownLoopMinimumElapsed &&
		ActiveKnockDownStage != EKnockDownStage::Ending;
	const bool bNeedsAirLargeHitTick = ActiveAirLargeHitStage == EAirLargeHitStage::FloorLoop;
	const bool bShouldTick = bNeedsKnockDownTick || bNeedsAirLargeHitTick;
	if (IsComponentTickEnabled() != bShouldTick)
	{
		SetComponentTickEnabled(bShouldTick);
	}
}

UAnimMontage* UStateMachineComponent::GetKnockDownDeathMontage(EDamageReactionDirection Direction) const
{
	EKnockDownDeathVariant Variant = EKnockDownDeathVariant::Unspecified;
	switch (Direction)
	{
	case EDamageReactionDirection::Front:
		Variant = KnockDownDeathDirectionMapping.Front;
		break;
	case EDamageReactionDirection::Back:
		Variant = KnockDownDeathDirectionMapping.Back;
		break;
	case EDamageReactionDirection::Left:
		Variant = KnockDownDeathDirectionMapping.Left;
		break;
	case EDamageReactionDirection::Right:
		Variant = KnockDownDeathDirectionMapping.Right;
		break;
	}

	switch (Variant)
	{
	case EKnockDownDeathVariant::DeathB:
		return KnockDownDeathBMontage;
	case EKnockDownDeathVariant::DeathF:
		return KnockDownDeathFMontage;
	case EKnockDownDeathVariant::Unspecified:
	default:
		UE_LOG(LogTemp, Warning, TEXT("倒地死亡方向映射未配置：Owner=%s, Direction=%s。"),
			*GetNameSafe(GetOwner()), *UEnum::GetValueAsString(Direction));
		return nullptr;
	}
}

void UStateMachineComponent::StartAirLargeHitChain(bool bResumeAtFloorLoop)
{
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (!OwnerCharacter || !Movement || !AirLargeHitFloorLoopMontage || !AirLargeHitFloorEndMontage)
	{
		ClearAirLargeHitChain(false);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		SetComponentTickEnabled(true);
	}
	if (bResumeAtFloorLoop)
	{
		if (Movement->IsMovingOnGround())
		{
			PlayAirLargeHitStage(AirLargeHitFloorEndMontage, static_cast<uint8>(EAirLargeHitStage::FloorEnd));
		}
		else
		{
			PlayAirLargeHitStage(AirLargeHitFloorLoopMontage, static_cast<uint8>(EAirLargeHitStage::FloorLoop));
		}
	}
	else if (AirLargeHitToAirMontage)
	{
		PlayAirLargeHitStage(AirLargeHitToAirMontage, static_cast<uint8>(EAirLargeHitStage::ToAir));
	}
	else
	{
		PlayAirLargeHitStage(AirLargeHitFloorLoopMontage, static_cast<uint8>(EAirLargeHitStage::FloorLoop));
	}
}

void UStateMachineComponent::PlayAirLargeHitStage(UAnimMontage* Montage, uint8 Stage)
{
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || !Montage || CurrentState == ECharacterState::Dead || CurrentState == ECharacterState::KnockDown)
	{
		ClearAirLargeHitChain(false);
		return;
	}

	ActiveAirLargeHitStage = static_cast<EAirLargeHitStage>(Stage);
	ActiveAirLargeHitMontage = Montage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(Montage);
	if (PlayDuration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("空中 Large Hit Montage 播放失败：Owner=%s, Montage=%s。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(Montage));
		ClearAirLargeHitChain(false);
		if (CurrentState == ECharacterState::HitReact)
		{
			OnHitReactionFinished();
		}
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		if (ActiveAirLargeHitStage == EAirLargeHitStage::ToAir || ActiveAirLargeHitStage == EAirLargeHitStage::FloorLoop)
		{
			FOnMontageBlendingOutStarted BlendingOutDelegate;
			BlendingOutDelegate.BindUObject(this, &UStateMachineComponent::OnAirLargeHitMontageBlendingOut);
			AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, Montage);
		}
		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UStateMachineComponent::OnAirLargeHitMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, Montage);
	}
	RefreshComponentTickEnabled();
}

void UStateMachineComponent::OnAirLargeHitMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (bInterrupted || Montage != ActiveAirLargeHitMontage || ActiveAirLargeHitStage == EAirLargeHitStage::Inactive)
	{
		return;
	}
	if (ActiveAirLargeHitStage == EAirLargeHitStage::ToAir || ActiveAirLargeHitStage == EAirLargeHitStage::FloorLoop)
	{
		OnAirLargeHitMontageEnded(Montage, false);
	}
}

void UStateMachineComponent::OnAirLargeHitMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != ActiveAirLargeHitMontage || ActiveAirLargeHitStage == EAirLargeHitStage::Inactive)
	{
		return;
	}
	ActiveAirLargeHitMontage = nullptr;
	if (bInterrupted)
	{
		ClearAirLargeHitChain(true);
		return;
	}

	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		ClearAirLargeHitChain(false);
		return;
	}

	if (ActiveAirLargeHitStage == EAirLargeHitStage::ToAir)
	{
		if (Movement->IsMovingOnGround())
		{
			PlayAirLargeHitStage(AirLargeHitFloorEndMontage, static_cast<uint8>(EAirLargeHitStage::FloorEnd));
		}
		else
		{
			PlayAirLargeHitStage(AirLargeHitFloorLoopMontage, static_cast<uint8>(EAirLargeHitStage::FloorLoop));
		}
	}
	else if (ActiveAirLargeHitStage == EAirLargeHitStage::FloorLoop)
	{
		TryProgressAirLargeHitChain();
		if (ActiveAirLargeHitStage == EAirLargeHitStage::FloorLoop && !ActiveAirLargeHitMontage)
		{
			PlayAirLargeHitStage(AirLargeHitFloorLoopMontage, static_cast<uint8>(EAirLargeHitStage::FloorLoop));
		}
	}
	else if (ActiveAirLargeHitStage == EAirLargeHitStage::FloorEnd)
	{
		ClearAirLargeHitChain(false);
		if (CurrentState == ECharacterState::HitReact)
		{
			OnHitReactionFinished();
		}
	}
}

void UStateMachineComponent::TryProgressAirLargeHitChain()
{
	if (ActiveAirLargeHitStage != EAirLargeHitStage::FloorLoop)
	{
		return;
	}

	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround())
	{
		return;
	}

	UAnimMontage* LoopMontage = ActiveAirLargeHitMontage;
	ActiveAirLargeHitMontage = nullptr;
	if (LoopMontage && OwnerCharacter)
	{
		OwnerCharacter->StopAnimMontage(LoopMontage);
	}
	PlayAirLargeHitStage(AirLargeHitFloorEndMontage, static_cast<uint8>(EAirLargeHitStage::FloorEnd));
}

void UStateMachineComponent::ClearAirLargeHitChain(bool bClearResumeState)
{
	UAnimMontage* MontageToStop = ActiveAirLargeHitMontage;
	ActiveAirLargeHitMontage = nullptr;
	ActiveAirLargeHitStage = EAirLargeHitStage::Inactive;
	if (bClearResumeState)
	{
		bResumeAirLargeHitAfterHitBreak = false;
	}
	if (MontageToStop)
	{
		if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
		{
			OwnerCharacter->StopAnimMontage(MontageToStop);
		}
	}
	RefreshComponentTickEnabled();
}

void UStateMachineComponent::BindPostureChangeDelegate(float InitialPostureOverride)
{
	if (!bPostureReactionEnabled)
	{
		return;
	}
	AActor* OwnerActor = GetOwner();
	UEscapeAbilitySystemComponent* ASC = OwnerActor
		? OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	if (!ASC || !ASC->GetSet<UEscapeAttributeSet>())
	{
		return;
	}
	if (BoundPostureASC.Get() == ASC && PostureChangedDelegateHandle.IsValid())
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* PreviousASC = BoundPostureASC.Get())
	{
		if (PostureChangedDelegateHandle.IsValid())
		{
			PreviousASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetPostureAttribute())
				.Remove(PostureChangedDelegateHandle);
		}
	}

	BoundPostureASC = ASC;
	PostureChangedDelegateHandle = ASC->GetGameplayAttributeValueChangeDelegate(
		UEscapeAttributeSet::GetPostureAttribute()).AddUObject(
			this, &UStateMachineComponent::HandlePostureChanged);
	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	if (Attributes)
	{
		const float BaselinePosture = InitialPostureOverride >= 0.f ? InitialPostureOverride : Attributes->GetPosture();
		if (HitBreakThreshold > 0.f)
		{
			bHitBreakTriggered = BaselinePosture < HitBreakThreshold;
		}
		bKnockDownArmed = BaselinePosture > KnockDownRearmThreshold;
	}
}

void UStateMachineComponent::HandlePostureChanged(const FOnAttributeChangeData& ChangeData)
{
	if (HitBreakThreshold > 0.f && ChangeData.NewValue > HitBreakThreshold)
	{
		bHitBreakTriggered = false;
	}
	if (ChangeData.NewValue > KnockDownRearmThreshold)
	{
		bKnockDownArmed = true;
	}
}

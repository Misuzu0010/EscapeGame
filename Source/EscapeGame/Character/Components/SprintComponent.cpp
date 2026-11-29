// Fill out your copyright notice in the Description page of Project Settings.


#include "Character/Components/SprintComponent.h"
#include "GameFramework/Character.h" 
#include "GameFramework/CharacterMovementComponent.h" 
#include "Character/Components/StateMachineComponent.h" 
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include"TimerManager.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Controller.h"
// ========================

// Sets default values for this component's properties
USprintComponent::USprintComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;
	bStaminaDrained = false;
	bSprintRequested = false;

	// ...
}
void USprintComponent::SetSpeedBuffMultiplier(float NewMultiplier)
{
	if (!FMath::IsFinite(NewMultiplier) || NewMultiplier <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("设置速度倍率失败：NewMultiplier 必须为有限正数，当前值=%.3f。"), NewMultiplier);
		return;
	}

	CurrentBuffMultiplier = NewMultiplier;
	UE_LOG(LogTemp, Verbose, TEXT("速度倍率已更新: %.3f"), CurrentBuffMultiplier);
}

void USprintComponent::UpdateMovementSpeed() 
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character)
	{
		UE_LOG(LogTemp, Warning, TEXT("更新移动速度失败：SprintComponent 的 Owner 不是 ACharacter，Owner=%s。"), *GetNameSafe(GetOwner()));
		return;
	}

	UCharacterMovementComponent* CharMoveComp = Character->GetCharacterMovement();
	if (!CharMoveComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("更新移动速度失败：角色 %s 没有 CharacterMovementComponent。"), *GetNameSafe(Character));
		return;
	}

	float BaseSpeed = bIsActurallySprinting ? SprintSpeed : WalkSpeed;

	CharMoveComp->MaxWalkSpeed = BaseSpeed * CurrentBuffMultiplier;


}

void USprintComponent::StartSpeedBuff(float Duration, float Multiplier)
{
	ApplyTimedSpeedBuff(USprintComponent::StaticClass(), Duration, Multiplier);
}

bool USprintComponent::ApplyTimedSpeedBuff(TSubclassOf<UObject> BuffType, float Duration, float Multiplier)
{
	UWorld* World = GetWorld();
	if (!World || !BuffType || !FMath::IsFinite(Duration) || Duration <= 0.f ||
		!FMath::IsFinite(Multiplier) || Multiplier <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("速度 Buff 应用失败：类型、持续时间或倍率无效。"));
		return false;
	}

	FActiveSpeedBuff* ExistingBuff = ActiveSpeedBuffs.Find(BuffType);
	if (!ExistingBuff)
	{
		FActiveSpeedBuff& NewBuff = ActiveSpeedBuffs.Add(BuffType);
		NewBuff.Multiplier = Multiplier;
		ExistingBuff = &NewBuff;
	}

	// 同类型重复施加仅刷新时长，保留该类型首次应用的倍率。
	FTimerDelegate ExpirationDelegate;
	ExpirationDelegate.BindUObject(this, &USprintComponent::ExpireTimedSpeedBuff, BuffType.Get());
	World->GetTimerManager().SetTimer(ExistingBuff->ExpirationTimer, ExpirationDelegate, Duration, false);
	RecalculateSpeedBuffMultiplier();
	return true;
}

void USprintComponent::ExpireTimedSpeedBuff(UClass* BuffType)
{
	if (!BuffType || ActiveSpeedBuffs.Remove(BuffType) == 0)
	{
		return;
	}
	RecalculateSpeedBuffMultiplier();
}

void USprintComponent::RecalculateSpeedBuffMultiplier()
{
	float CombinedMultiplier = 1.f;
	for (const TPair<TSubclassOf<UObject>, FActiveSpeedBuff>& Entry : ActiveSpeedBuffs)
	{
		CombinedMultiplier *= Entry.Value.Multiplier;
	}
	SetSpeedBuffMultiplier(CombinedMultiplier);
}

void USprintComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEscapeAttributeSet* BoundSet = BoundStaminaAttributeSet.Get())
	{
		BoundSet->OnStaminaChanged.RemoveDynamic(this, &USprintComponent::HandleStaminaChanged);
	}
	BoundStaminaAttributeSet.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TPair<TSubclassOf<UObject>, FActiveSpeedBuff>& Entry : ActiveSpeedBuffs)
		{
			World->GetTimerManager().ClearTimer(Entry.Value.ExpirationTimer);
		}
	}
	ActiveSpeedBuffs.Reset();
	Super::EndPlay(EndPlayReason);
}

void USprintComponent::HandleStaminaChanged(float CurrentStamina, float MaxStamina)
{
	if (LastObservedStamina >= 0.f && CurrentStamina < LastObservedStamina - KINDA_SMALL_NUMBER)
	{
		// 无论来自冲刺、闪避、弹反还是重击/跳劈，负向扣耐统一刷新体力恢复延迟。
		StaminaRegenDelay = FMath::Max(0.f, MaxStaminaRegenDelay);
	}
	LastObservedStamina = CurrentStamina;
}

void USprintComponent::ResetForRespawn()
{
	bStaminaDrained = false;
	bSprintRequested = false;
	bSprintAfterDodge = false;
	bIsActurallySprinting = false;
	StaminaRegenDelay = 0.0f;
	LastObservedStamina = AbilityAttributeSet ? AbilityAttributeSet->GetStamina() : -1.f;
	if (MovementComp)
	{
		CurrentSmoothedSpeed = WalkSpeed * CurrentBuffMultiplier;
		MovementComp->MaxWalkSpeed = CurrentSmoothedSpeed;
	}
}
// Called when the component is registered
void USprintComponent::OnRegister()
{
	Super::OnRegister();
	if (AActor* Owner = GetOwner())
	{
		CombatArbiterComp = Owner->FindComponentByClass<UCombatActionArbiterComponent>();
		if (UCombatActionArbiterComponent* Arbiter = CombatArbiterComp.Get())
		{
			Arbiter->RegisterSprintComponent(this);
		}
	}
}

// Called when the game starts
void USprintComponent::BeginPlay()
{
	Super::BeginPlay();

	OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (OwnerCharacter) 
	{
		MovementComp = OwnerCharacter->GetCharacterMovement();
		StateMachine = OwnerCharacter->FindComponentByClass<UStateMachineComponent>();
		CombatArbiterComp = OwnerCharacter->FindComponentByClass<UCombatActionArbiterComponent>();
		if (UCombatActionArbiterComponent* Arbiter = CombatArbiterComp.Get())
		{
			Arbiter->RegisterSprintComponent(this);
		}
		// 组件只缓存 GAS 对象引用，耐力数值始终从 AttributeSet 读取。
		AbilitySystemComponent = OwnerCharacter->FindComponentByClass<UEscapeAbilitySystemComponent>();
		// 默认子对象在构造时已存在，不依赖 ASC 与 Sprint 的 BeginPlay 顺序。
		AbilityAttributeSet = Cast<UEscapeAttributeSet>(GetOwner()->GetDefaultSubobjectByName(TEXT("AbilityAttributeSet")));
		// 🚨 硬核 Debug 拦截：如果组件挂载失败，立刻在控制台高亮报错
		ensureMsgf(StateMachine, TEXT("香子兰警报：角色身上找不到状态机组件喵！"));
		if (!MovementComp)
		{
			UE_LOG(LogTemp, Warning, TEXT("SprintComponent 初始化警告：Owner=%s 没有 CharacterMovementComponent。"), *GetNameSafe(OwnerCharacter));
		}
		if (!StateMachine)
		{
			UE_LOG(LogTemp, Warning, TEXT("SprintComponent 初始化警告：Owner=%s 没有 StateMachineComponent。"), *GetNameSafe(OwnerCharacter));
		}
		if (!AbilitySystemComponent || !AbilityAttributeSet)
		{
			UE_LOG(LogTemp, Error, TEXT("SprintComponent 初始化失败：角色缺少 GAS 或战斗属性集。"));
			SetComponentTickEnabled(false);
			return;
		}

		BoundStaminaAttributeSet = AbilityAttributeSet;
		LastObservedStamina = AbilityAttributeSet->GetStamina();
		AbilityAttributeSet->OnStaminaChanged.AddUniqueDynamic(this, &USprintComponent::HandleStaminaChanged);

		if (MovementComp)
		{
			//MovementComp->MaxWalkSpeed = WalkSpeed;
			CurrentSmoothedSpeed=WalkSpeed*CurrentBuffMultiplier;
			MovementComp->MaxWalkSpeed = CurrentSmoothedSpeed;
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("SprintComponent 初始化失败：Owner=%s 不是 ACharacter。"), *GetNameSafe(GetOwner()));
	}
}


// Called every frame
// 在 SprintComponent.cpp 中
void USprintComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!OwnerCharacter || !MovementComp || !StateMachine || !AbilitySystemComponent || !AbilityAttributeSet)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("Sprint Tick 跳过：OwnerCharacter=%s, MovementComp=%s, StateMachine=%s。"),
			*GetNameSafe(OwnerCharacter),
			*GetNameSafe(MovementComp),
			*GetNameSafe(StateMachine));
		return;
	}

	const bool bHasArbiter = CombatArbiterComp.IsValid();
	const bool bFreeExploreSprint = bFreeSprintOutOfCombat && bHasArbiter && !CombatArbiterComp->IsInCombat();

	// 1. 体力耗尽检测（脱战探索跑图不耗耐力，也不会因耐力见底而中断奔跑）
	if (GetCurrentStamina() <= 0.0f && !bFreeExploreSprint)
	{
		bStaminaDrained = true;
		MovementComp->MaxWalkSpeed = WalkSpeed * CurrentBuffMultiplier;

		// 只有无 Arbiter 的旧路径且当前正在冲刺时由本组件退回 Moving；有 Arbiter 时由其统一同步。
		if (!bHasArbiter && StateMachine->GetCurrentState() == ECharacterState::Sprinting)
		{
			StateMachine->SetState(ECharacterState::Moving);
		}
	}

	ECharacterState CurrentState = StateMachine->GetCurrentState();
	const bool bHasMovement = !OwnerCharacter->GetVelocity().IsZero() || (bSprintAfterDodge && bMovementInputActive);
	const bool bCanStartSprint = CurrentState == ECharacterState::Moving || CurrentState == ECharacterState::Idle;
	const bool bCanKeepSprint = CurrentState == ECharacterState::Sprinting;
	const bool bDodging = AbilitySystemComponent &&
		(AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dodging) ||
		 AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Rolling));
	const bool bAttacking = AbilitySystemComponent &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking);
	const bool bInStance = AbilitySystemComponent &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Stance);
	const bool bOtherCombatAction = AbilitySystemComponent &&
		(AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Parrying) ||
		 AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_UsingItem) ||
		 AbilitySystemComponent->IsExecutionLocked());
	const bool bArbiterAllowsSprint = !bHasArbiter || CombatArbiterComp->CanSprint();
	const bool bMoveIgnored = OwnerCharacter->GetController() && OwnerCharacter->GetController()->IsMoveInputIgnored();
	const bool bStaminaBlocked = bStaminaDrained && !bFreeExploreSprint;
	if (bSprintAfterDodge && (!bMovementInputActive || !bArbiterAllowsSprint ||
		(!bCanStartSprint && !bCanKeepSprint) || bDodging || bAttacking || bInStance ||
		bOtherCombatAction || bMoveIgnored || bStaminaBlocked ||
		!MovementComp->IsMovingOnGround() || OwnerCharacter->bIsCrouched))
	{
		bSprintAfterDodge = false;
	}
	const bool bWantsSprint = IsSprintRequested();

	// 攻击、架势、弹反、喝药及任意非中立主态均禁止进入或维持冲刺，根治挥刀按 Shift 加速滑步 Bug。
	bIsActurallySprinting = bWantsSprint && bArbiterAllowsSprint && (bCanStartSprint || bCanKeepSprint) &&
		!bDodging && !bAttacking && !bInStance && !bOtherCombatAction && !bMoveIgnored &&
		bHasMovement && !bStaminaBlocked && MovementComp->IsMovingOnGround() && !OwnerCharacter->bIsCrouched;
	const float EffectiveWalkSpeed = bInStance ? (WalkSpeed * StanceWalkSpeedMultiplier) : WalkSpeed;
	const float TargetSpeed = (bIsActurallySprinting ? SprintSpeed : EffectiveWalkSpeed) * CurrentBuffMultiplier;
	CurrentSmoothedSpeed = FMath::FInterpTo(CurrentSmoothedSpeed, TargetSpeed, DeltaTime, SpeedInterpRate);
	MovementComp->MaxWalkSpeed = CurrentSmoothedSpeed;
	
	const bool bConsumingStamina = bIsActurallySprinting && !bFreeExploreSprint;
	if (bConsumingStamina)
	{
		StaminaChange(-StaminaConsumeRate * DeltaTime);
		StaminaRegenDelay = FMath::Max(0.f, MaxStaminaRegenDelay);
	}
	else
	{
		// 只要当前未处于实际耗耐冲刺（含按住 Shift 静止/攻防受阻，或脱战免耐跑图），均允许走延迟并恢复耐力。
		if (StaminaRegenDelay > 0.0f)
		{
			StaminaRegenDelay = FMath::Max(0.0f, StaminaRegenDelay - DeltaTime);
		}
		else
		{
			if (GetCurrentStamina() < GetMaxStamina())
			{
				StaminaChange(StaminaRegenRate * DeltaTime);
			}
			if (GetCurrentStamina() > 10.0f || GetCurrentStamina() >= GetMaxStamina())
			{
				bStaminaDrained = false;
			}
		}
	}

	if (bIsActurallySprinting)
	{
		if (!bHasArbiter && CurrentState != ECharacterState::Sprinting)
		{
			StateMachine->SetState(ECharacterState::Sprinting);
		}
	}
	else if (!bHasArbiter)
	{
		// 有仲裁器时由仲裁器统一维护 Idle/Moving/Sprinting，不再直接覆写 StateMachine。
		if (CurrentState == ECharacterState::Sprinting)
		{
			if (OwnerCharacter->GetVelocity().SizeSquared() < 10.0f)
			{
				StateMachine->SetState(ECharacterState::Idle);
			}
			else
			{
				StateMachine->SetState(ECharacterState::Moving);
			}
		}
		else if (CurrentState == ECharacterState::Moving)
		{
			// 兜底逻辑：如果处于物理静止，C++状态自动切回 Idle
			if (OwnerCharacter->GetVelocity().SizeSquared() < 10.0f)
			{
				StateMachine->SetState(ECharacterState::Idle);
			}
		}
	}
}
void USprintComponent::StartSprinting()
{
	const bool bFreeExploreSprint = bFreeSprintOutOfCombat && CombatArbiterComp.IsValid() && !CombatArbiterComp->IsInCombat();
	if (bStaminaDrained && !bFreeExploreSprint)
	{
		UE_LOG(LogTemp, Warning, TEXT("冲刺被拒绝：体力已耗尽，CurrentStamina=%.2f, MaxStamina=%.2f。"), GetCurrentStamina(), GetMaxStamina());
		return;
	}

	bSprintRequested = true;

	// 强行激活一次速度更新，不等 Tick 的延迟
	//UpdateMovementSpeed();

	UE_LOG(LogTemp, Log, TEXT("香子兰检测：玩家按下了 Shift，冲刺请求已激活！"));
}

void USprintComponent::StopSprinting()
{
	bSprintRequested = false;
}

void USprintComponent::SetMovementInputActive(bool bActive)
{
	bMovementInputActive = bActive;
	if (!bActive)
	{
		bSprintAfterDodge = false;
	}
}

bool USprintComponent::CanStartSprintingAfterDodge() const
{
	const float AvailableStamina = GetCurrentStamina();
	const bool bHasArbiter = CombatArbiterComp.IsValid();
	const bool bFreeExploreSprint = bFreeSprintOutOfCombat && bHasArbiter && !CombatArbiterComp->IsInCombat();
	const bool bStaminaBlocked = !bFreeExploreSprint && (bStaminaDrained || AvailableStamina <= 0.f);
	if (!OwnerCharacter || !MovementComp || !bMovementInputActive ||
		bStaminaBlocked || !MovementComp->IsMovingOnGround() || OwnerCharacter->bIsCrouched)
	{
		return false;
	}
	if (bHasArbiter && !CombatArbiterComp->CanSprint())
	{
		return false;
	}
	const AController* Controller = OwnerCharacter->GetController();
	if (!Controller || Controller->IsMoveInputIgnored() || (AbilitySystemComponent &&
		(AbilitySystemComponent->IsExecutionLocked() ||
		 AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking))))
	{
		return false;
	}
	if (bHasArbiter)
	{
		return true;
	}
	if (!StateMachine)
	{
		return false;
	}
	const ECharacterState State = StateMachine->GetCurrentState();
	return State == ECharacterState::Idle || State == ECharacterState::Moving || State == ECharacterState::Sprinting;
}

void USprintComponent::StartSprintingAfterDodge()
{
	if (CanStartSprintingAfterDodge() && (!AbilitySystemComponent ||
		(!AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dodging) &&
		 !AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking) &&
		 !AbilitySystemComponent->IsExecutionLocked())))
	{
		bSprintAfterDodge = true;
		// 交接本帧就更新动画所读的状态，避免等下一个组件 Tick 再出现一帧走路/起跑。
		// 跑速插值和持续耗耐仍由正常 Tick 处理，不额外推进时间或重复扣费。
		bIsActurallySprinting = true;
		if (!CombatArbiterComp.IsValid())
		{
			StateMachine->SetState(ECharacterState::Sprinting);
		}
	}
}

float USprintComponent::GetCurrentStaminaPercent() const
{
	const float Maximum = GetMaxStamina();
	return Maximum > 0.f ? GetCurrentStamina() / Maximum : 0.f;
}

float USprintComponent::GetCurrentStamina() const
{
	return AbilityAttributeSet ? AbilityAttributeSet->GetStamina() : 0.f;
}

float USprintComponent::GetMaxStamina() const
{
	return AbilityAttributeSet ? AbilityAttributeSet->GetMaxStamina() : 0.f;
}

void USprintComponent::StaminaChange(float Delta)
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->ApplyStaminaChange(Delta);
	}
}

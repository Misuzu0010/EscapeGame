// Fill out your copyright notice in the Description page of Project Settings.


#include "Character/Components/SprintComponent.h"
#include "GameFramework/Character.h" 
#include "GameFramework/CharacterMovementComponent.h" 
#include "Character/Components/StateMachineComponent.h" 
#include "Character/EscapeGameCharacter.h"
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
	CurrentStamina = MaxStamina;

	// ...
}
void USprintComponent::SetSpeedBuffMultiplier(float NewMultiplier)
{
	CurrentBuffMultiplier = NewMultiplier;

	// 每次 Buff 改变，立刻更新当前速度
	//UpdateMovementSpeed();

	UE_LOG(LogTemp, Log, TEXT("喵！速度倍率变了: %f"), CurrentBuffMultiplier);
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
	if (UWorld* World = GetWorld())
	{
		for (TPair<TSubclassOf<UObject>, FActiveSpeedBuff>& Entry : ActiveSpeedBuffs)
		{
			World->GetTimerManager().ClearTimer(Entry.Value.ExpirationTimer);
		}
		World->GetTimerManager().ClearTimer(TimerHandle_Buff);
	}
	ActiveSpeedBuffs.Reset();
	Super::EndPlay(EndPlayReason);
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
		// GAS 存在时接管 Stamina 数据；找不到时保留旧本地字段作为兼容回退。
		AbilitySystemComponent = OwnerCharacter->FindComponentByClass<UEscapeAbilitySystemComponent>();
		if (const AEscapeGameCharacter* EscapeCharacter = Cast<AEscapeGameCharacter>(OwnerCharacter))
		{
			AbilityAttributeSet = EscapeCharacter->GetAbilityAttributeSet();
		}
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
		CurrentStamina = AbilityAttributeSet ? AbilityAttributeSet->GetStamina() : MaxStamina;
		if (AbilityAttributeSet)
		{
			MaxStamina = AbilityAttributeSet->GetMaxStamina();
		}
		// 【核心修复】：刚开局时，必须主动触发一次多播代理广播，让 UI 刷新显示体力值！
		ApplyStaminaChange();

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

	if (!OwnerCharacter || !MovementComp || !StateMachine)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("Sprint Tick 跳过：OwnerCharacter=%s, MovementComp=%s, StateMachine=%s。"),
			*GetNameSafe(OwnerCharacter),
			*GetNameSafe(MovementComp),
			*GetNameSafe(StateMachine));
		return;
	}
	if (AbilityAttributeSet)
	{
		// 旧冲刺判断仍读取本地缓存，因此每帧先从权威 GAS 属性同步。
		SyncStaminaFromGAS();
	}
	float OldStamina = CurrentStamina;

	// 1. 体力耗尽检测
	if (CurrentStamina <= 0.0f)
	{
		CurrentStamina = 0.0f;
		bStaminaDrained = true;
		MovementComp->MaxWalkSpeed = WalkSpeed * CurrentBuffMultiplier;

		// 只有当前正在冲刺，体力干涸了才退回 Moving
		if (StateMachine->GetCurrentState() == ECharacterState::Sprinting)
		{
			StateMachine->SetState(ECharacterState::Moving);
		}
	}

	ECharacterState CurrentState = StateMachine->GetCurrentState();
	const bool bHasMovement = !OwnerCharacter->GetVelocity().IsZero() || (bSprintAfterDodge && bMovementInputActive);
	const bool bCanStartSprint = CurrentState == ECharacterState::Moving || CurrentState == ECharacterState::Idle;
	const bool bCanKeepSprint = CurrentState == ECharacterState::Sprinting;
	const bool bDodging = AbilitySystemComponent &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dodging);
	const bool bAttacking = AbilitySystemComponent &&
		AbilitySystemComponent->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking);
	const bool bMoveIgnored = OwnerCharacter->GetController() && OwnerCharacter->GetController()->IsMoveInputIgnored();
	if (bSprintAfterDodge && (!bMovementInputActive || (!bCanStartSprint && !bCanKeepSprint) ||
		bDodging || bAttacking || bMoveIgnored || bStaminaDrained ||
		!MovementComp->IsMovingOnGround() || OwnerCharacter->bIsCrouched))
	{
		bSprintAfterDodge = false;
	}
	const bool bWantsSprint = IsSprintRequested();

	// 开始冲刺和维持冲刺分开判断，避免进入 Sprinting 后下一帧被自己打断。
	bIsActurallySprinting = bWantsSprint && (bCanStartSprint || bCanKeepSprint) &&
		!bDodging && !bMoveIgnored && bHasMovement && !bStaminaDrained &&
		MovementComp->IsMovingOnGround() && !OwnerCharacter->bIsCrouched;
	const float TargetSpeed = (bIsActurallySprinting? SprintSpeed: WalkSpeed)*CurrentBuffMultiplier;
	CurrentSmoothedSpeed=FMath::FInterpTo(CurrentSmoothedSpeed,TargetSpeed,DeltaTime,SpeedInterpRate);
	MovementComp->MaxWalkSpeed = CurrentSmoothedSpeed;
	
	if (bIsActurallySprinting) 
	{
		StaminaChange(-StaminaConsumeRate * DeltaTime);
		StaminaRegenDelay = MaxStaminaRegenDelay;
		//MovementComp->MaxWalkSpeed = SprintSpeed * CurrentBuffMultiplier;
		
		if (CurrentState != ECharacterState::Sprinting)
		{
			StateMachine->SetState(ECharacterState::Sprinting);
		}
	}
	else 
	{
		//MovementComp->MaxWalkSpeed = WalkSpeed * CurrentBuffMultiplier;
		if (!bWantsSprint)
		{
			if (StaminaRegenDelay > 0.0f) StaminaRegenDelay -= DeltaTime;
			else 
			{
				if (CurrentStamina < MaxStamina) StaminaChange(StaminaRegenRate * DeltaTime);
				if (CurrentStamina > 10.0f) bStaminaDrained = false;
			}
		}
		CurrentStamina = FMath::Clamp(CurrentStamina, 0.0f, MaxStamina);

		// =======================================================
		// 【认知纠偏核心修正】：冲刺组件只负责“退款”冲刺状态，不干扰别的主动状态！
		// =======================================================
		if (CurrentState == ECharacterState::Sprinting)
		{
			if (!bIsActurallySprinting)
			{
				if (OwnerCharacter->GetVelocity().SizeSquared() < 10.0f) StateMachine->SetState(ECharacterState::Idle);
				else StateMachine->SetState(ECharacterState::Moving);
			}
		}
		else if (CurrentState == ECharacterState::Moving)
		{
			// 兜底逻辑：如果处于物理静止，C++状态自动切回 Idle
			if (OwnerCharacter->GetVelocity().SizeSquared() < 10.0f) StateMachine->SetState(ECharacterState::Idle);
		}
	}

	if (!FMath::IsNearlyEqual(OldStamina, CurrentStamina, 0.01f))
	{
		ApplyStaminaChange();
	}
}
void USprintComponent::StartSprinting()
{
	if(bStaminaDrained)
	{
		UE_LOG(LogTemp, Warning, TEXT("冲刺被拒绝：体力已耗尽，CurrentStamina=%.2f, MaxStamina=%.2f。"), CurrentStamina, MaxStamina);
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
	const float AvailableStamina = AbilityAttributeSet ? AbilityAttributeSet->GetStamina() : CurrentStamina;
	if (!OwnerCharacter || !MovementComp || !StateMachine || !bMovementInputActive ||
		bStaminaDrained || AvailableStamina <= 0.f || !MovementComp->IsMovingOnGround() || OwnerCharacter->bIsCrouched)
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
		StateMachine->SetState(ECharacterState::Sprinting);
	}
}

float USprintComponent::GetCurrentStaminaPercent() const
{
	return MaxStamina>0.f?CurrentStamina / MaxStamina:0.f;

}

float USprintComponent::GetCurrentStamina() const
{
	return CurrentStamina;
}
void USprintComponent::StaminaChange(float Delta)
{
	if (AbilitySystemComponent && AbilityAttributeSet)
	{
		// 迁移路径通过 ASC 修改属性，让 AttributeSet Clamp 与 HUD 委托保持一致。
		AbilitySystemComponent->ApplyModToAttribute(
			UEscapeAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, Delta);
		SyncStaminaFromGAS();
		return;
	}

	CurrentStamina += Delta;
	if (CurrentStamina > MaxStamina)
	{
		CurrentStamina = MaxStamina;
	}
	if (OnStaminaChanged.IsBound())
	{
		OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	}
}

void USprintComponent::ApplyMaxChange(float Delta)
{
	if (AbilitySystemComponent && AbilityAttributeSet)
	{
		// 最大耐力也写回 GAS，避免旧组件与 AttributeSet 形成两个数据源。
		AbilitySystemComponent->ApplyModToAttribute(
			UEscapeAttributeSet::GetMaxStaminaAttribute(), EGameplayModOp::Additive, Delta);
		SyncStaminaFromGAS();
		return;
	}

	MaxStamina += Delta;
	if (MaxStamina < 0.0f)MaxStamina = 0.0f;
	if (OnStaminaChanged.IsBound())
	{
		OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	}
}

void USprintComponent::SyncStaminaFromGAS()
{
	if (!AbilityAttributeSet)
	{
		return;
	}

	MaxStamina = AbilityAttributeSet->GetMaxStamina();
	CurrentStamina = FMath::Clamp(AbilityAttributeSet->GetStamina(), 0.f, MaxStamina);
	if (OnStaminaChanged.IsBound())
	{
		OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	}
}

void USprintComponent::ApplyStaminaChange()
{
	if (OnStaminaChanged.IsBound())
	{
		OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	}
}

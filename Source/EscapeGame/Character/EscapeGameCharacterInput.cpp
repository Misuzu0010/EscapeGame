// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/EscapeGameCharacter.h"

#include "Abilities/GameplayAbility.h"
#include "Character/EscapeGamePlayerController.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Core/EscapeGame.h"
#include "Core/EscapeGameplayTags.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputActionValue.h"

namespace
{
	bool IsCombatInputInterrupted(ECharacterState State)
	{
		return State == ECharacterState::Dead || State == ECharacterState::Stunned ||
			State == ECharacterState::HitReact || State == ECharacterState::KnockDown ||
			State == ECharacterState::Block;
	}
}

void AEscapeGameCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	ResetGameplayInput();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogEscapeGame, Error, TEXT("玩家输入绑定失败：%s 缺少 Enhanced Input 组件。"), *GetNameSafe(this));
		return;
	}

	// 按住类动作同时处理正常释放和 Enhanced Input 取消。
	const auto BindHeld = [Input, this](const UInputAction* Action, auto Press, auto Release)
	{
		if (Action)
		{
			Input->BindAction(Action, ETriggerEvent::Started, this, Press);
			Input->BindAction(Action, ETriggerEvent::Completed, this, Release);
			Input->BindAction(Action, ETriggerEvent::Canceled, this, Release);
		}
	};
	const auto Bind = [Input, this](const UInputAction* Action, ETriggerEvent Event, auto Handler)
	{
		if (Action)
		{
			Input->BindAction(Action, Event, this, Handler);
		}
	};

	BindHeld(JumpAction, &ThisClass::DoJumpStart, &ThisClass::DoJumpEnd);
	BindHeld(SprintAction, &ThisClass::Input_StartSprint, &ThisClass::Input_StopSprint);
	BindHeld(CrouchAction, &ThisClass::StartCrouch, &ThisClass::StopCrouch);
	Bind(MoveAction, ETriggerEvent::Triggered, &ThisClass::Move);
	Bind(MoveAction, ETriggerEvent::Completed, &ThisClass::ClearCameraRelativeMoveDirection);
	Bind(MoveAction, ETriggerEvent::Canceled, &ThisClass::ClearCameraRelativeMoveDirection);
	Bind(MouseLookAction, ETriggerEvent::Triggered, &ThisClass::Look);
	if (LookAction != MouseLookAction)
	{
		Bind(LookAction, ETriggerEvent::Triggered, &ThisClass::Look);
	}

	// 魂系独立分键与架势模型：R1(轻击)、R2(独立重击)、L2(按住架势)、Dodge(即时闪避)、L1(弹反) 各自独立采样入队列。
	BindHeld(AttackAction, &ThisClass::Input_LightAttackPressed, &ThisClass::Input_LightAttackReleased);
	BindHeld(HeavyAttackAction, &ThisClass::Input_HeavyAttackPressed, &ThisClass::Input_HeavyAttackReleased);
	BindHeld(StanceAction, &ThisClass::Input_StancePressed, &ThisClass::Input_StanceReleased);
	BindHeld(DodgeAction, &ThisClass::Input_DodgePressed, &ThisClass::Input_DodgeReleased);
	BindHeld(ParryAction, &ThisClass::Input_ParryPressed, &ThisClass::Input_ParryReleased);
	Bind(LockOnAction, ETriggerEvent::Started, &ThisClass::Input_ToggleLockOn);
	BindHeld(ExecutionAction, &ThisClass::Input_Execution, &ThisClass::Input_ExecutionReleased);
	Bind(UseItemAction, ETriggerEvent::Started, &ThisClass::Input_UseItem);
	Bind(UseItemAction, ETriggerEvent::Completed, &ThisClass::Input_UseItemReleased);
	Bind(UseItemAction, ETriggerEvent::Canceled, &ThisClass::Input_UseItemReleased);
	Bind(InteractAction, ETriggerEvent::Started, &ThisClass::Input_Interact);
	Bind(InteractAction, ETriggerEvent::Completed, &ThisClass::Input_InteractReleased);
	Bind(InteractAction, ETriggerEvent::Canceled, &ThisClass::Input_InteractReleased);
	// ToggleCameraAction（第一人称切换）已废弃，不再绑定输入。

	// GameAndUI 下允许菜单自己的快捷键关闭已打开的界面。
	if (InventoryAction && InteractComp)
	{
		Input->BindAction(InventoryAction, ETriggerEvent::Started, InteractComp, &UInteractComponent::RequestToggleInventory);
	}
	Bind(QuestAction, ETriggerEvent::Started, &ThisClass::Input_ToggleQuestJournal);
}

bool AEscapeGameCharacter::CanRouteGameplayInput() const
{
	const AEscapeGamePlayerController* PC = Cast<AEscapeGamePlayerController>(GetController());
	return !PC || !PC->HasModalGameplayInput();
}

bool AEscapeGameCharacter::CanRouteCombatInput() const
{
	if (!AbilitySystemComponent || !CanRouteGameplayInput() || AbilitySystemComponent->IsExecutionLocked())
	{
		return false;
	}
	if (CombatArbiterComp)
	{
		const EMasterCombatState MasterState = CombatArbiterComp->GetMasterState();
		// 仅绝对硬控(Dead/KnockDown/Stunned/Execution)直接拒收输入；常规 HitReact 允许收集 Dodge 脱出预输入。
		return MasterState != EMasterCombatState::Dead &&
			MasterState != EMasterCombatState::KnockDown &&
			MasterState != EMasterCombatState::Stunned &&
			MasterState != EMasterCombatState::Execution;
	}
	return !StateMachineComp || !IsCombatInputInterrupted(StateMachineComp->GetCurrentState());
}

bool AEscapeGameCharacter::CanResolveGroundAttack() const
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	return Movement && Movement->IsMovingOnGround() && !bPressedJump;
}

void AEscapeGameCharacter::Input_AttackPressed()
{
	Input_LightAttackPressed();
}

void AEscapeGameCharacter::Input_AttackHeld()
{
	// 独立分键模式下不再使用按住 0.3s 判定。
}

void AEscapeGameCharacter::Input_AttackReleased()
{
	Input_LightAttackReleased();
}

void AEscapeGameCharacter::Input_LightAttackPressed()
{
	if (!CanRouteCombatInput())
	{
		return;
	}
	if (ActionRequestComp && CombatArbiterComp)
	{
		ActionRequestComp->NotifyLightAttackPressed();
		return;
	}
	SubmitLightAttackInput();
}

void AEscapeGameCharacter::Input_LightAttackReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyLightAttackReleased();
	}
	CancelAttackInput();
}

void AEscapeGameCharacter::Input_HeavyAttackPressed()
{
	if (!CanRouteCombatInput())
	{
		return;
	}
	if (ActionRequestComp && CombatArbiterComp)
	{
		ActionRequestComp->NotifyHeavyAttackPressed();
		return;
	}
	const FGameplayAbilitySpec* Spec = (AbilitySystemComponent && PowerAttackAbilityClass)
		? AbilitySystemComponent->FindAbilitySpecFromClass(PowerAttackAbilityClass)
		: nullptr;
	if (Spec)
	{
		AbilitySystemComponent->TryActivateAbility(Spec->Handle);
	}
}

void AEscapeGameCharacter::Input_HeavyAttackReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyHeavyAttackReleased();
	}
}

void AEscapeGameCharacter::Input_StancePressed()
{
	if (!CanRouteCombatInput())
	{
		return;
	}
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyStancePressed();
	}
}

void AEscapeGameCharacter::Input_StanceReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyStanceReleased();
	}
}

void AEscapeGameCharacter::ResolveAttackPress(bool bReleased)
{
	// 已由独立分键 + UActionRequestComponent 替代，保留空实现避免旧绑定报错。
}

void AEscapeGameCharacter::CancelAttackInput()
{
	AttackPressState = EAttackPressState::Idle;
	AttackHoldDeadline = 0.0;
}

void AEscapeGameCharacter::ResetGameplayInput()
{
	CancelAttackInput();
	LastDodgeInputTime = -1.0;
	ClearCameraRelativeMoveDirection();
	if (ActionRequestComp)
	{
		ActionRequestComp->SetActionHeld(ECombatActionRequest::LightAttack, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::HeavyAttack, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Stance, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Dodge, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Parry, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Execution, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::UseItem, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Jump, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Interact, false);
		ActionRequestComp->ClearAllBuffers(false);
	}
	StopJumping();
	Input_StopSprint();
	StopCrouch();
}

void AEscapeGameCharacter::UnPossessed()
{
	ResetGameplayInput();
	Super::UnPossessed();
}

void AEscapeGameCharacter::HandleInputStateChanged(ECharacterState NewState, ECharacterState OldState)
{
	if (NewState == ECharacterState::Dead && CombatTargetingComp)
	{
		CombatTargetingComp->ClearLock();
	}

	if (IsCombatInputInterrupted(NewState))
	{
		CancelAttackInput();
		LastDodgeInputTime = -1.0;
	}
}

void AEscapeGameCharacter::Input_StartSprint()
{
	if (!CanRouteGameplayInput())
	{
		return;
	}
	if (CombatArbiterComp && CombatArbiterComp->IsHardControlledOrDead())
	{
		return;
	}
	if (bIsCrouched)
	{
		StopCrouch();
	}
	if (SprintComp)
	{
		SprintComp->StartSprinting();
	}
}

void AEscapeGameCharacter::Input_StopSprint()
{
	if (SprintComp)
	{
		SprintComp->StopSprinting();
	}
}

void AEscapeGameCharacter::Input_Interact(const FInputActionValue& Value)
{
	if (!CanRouteGameplayInput())
	{
		return;
	}
	if (ActionRequestComp && Value.Get<bool>())
	{
		ActionRequestComp->NotifyInteractPressed();
	}
	if (CombatArbiterComp && !CombatArbiterComp->CanInteract())
	{
		return;
	}
	if (InteractComp)
	{
		const bool bInteracted = InteractComp->TryInteract();
		// 仅在交互成功且未切入模态对话UI时短暂占用交互护盾态，避免交互后同帧误挥刀。
		if (bInteracted && CanRouteGameplayInput() && CombatArbiterComp)
		{
			CombatArbiterComp->BeginInteractionState(0.2f);
		}
	}
}

void AEscapeGameCharacter::Input_InteractReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyInteractReleased();
	}
}

void AEscapeGameCharacter::Input_UseItem(const FInputActionValue& Value)
{
	if (!CanRouteCombatInput())
	{
		return;
	}

	const bool bIsPressed = Value.Get<bool>();
	if (!bIsPressed)
	{
		return;
	}

	if (ActionRequestComp && CombatArbiterComp)
	{
		ActionRequestComp->NotifyUseItemPressed();
		return;
	}

	if (InventoryComp)
	{
		InventoryComp->UseItem(CurrentSelectedSlotIndex);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("使用物品失败：InventoryComp 为空，Slot=%d。"), CurrentSelectedSlotIndex);
	}
}

void AEscapeGameCharacter::Input_UseItemReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyUseItemReleased();
	}
}

void AEscapeGameCharacter::SubmitLightAttackInput()
{
	if (!CanRouteCombatInput() || !AbilitySystemComponent)
	{
		return;
	}
	if (ActionRequestComp && CombatArbiterComp)
	{
		ActionRequestComp->SubmitAIActionRequest(ECombatActionRequest::LightAttack);
		return;
	}
	FGameplayTagContainer LightComboTags;
	LightComboTags.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	if (!AbilitySystemComponent->TryActivateAbilitiesByTag(LightComboTags, true))
	{
		AbilitySystemComponent->HandleLightComboInput();
	}
}

void AEscapeGameCharacter::Input_Dodge()
{
	Input_DodgePressed();
}

void AEscapeGameCharacter::Input_DodgePressed()
{
	if (!CanRouteCombatInput())
	{
		return;
	}
	if (ActionRequestComp && CombatArbiterComp)
	{
		// 移除 0.28s 双击阻塞：单按即闪避（支持在闪避取消窗内连按派生翻滚）。
		ActionRequestComp->NotifyDodgePressed();
		return;
	}

	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement || !Movement->IsMovingOnGround() || bPressedJump || !AbilitySystemComponent)
	{
		return;
	}
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Dodge);
	AbilitySystemComponent->TryActivateAbilitiesByTag(AbilityTags, true);
}

void AEscapeGameCharacter::Input_DodgeReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyDodgeReleased();
	}
}

void AEscapeGameCharacter::Input_Parry()
{
	Input_ParryPressed();
}

void AEscapeGameCharacter::Input_ParryPressed()
{
	if (!CanRouteCombatInput())
	{
		return;
	}
	if (ActionRequestComp && CombatArbiterComp)
	{
		ActionRequestComp->NotifyParryPressed();
		return;
	}

	if (AbilitySystemComponent)
	{
		FGameplayTagContainer AbilityTags;
		AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Parry);
		AbilitySystemComponent->TryActivateAbilitiesByTag(AbilityTags, true);
	}
}

void AEscapeGameCharacter::Input_ParryReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyParryReleased();
	}
}

void AEscapeGameCharacter::Input_ToggleLockOn()
{
	// 执行处决或硬直时不新选目标，但已锁定时仍可手动解除；菜单持有输入时不处理。
	if (CombatTargetingComp && CanRouteGameplayInput() &&
		(CombatTargetingComp->IsLocked() || CanRouteCombatInput()))
	{
		CombatTargetingComp->ToggleLock();
	}
}

void AEscapeGameCharacter::Input_Execution()
{
	if (!CanRouteCombatInput() || !CombatTargetingComp)
	{
		return;
	}
	if (ActionRequestComp && CombatArbiterComp)
	{
		ActionRequestComp->NotifyExecutionPressed();
		return;
	}

	AActor* TargetActor = CombatTargetingComp->GetCurrentTarget();
	if (!TargetActor || !AbilitySystemComponent)
	{
		return;
	}
	AbilitySystemComponent->SetPendingExecutionTarget(TargetActor);
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Execution);
	if (!AbilitySystemComponent->TryActivateAbilitiesByTag(AbilityTags, true))
	{
		AbilitySystemComponent->SetPendingExecutionTarget(nullptr);
	}
}

void AEscapeGameCharacter::Input_ExecutionReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyExecutionReleased();
	}
}

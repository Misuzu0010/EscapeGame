// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/EscapeGameCharacter.h"

#include "Character/EscapeGamePlayerController.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Core/EscapeGame.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"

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

	// 魂系独立分键与架势模型：R1(轻击)、R2(独立重击)、L2(按住架势)、Dodge(即时闪避)、Roll(独立翻滚)、L1(弹反) 统一经 Layer 1 入队。
	BindHeld(AttackAction, &ThisClass::Input_LightAttackPressed, &ThisClass::Input_LightAttackReleased);
	BindHeld(HeavyAttackAction, &ThisClass::Input_HeavyAttackPressed, &ThisClass::Input_HeavyAttackReleased);
	BindHeld(StanceAction, &ThisClass::Input_StancePressed, &ThisClass::Input_StanceReleased);
	BindHeld(DodgeAction, &ThisClass::Input_DodgePressed, &ThisClass::Input_DodgeReleased);
	BindHeld(RollAction, &ThisClass::Input_RollPressed, &ThisClass::Input_RollReleased);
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

	// GameAndUI 下允许菜单自己的快捷键关闭已打开的界面；直接转发兼顾延迟 Possess 与 InteractComp 委托。
	Bind(InventoryAction, ETriggerEvent::Started, &ThisClass::Input_ToggleInventory);
	Bind(QuestAction, ETriggerEvent::Started, &ThisClass::Input_ToggleQuestJournal);
	Bind(AttributesAction, ETriggerEvent::Started, &ThisClass::Input_ToggleCharacterAttributes);

	// 快捷栏 1~5 号槽位切换。
	Bind(HotbarSlot1Action, ETriggerEvent::Started, &ThisClass::Input_SelectHotbarSlot1);
	Bind(HotbarSlot2Action, ETriggerEvent::Started, &ThisClass::Input_SelectHotbarSlot2);
	Bind(HotbarSlot3Action, ETriggerEvent::Started, &ThisClass::Input_SelectHotbarSlot3);
	Bind(HotbarSlot4Action, ETriggerEvent::Started, &ThisClass::Input_SelectHotbarSlot4);
	Bind(HotbarSlot5Action, ETriggerEvent::Started, &ThisClass::Input_SelectHotbarSlot5);
}

bool AEscapeGameCharacter::CanRouteGameplayInput() const
{
	const AEscapeGamePlayerController* PC = Cast<AEscapeGamePlayerController>(GetController());
	return !PC || !PC->HasModalGameplayInput();
}

bool AEscapeGameCharacter::CanRouteCombatInput() const
{
	const AEscapeGamePlayerController* PC = Cast<AEscapeGamePlayerController>(GetController());
	if (!AbilitySystemComponent || !CombatArbiterComp || !ActionRequestComp ||
		!CanRouteGameplayInput() || (PC && PC->IsDialogueBlockingCombat()) ||
		AbilitySystemComponent->IsExecutionLocked())
	{
		return false;
	}
	const EMasterCombatState MasterState = CombatArbiterComp->GetMasterState();
	// 仅绝对硬控(Dead/KnockDown/Stunned/Execution)直接拒收输入；常规 HitReact 允许收集 Dodge 脱出预输入。
	return MasterState != EMasterCombatState::Dead &&
		MasterState != EMasterCombatState::KnockDown &&
		MasterState != EMasterCombatState::Stunned &&
		MasterState != EMasterCombatState::Execution;
}

void AEscapeGameCharacter::Input_LightAttackPressed()
{
	if (CanRouteCombatInput())
	{
		ActionRequestComp->NotifyLightAttackPressed();
	}
}

void AEscapeGameCharacter::Input_LightAttackReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyLightAttackReleased();
	}
}

void AEscapeGameCharacter::Input_HeavyAttackPressed()
{
	if (CanRouteCombatInput())
	{
		ActionRequestComp->NotifyHeavyAttackPressed();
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
	if (CanRouteCombatInput())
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

void AEscapeGameCharacter::ResetGameplayInput()
{
	ClearCameraRelativeMoveDirection();
	if (ActionRequestComp)
	{
		ActionRequestComp->SetActionHeld(ECombatActionRequest::LightAttack, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::HeavyAttack, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Stance, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Dodge, false);
		ActionRequestComp->SetActionHeld(ECombatActionRequest::Roll, false);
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

void AEscapeGameCharacter::HandleDeadTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0)
	{
		if (CombatTargetingComp)
		{
			CombatTargetingComp->ClearLock();
		}
		if (OnPlayerDied.IsBound())
		{
			OnPlayerDied.Broadcast(this);
		}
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
		// 仅在交互成功且未切入模态对话 UI 时短暂占用交互护盾态，避免交互后同帧误挥刀。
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
	if (CanRouteCombatInput() && Value.Get<bool>())
	{
		ActionRequestComp->NotifyUseItemPressed();
	}
}

void AEscapeGameCharacter::Input_UseItemReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyUseItemReleased();
	}
}

void AEscapeGameCharacter::Input_DodgePressed()
{
	if (CanRouteCombatInput())
	{
		ActionRequestComp->NotifyDodgePressed();
	}
}

void AEscapeGameCharacter::Input_DodgeReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyDodgeReleased();
	}
}

void AEscapeGameCharacter::Input_RollPressed()
{
	if (CanRouteCombatInput())
	{
		ActionRequestComp->NotifyRollPressed();
	}
}

void AEscapeGameCharacter::Input_RollReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyRollReleased();
	}
}

void AEscapeGameCharacter::Input_ParryPressed()
{
	if (CanRouteCombatInput())
	{
		ActionRequestComp->NotifyParryPressed();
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
	if (CanRouteCombatInput())
	{
		ActionRequestComp->NotifyExecutionPressed();
	}
}

void AEscapeGameCharacter::Input_ExecutionReleased()
{
	if (ActionRequestComp)
	{
		ActionRequestComp->NotifyExecutionReleased();
	}
}

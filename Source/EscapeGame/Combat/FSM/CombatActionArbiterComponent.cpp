#include "Combat/FSM/CombatActionArbiterComponent.h"

#include "Abilities/GameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Character/Components/SprintComponent.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Inventory/InventoryComponent.h"

namespace
{
	/** Neutral 状态下始终开放全部基础战斗与移动请求的采集权限。 */
	constexpr uint32 NeutralActionMask =
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Execution) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Parry) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::UseItem) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Buff) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance) |
		CombatFSMHelpers::ToActionMask(ECombatActionRequest::Jump);

	/** 将仲裁器主态映射回旧 StateMachineComponent 枚举以保持 UI/AnimBP 兼容。 */
	ECharacterState ToLegacyCharacterState(EMasterCombatState MasterState)
	{
		switch (MasterState)
		{
		case EMasterCombatState::Moving:
		case EMasterCombatState::Crouching:
		case EMasterCombatState::Jumping:
			return ECharacterState::Moving;
		case EMasterCombatState::Sprinting:
			return ECharacterState::Sprinting;
		case EMasterCombatState::Stance:
		case EMasterCombatState::Attacking:
		case EMasterCombatState::Dodging:
		case EMasterCombatState::Parrying:
		case EMasterCombatState::UsingItem:
		case EMasterCombatState::Execution:
			return ECharacterState::Attacking;
		case EMasterCombatState::HitReact:
			return ECharacterState::HitReact;
		case EMasterCombatState::KnockDown:
			return ECharacterState::KnockDown;
		case EMasterCombatState::Stunned:
			return ECharacterState::Stunned;
		case EMasterCombatState::Dead:
			return ECharacterState::Dead;
		case EMasterCombatState::Interacting:
		case EMasterCombatState::Idle:
		default:
			return ECharacterState::Idle;
		}
	}

	/** 对 ASC 精准对齐某个唯一状态 Tag（保证出现次数至多为 1，防止 LooseTag 计数泄漏）。 */
	void SetUniqueLooseTag(UEscapeAbilitySystemComponent* ASC, const FGameplayTag& Tag, bool bShouldHave)
	{
		if (!ASC || !Tag.IsValid())
		{
			return;
		}

		const int32 CurrentCount = ASC->GetTagCount(Tag);
		if (bShouldHave && CurrentCount <= 0)
		{
			ASC->AddLooseGameplayTag(Tag);
		}
		else if (!bShouldHave && CurrentCount > 0)
		{
			ASC->SetLooseGameplayTagCount(Tag, 0);
		}
	}
}

UCombatActionArbiterComponent::UCombatActionArbiterComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UCombatActionArbiterComponent::OnRegister()
{
	Super::OnRegister();
	EnsureComponentsCached();
}

void UCombatActionArbiterComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureComponentsCached();
}

void UCombatActionArbiterComponent::EnsureComponentsCached()
{
	if (!CachedASC.IsValid() || !CachedWindowComp.IsValid() || !CachedActionRequestComp.IsValid())
	{
		CacheOwnerComponents();
	}

	if (!bCombatModeTagInitialized)
	{
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
		{
			SetUniqueLooseTag(ASC, EscapeGameplayTags::State_CombatMode_OutOfCombat,
				CurrentCombatMode == EExplorationCombatMode::OutOfCombat);
			SetUniqueLooseTag(ASC, EscapeGameplayTags::State_CombatMode_InCombat,
				CurrentCombatMode == EExplorationCombatMode::InCombat);
			bCombatModeTagInitialized = true;
		}
	}

	if (!bMasterTagInitialized)
	{
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
		{
			SetUniqueLooseTag(ASC, CombatFSMHelpers::MasterCombatStateToTag(CurrentMasterState), true);
			bMasterTagInitialized = true;
		}
		if (UStateMachineComponent* StateMachine = CachedStateMachineComp.Get())
		{
			StateMachine->SyncMirrorStateFromArbiter(ToLegacyCharacterState(CurrentMasterState));
		}
	}
}

void UCombatActionArbiterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get(); ASC && AbilityEndedDelegateHandle.IsValid())
	{
		ASC->OnAbilityEnded.Remove(AbilityEndedDelegateHandle);
		AbilityEndedDelegateHandle.Reset();
	}
	if (UActionRequestComponent* ActionRequest = CachedActionRequestComp.Get())
	{
		ActionRequest->SetManagedByArbiter(false);
	}
	if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
	{
		WindowComp->SetManagedByArbiter(false);
	}

	Super::EndPlay(EndPlayReason);
}

void UCombatActionArbiterComponent::CacheOwnerComponents()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner))
	{
		return;
	}

	ACharacter* CharacterOwner = Cast<ACharacter>(Owner);
	CachedCharacter = CharacterOwner;
	CachedASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>();
	CachedActionRequestComp = Owner->FindComponentByClass<UActionRequestComponent>();
	CachedWindowComp = Owner->FindComponentByClass<UCombatWindowComponent>();
	CachedStateMachineComp = Owner->FindComponentByClass<UStateMachineComponent>();
	CachedSprintComp = Owner->FindComponentByClass<USprintComponent>();
	CachedAttackRuntimeComp = Owner->FindComponentByClass<UEscapeAttackRuntimeComponent>();
	CachedTargetingComp = Owner->FindComponentByClass<UCombatTargetingComponent>();
	CachedInventoryComp = Owner->FindComponentByClass<UInventoryComponent>();

	if (UActionRequestComponent* ActionRequest = CachedActionRequestComp.Get())
	{
		ActionRequest->SetManagedByArbiter(true);
	}
	if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
	{
		WindowComp->SetManagedByArbiter(true);
	}

	// 保证先执行移动更新与 Mesh 的 AnimNotifyTick，再进入 Arbiter 窗口汇总与状态仲裁。
	if (CharacterOwner)
	{
		if (UCharacterMovementComponent* Movement = CharacterOwner->GetCharacterMovement())
		{
			AddTickPrerequisiteComponent(Movement);
		}
		if (USkeletalMeshComponent* Mesh = CharacterOwner->GetMesh())
		{
			AddTickPrerequisiteComponent(Mesh);
		}
	}

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get(); ASC && !AbilityEndedDelegateHandle.IsValid())
	{
		AbilityEndedDelegateHandle = ASC->OnAbilityEnded.AddUObject(
			this, &UCombatActionArbiterComponent::HandleASCAbilityEnded);
	}
}

void UCombatActionArbiterComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	StepFSMFrame(DeltaTime);
}

void UCombatActionArbiterComponent::StepFSMFrame(float DeltaTime)
{
	EnsureComponentsCached();

	if (CurrentMasterState == EMasterCombatState::Interacting)
	{
		InteractionRemainingSeconds -= FMath::Max(0.f, DeltaTime);
		if (InteractionRemainingSeconds <= 0.f)
		{
			EndInteractionState();
		}
	}

	// 1. 窗口心跳刷新与过期裁剪，彻底防止残余 LooseTag 或幽灵碰撞检测。
	if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
	{
		WindowComp->RefreshAndPruneWindows(DeltaTime);
	}

	// 2. 维护连续受击脱出计数器的中立期衰退。
	if (IsNeutralLocomotionState() && ComboContext.ConsecutiveHitCount > 0)
	{
		IdleSinceLastHitSeconds += FMath::Max(0.f, DeltaTime);
		if (IdleSinceLastHitSeconds >= HitChainResetDelaySeconds)
		{
			ComboContext.ResetHitChain();
			IdleSinceLastHitSeconds = 0.f;
		}
	}
	else if (CurrentMasterState != EMasterCombatState::HitReact)
	{
		IdleSinceLastHitSeconds = 0.f;
	}

	// 3. 推进输入采样与双门控过滤。
	UActionRequestComponent* ActionRequest = CachedActionRequestComp.Get();
	if (ActionRequest)
	{
		uint32 AllowLatchMask = 0u;
		uint32 AllowEmitMask = 0u;
		ComputeFrameWindowMasks(AllowLatchMask, AllowEmitMask);
		ActionRequest->AdvanceFrame(DeltaTime, AllowLatchMask, AllowEmitMask);
	}

	// 4. Level 1 被动抢占仲裁（永远压倒任何主动意图） -> Level 2 主动仲裁 -> 上层探索/交战态。
	if (!EvaluatePassiveTransitions(DeltaTime))
	{
		EvaluateActiveTransitions(DeltaTime);
	}
	UpdateExplorationCombatMode(DeltaTime);

	if (ActionRequest)
	{
		ActionRequest->FinalizeFrame();
	}
}

bool UCombatActionArbiterComponent::CanSprint() const
{
	return CurrentMasterState == EMasterCombatState::Idle ||
		CurrentMasterState == EMasterCombatState::Moving ||
		CurrentMasterState == EMasterCombatState::Crouching ||
		CurrentMasterState == EMasterCombatState::Sprinting;
}

bool UCombatActionArbiterComponent::IsNeutralLocomotionState() const
{
	return CurrentMasterState == EMasterCombatState::Idle ||
		CurrentMasterState == EMasterCombatState::Moving ||
		CurrentMasterState == EMasterCombatState::Crouching ||
		CurrentMasterState == EMasterCombatState::Sprinting ||
		CurrentMasterState == EMasterCombatState::Jumping;
}

bool UCombatActionArbiterComponent::IsInCombatActionState() const
{
	return CurrentMasterState == EMasterCombatState::Interacting ||
		CurrentMasterState == EMasterCombatState::Stance ||
		CurrentMasterState == EMasterCombatState::Attacking ||
		CurrentMasterState == EMasterCombatState::Dodging ||
		CurrentMasterState == EMasterCombatState::Parrying ||
		CurrentMasterState == EMasterCombatState::UsingItem ||
		CurrentMasterState == EMasterCombatState::Execution;
}

bool UCombatActionArbiterComponent::CanCrouch() const
{
	if (CurrentMasterState != EMasterCombatState::Idle &&
		CurrentMasterState != EMasterCombatState::Moving &&
		CurrentMasterState != EMasterCombatState::Crouching)
	{
		return false;
	}
	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	if (Movement && !Movement->IsMovingOnGround())
	{
		return false;
	}
	const USprintComponent* SprintComp = CachedSprintComp.Get();
	return !SprintComp || !SprintComp->ReturnSprintState();
}

bool UCombatActionArbiterComponent::CanInteract() const
{
	if (IsHardControlledOrDead() || IsInCombatActionState())
	{
		return false;
	}
	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	return !Movement || Movement->IsMovingOnGround();
}

bool UCombatActionArbiterComponent::BeginInteractionState(float Duration)
{
	EnsureComponentsCached();
	if (!CanInteract())
	{
		return false;
	}

	if (USprintComponent* SprintComp = CachedSprintComp.Get())
	{
		SprintComp->StopSprinting();
	}
	if (UActionRequestComponent* ActionRequest = CachedActionRequestComp.Get())
	{
		ActionRequest->ClearAllBuffers(false);
	}
	InteractionRemainingSeconds = FMath::Max(0.05f, Duration);
	SetMasterState(EMasterCombatState::Interacting);
	return true;
}

void UCombatActionArbiterComponent::EndInteractionState()
{
	InteractionRemainingSeconds = 0.f;
	if (CurrentMasterState == EMasterCombatState::Interacting)
	{
		SyncNeutralLocomotionState();
	}
}

void UCombatActionArbiterComponent::EnterCombatMode()
{
	EnsureComponentsCached();
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return;
	}
	TimeSinceLastCombatActivity = 0.f;
	if (CurrentCombatMode == EExplorationCombatMode::InCombat)
	{
		return;
	}

	const EExplorationCombatMode OldMode = CurrentCombatMode;
	CurrentCombatMode = EExplorationCombatMode::InCombat;
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_CombatMode_OutOfCombat, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_CombatMode_InCombat, true);
		bCombatModeTagInitialized = true;
	}
	OnCombatModeChanged.Broadcast(CurrentCombatMode, OldMode);
}

void UCombatActionArbiterComponent::ExitCombatMode()
{
	EnsureComponentsCached();
	TimeSinceLastCombatActivity = 0.f;
	if (CurrentCombatMode == EExplorationCombatMode::OutOfCombat)
	{
		return;
	}

	const EExplorationCombatMode OldMode = CurrentCombatMode;
	CurrentCombatMode = EExplorationCombatMode::OutOfCombat;
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_CombatMode_InCombat, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_CombatMode_OutOfCombat, true);
		bCombatModeTagInitialized = true;
	}
	OnCombatModeChanged.Broadcast(CurrentCombatMode, OldMode);
}

void UCombatActionArbiterComponent::SetExternalCombatThreatActive(bool bActive)
{
	bExternalCombatThreatActive = bActive;
	if (bActive)
	{
		EnterCombatMode();
	}
}

void UCombatActionArbiterComponent::UpdateExplorationCombatMode(float DeltaTime)
{
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		bExternalCombatThreatActive = false;
		ExitCombatMode();
		return;
	}

	const bool bHasCombatLock = CachedTargetingComp.IsValid() && CachedTargetingComp->IsLocked();
	const bool bActiveCombatHold =
		(CurrentMasterState == EMasterCombatState::Stance ||
		 CurrentMasterState == EMasterCombatState::Attacking ||
		 CurrentMasterState == EMasterCombatState::Parrying ||
		 CurrentMasterState == EMasterCombatState::Execution) ||
		(CurrentCombatMode == EExplorationCombatMode::InCombat && CurrentMasterState == EMasterCombatState::Dodging) ||
		IsHardControlledOrDead() ||
		bHasCombatLock ||
		bExternalCombatThreatActive;

	if (bHasCombatLock || bExternalCombatThreatActive)
	{
		EnterCombatMode();
		return;
	}

	if (CurrentCombatMode == EExplorationCombatMode::InCombat)
	{
		if (bActiveCombatHold)
		{
			TimeSinceLastCombatActivity = 0.f;
		}
		else
		{
			TimeSinceLastCombatActivity += FMath::Max(0.f, DeltaTime);
			if (TimeSinceLastCombatActivity >= OutOfCombatDelaySeconds)
			{
				ExitCombatMode();
			}
		}
	}
}

void UCombatActionArbiterComponent::RegisterSprintComponent(USprintComponent* InSprintComp)
{
	if (IsValid(InSprintComp))
	{
		CachedSprintComp = InSprintComp;
	}
}

void UCombatActionArbiterComponent::EnsureStandingFromCrouch()
{
	if (ACharacter* CharacterOwner = CachedCharacter.Get(); CharacterOwner && CharacterOwner->bIsCrouched)
	{
		CharacterOwner->UnCrouch();
		if (UCharacterMovementComponent* Movement = CharacterOwner->GetCharacterMovement())
		{
			Movement->bWantsToCrouch = false;
			Movement->UnCrouch(false);
		}
	}
}

void UCombatActionArbiterComponent::ResetForRespawn()
{
	EnsureComponentsCached();

	const EMasterCombatState OldState = CurrentMasterState;
	bDeathPending = false;
	bExternalCombatThreatActive = false;
	InteractionRemainingSeconds = 0.f;
	TimeSinceLastCombatActivity = 0.f;
	IdleSinceLastHitSeconds = 0.f;
	ComboContext.ResetAll();

	CancelActiveCombatActionsForPreemption(true);

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		SetUniqueLooseTag(ASC, CombatFSMHelpers::MasterCombatStateToTag(OldState), false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Master_Dead, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Master_Idle, true);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::Action_State_Dead, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Debuff_Stun, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Debuff_Knockdown, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Status_Blocking, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Lock_DeathDeferred, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Lock_PhaseTransition, false);
		bMasterTagInitialized = true;
	}

	CurrentMasterState = EMasterCombatState::Idle;
	if (UStateMachineComponent* StateMachine = CachedStateMachineComp.Get())
	{
		StateMachine->ResetForRespawn();
	}
	EnsureStandingFromCrouch();
	if (OldState != EMasterCombatState::Idle)
	{
		OnMasterStateChanged.Broadcast(EMasterCombatState::Idle, OldState);
	}
	ExitCombatMode();
}

bool UCombatActionArbiterComponent::IsHardControlledOrDead() const
{
	return CurrentMasterState == EMasterCombatState::HitReact ||
		CurrentMasterState == EMasterCombatState::KnockDown ||
		CurrentMasterState == EMasterCombatState::Stunned ||
		CurrentMasterState == EMasterCombatState::Execution ||
		CurrentMasterState == EMasterCombatState::Dead;
}

void UCombatActionArbiterComponent::ComputeFrameWindowMasks(uint32& OutLatchMask, uint32& OutEmitMask) const
{
	OutLatchMask = 0u;
	OutEmitMask = 0u;

	const UCombatWindowComponent* WindowComp = CachedWindowComp.Get();
	const UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	auto IsWindowOpen = [WindowComp, ASC](const FGameplayTag& Tag) -> bool
	{
		return (WindowComp && WindowComp->IsWindowOpen(Tag)) ||
			(ASC && ASC->HasMatchingGameplayTag(Tag));
	};

	const ACharacter* OwnerChar = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = OwnerChar ? OwnerChar->GetCharacterMovement() : nullptr;
	const bool bIsAirborne = Movement && Movement->IsFalling();

	switch (CurrentMasterState)
	{
	case EMasterCombatState::Dead:
	case EMasterCombatState::Execution:
	case EMasterCombatState::KnockDown:
	case EMasterCombatState::Stunned:
		// 绝对锁定态不采集、不发射任何主动请求。
		return;

	case EMasterCombatState::HitReact:
		// 常规受击允许提前预输入闪避/翻滚；若达到连击脱出阈值或受击末段开窗，立刻放行脱出。
		OutLatchMask = CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge) |
			CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll);
		if (ComboContext.ConsecutiveHitCount >= ChainHitEscapeThreshold ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeCancel) ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel))
		{
			OutEmitMask = OutLatchMask;
		}
		return;

	case EMasterCombatState::Idle:
	case EMasterCombatState::Moving:
	case EMasterCombatState::Crouching:
	case EMasterCombatState::Sprinting:
		OutLatchMask = NeutralActionMask;
		// 空中仅允许触发跳劈，其余落地后才允许的动作（闪避/重击/架势等）暂留 Latch 缓冲等待落地发射。
		OutEmitMask = bIsAirborne
			? CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack)
			: NeutralActionMask;
		return;

	case EMasterCombatState::Interacting:
		// 交互保护窗期间阻止误开攻击与架势，仅保留高优先闪避/翻滚脱出能力。
		OutLatchMask = CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge) |
			CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll);
		OutEmitMask = bIsAirborne ? 0u : OutLatchMask;
		return;

	case EMasterCombatState::Jumping:
		OutLatchMask = NeutralActionMask;
		OutEmitMask = bIsAirborne
			? CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack)
			: NeutralActionMask;
		return;

	case EMasterCombatState::Stance:
		OutLatchMask = NeutralActionMask;
		OutEmitMask = NeutralActionMask;
		return;

	case EMasterCombatState::Attacking:
		OutLatchMask = NeutralActionMask | CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel);
		if (bActiveActionInBlendOut || !HasActiveMasterAbility())
		{
			OutEmitMask = OutLatchMask;
			return;
		}
		if (IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeCancel))
		{
			OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::Execution) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Parry) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance);
		}
		if (IsWindowOpen(EscapeGameplayTags::Window_Combat_Combo))
		{
			OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance);
		}
		if (IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel))
		{
			OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Jump) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::UseItem) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Buff);
		}
		return;

	case EMasterCombatState::Dodging:
		OutLatchMask = NeutralActionMask | CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel);
		if (bActiveActionInBlendOut ||
			!HasActiveMasterAbility() ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeCancel) ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_Combo) ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel))
		{
			OutEmitMask = OutLatchMask;
		}
		return;

	case EMasterCombatState::Parrying:
		OutLatchMask = NeutralActionMask | CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel);
		if (bParrySucceededThisAction)
		{
			// 弹反成功瞬间直接解锁处决/反击/闪避，手感果断不拖泥带水。
			OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::Execution) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll);
		}
		if (bActiveActionInBlendOut ||
			!HasActiveMasterAbility() ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeCancel) ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel))
		{
			OutEmitMask = OutLatchMask;
		}
		return;

	case EMasterCombatState::UsingItem:
		OutLatchMask = NeutralActionMask;
		// 半身喝药允许边走边喝，MoveCancel 不直接打断喝药；仅高优先级回避/处决/BlendOut 后允许取消。
		if (bActiveActionInBlendOut ||
			!HasActiveMasterAbility() ||
			IsWindowOpen(EscapeGameplayTags::Window_Combat_DodgeCancel))
		{
			OutEmitMask = CombatFSMHelpers::ToActionMask(ECombatActionRequest::Execution) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Parry) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Jump);
		}
		return;
	}
}

bool UCombatActionArbiterComponent::EvaluatePassiveTransitions(float DeltaTime)
{
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;

	// 1. 死亡终态锁定（若处于死后，或当前生命已归零且未挂载延迟死亡锁则立刻处死）。
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return true;
	}

	const bool bHealthDepleted = Attributes && Attributes->GetHealth() <= 0.f;
	const bool bDeathDeferredLocked = ASC && ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred);
	if ((bDeathPending || bHealthDepleted) && !bDeathDeferredLocked)
	{
		bDeathPending = false;
		CancelActiveCombatActionsForPreemption(true);
		ComboContext.ResetAll();
		SetMasterState(EMasterCombatState::Dead);
		if (UStateMachineComponent* StateMachine = CachedStateMachineComp.Get())
		{
			StateMachine->ApplyDeath();
		}
		OnPassivePreempted.Broadcast(EDamageReactionType::Death, ComboContext.LastIncomingAttackTag);
		return true;
	}

	// 2. 处决或转阶段双人锁定保护：拒绝其它主动或常规受击打断当前处决演出。
	if ((ASC && (ASC->IsExecutionLocked() || ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition))) ||
		CurrentMasterState == EMasterCombatState::Execution)
	{
		return true;
	}

	// 3. 处于硬控（KnockDown / Stunned / HitReact）期间屏蔽 Level 2（HitReact 若开出 DodgeCancel 则仍允许进入 Active 栈脱出）。
	if (CurrentMasterState == EMasterCombatState::KnockDown ||
		CurrentMasterState == EMasterCombatState::Stunned)
	{
		return true;
	}

	if (CurrentMasterState == EMasterCombatState::HitReact)
	{
		const UActionRequestComponent* ActionRequest = CachedActionRequestComp.Get();
		const bool bWantsDodgeEscape = ActionRequest &&
			(ActionRequest->HasActiveRequest(ECombatActionRequest::Dodge) ||
			 ActionRequest->HasActiveRequest(ECombatActionRequest::Roll));
		// 仅当受击脱出窗口（连击>=3 或受击后摇窗）放行时才让 Level 2 消费闪避脱出。
		return !bWantsDodgeEscape;
	}

	return false;
}

void UCombatActionArbiterComponent::EvaluateActiveTransitions(float DeltaTime)
{
	UActionRequestComponent* ActionRequest = CachedActionRequestComp.Get();
	if (!ActionRequest)
	{
		if (!IsInCombatActionState() && !IsHardControlledOrDead())
		{
			SyncNeutralLocomotionState();
		}
		return;
	}

	// 若之前在非架势态（或刚脱离攻击后摇），检查 Stance 按住退出逻辑
	if (CurrentMasterState == EMasterCombatState::Stance && !ActionRequest->IsActionHeld(ECombatActionRequest::Stance))
	{
		// 松开 L2 退出架势（若尚未被派生的 R1/R2 接管）
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
		{
			FGameplayTagContainer StanceTags;
			StanceTags.AddTag(EscapeGameplayTags::Ability_Combat_Stance);
			ASC->CancelAbilities(&StanceTags);
		}
		ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
		ActiveMasterAbilityPtr.Reset();
		SyncNeutralLocomotionState();
	}

	// 如果主动能力（或丢失锁的处决态）意外已经结束但主态未及时回落，自动收敛兜底防卡死。
	const bool bLockedInExecution = CurrentMasterState == EMasterCombatState::Execution &&
		CachedASC.IsValid() && CachedASC->IsExecutionLocked();
	if (IsInCombatActionState() &&
		CurrentMasterState != EMasterCombatState::Interacting &&
		!bLockedInExecution &&
		!HasActiveMasterAbility())
	{
		SyncNeutralLocomotionState();
	}

	// 按照魂系动作优先级严格短路仲裁：
	// 1. 处决（显式请求；或近身可执行目标下按 R1 自动升级为处决）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Execution))
	{
		if (TryExecuteExecutionRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Execution);
		}
		else
		{
			ActionRequest->RejectRequest(ECombatActionRequest::Execution, EActionRejectReason::ResourceOrStateBlocked);
		}
		return;
	}

	// 2. 翻滚 / 闪避（最高机动防卫取消权）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Roll))
	{
		if (TryExecuteDodgeOrRollRequest(true))
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Roll);
			return;
		}
		const UCharacterMovementComponent* Movement = CachedCharacter.IsValid() ? CachedCharacter->GetCharacterMovement() : nullptr;
		ActionRequest->RejectRequest(
			ECombatActionRequest::Roll,
			(Movement && Movement->IsFalling()) ? EActionRejectReason::TimingNotReady : EActionRejectReason::ResourceOrStateBlocked);
	}

	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Dodge))
	{
		const bool bChainToRoll = bUpgradeChainedDodgeToRoll && (CurrentMasterState == EMasterCombatState::Dodging);
		if (TryExecuteDodgeOrRollRequest(bChainToRoll))
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Dodge);
			return;
		}
		const UCharacterMovementComponent* Movement = CachedCharacter.IsValid() ? CachedCharacter->GetCharacterMovement() : nullptr;
		ActionRequest->RejectRequest(
			ECombatActionRequest::Dodge,
			(Movement && Movement->IsFalling()) ? EActionRejectReason::TimingNotReady : EActionRejectReason::ResourceOrStateBlocked);
	}

	// 3. 弹反（L1）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Parry))
	{
		if (TryExecuteParryRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Parry);
			return;
		}
		const UCharacterMovementComponent* Movement = CachedCharacter.IsValid() ? CachedCharacter->GetCharacterMovement() : nullptr;
		ActionRequest->RejectRequest(
			ECombatActionRequest::Parry,
			(Movement && Movement->IsFalling()) ? EActionRejectReason::TimingNotReady : EActionRejectReason::ResourceOrStateBlocked);
	}

	// 4. 使用道具 / Buff
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::UseItem))
	{
		if (TryExecuteUseItemRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::UseItem);
			return;
		}
		ActionRequest->RejectRequest(ECombatActionRequest::UseItem, EActionRejectReason::ResourceOrStateBlocked);
	}

	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Buff))
	{
		if (TryExecuteBuffRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Buff);
			return;
		}
		ActionRequest->RejectRequest(ECombatActionRequest::Buff, EActionRejectReason::ResourceOrStateBlocked);
	}

	// 5. 独立重击 / 架势重击派生（R2）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::HeavyAttack))
	{
		if (TryExecuteHeavyAttackRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::HeavyAttack);
			return;
		}
		ActionRequest->RejectRequest(ECombatActionRequest::HeavyAttack, EActionRejectReason::ResourceOrStateBlocked);
	}

	// 6. 轻击（R1：若面前存在可执行处决的目标优先路由为处决；否则触发跳劈/架势轻击/地面轻连段）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::LightAttack))
	{
		if (TryExecuteExecutionRequest() || TryExecuteLightAttackRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::LightAttack);
			return;
		}
		ActionRequest->RejectRequest(ECombatActionRequest::LightAttack, EActionRejectReason::ResourceOrStateBlocked);
	}

	// 7. 进入 L2 架势（按住 Stance 键且当前无更高优先级独占动作）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Stance) ||
		(IsNeutralLocomotionState() && CurrentMasterState != EMasterCombatState::Jumping &&
		 ActionRequest->IsActionHeld(ECombatActionRequest::Stance)))
	{
		if (CurrentMasterState != EMasterCombatState::Stance && TryExecuteStanceEnterRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Stance);
			return;
		}
	}

	// 8. 跳跃取消（中立态或 MoveCancel/BlendOut 窗口）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Jump))
	{
		if (TryExecuteJumpRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Jump);
			return;
		}
		ActionRequest->RejectRequest(ECombatActionRequest::Jump, EActionRejectReason::TimingNotReady);
	}

	// 9. 移动取消收招后摇（提前归还移动权限给 Locomotion + Inertialization）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::MoveCancel))
	{
		if (TryExecuteMoveCancelRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::MoveCancel);
			return;
		}
	}

	// 10. 若此时仍处于非主动动作态（含刚通过移动或无指令），持续刷新基础运动态
	if (!IsInCombatActionState() && !IsHardControlledOrDead())
	{
		SyncNeutralLocomotionState();
	}
}

void UCombatActionArbiterComponent::SyncNeutralLocomotionState()
{
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return;
	}

	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	const USprintComponent* SprintComp = CachedSprintComp.Get();

	if (Movement && Movement->IsFalling())
	{
		SetMasterState(EMasterCombatState::Jumping);
		return;
	}

	if (SprintComp && SprintComp->ReturnSprintState() && CanSprint())
	{
		SetMasterState(EMasterCombatState::Sprinting);
		return;
	}

	if (CharacterOwner && CharacterOwner->bIsCrouched)
	{
		SetMasterState(EMasterCombatState::Crouching);
		return;
	}

	const bool bHasMovement = (Movement && Movement->Velocity.SizeSquared2D() > 100.f) ||
		(CachedActionRequestComp.IsValid() && CachedActionRequestComp->HasMovementIntent());
	SetMasterState(bHasMovement ? EMasterCombatState::Moving : EMasterCombatState::Idle);
}

void UCombatActionArbiterComponent::SetMasterState(EMasterCombatState NewState, bool bSyncMirrorState)
{
	const EMasterCombatState OldState = CurrentMasterState;
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();

	if (bMasterTagInitialized && OldState == NewState)
	{
		return;
	}

	if (ASC)
	{
		if (bMasterTagInitialized && OldState != NewState)
		{
			SetUniqueLooseTag(ASC, CombatFSMHelpers::MasterCombatStateToTag(OldState), false);
		}
		SetUniqueLooseTag(ASC, CombatFSMHelpers::MasterCombatStateToTag(NewState), true);
		bMasterTagInitialized = true;

		// 由 Arbiter 唯一维护硬控和死亡核心状态标签，不再悬空或遗漏。
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Debuff_Stun, NewState == EMasterCombatState::Stunned);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Debuff_Knockdown, NewState == EMasterCombatState::KnockDown);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::Action_State_Dead, NewState == EMasterCombatState::Dead);
	}

	CurrentMasterState = NewState;

	if (IsNeutralLocomotionState())
	{
		bActiveActionInBlendOut = false;
		bParrySucceededThisAction = false;
		if (!ComboContext.bKeepComboAcrossState)
		{
			ComboContext.ResetAttackCombo();
		}
	}

	if (bSyncMirrorState)
	{
		if (UStateMachineComponent* StateMachine = CachedStateMachineComp.Get())
		{
			StateMachine->SyncMirrorStateFromArbiter(ToLegacyCharacterState(NewState));
		}
	}

	OnMasterStateChanged.Broadcast(NewState, OldState);
}

void UCombatActionArbiterComponent::CancelActiveCombatActionsForPreemption(bool bClearBuffers)
{
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		FGameplayTagContainer CancelTags;
		CancelTags.AddTag(EscapeGameplayTags::Ability_Combat);
		ASC->CancelAbilities(&CancelTags);
	}

	ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
	ActiveMasterAbilityPtr.Reset();
	bActiveActionInBlendOut = false;
	bParrySucceededThisAction = false;

	if (UEscapeAttackRuntimeComponent* AttackRuntime = CachedAttackRuntimeComp.Get())
	{
		AttackRuntime->EndAllAttacks();
	}
	if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
	{
		WindowComp->ForceCloseAllWindows(true);
	}
	if (bClearBuffers && CachedActionRequestComp.IsValid())
	{
		CachedActionRequestComp->ClearAllBuffers(true);
	}
	if (USprintComponent* SprintComp = CachedSprintComp.Get())
	{
		SprintComp->StopSprinting();
	}
}

void UCombatActionArbiterComponent::NotifyCombatAbilityActivated(
	UGameplayAbility* Ability,
	EMasterCombatState TargetState,
	const FGameplayTag& ActionTag,
	int32 LightComboIndex)
{
	EnsureComponentsCached();
	ActiveMasterAbilityPtr = Ability;
	ActiveMasterAbilityHandle = Ability ? Ability->GetCurrentAbilitySpecHandle() : FGameplayAbilitySpecHandle();
	bActiveActionInBlendOut = false;
	bParrySucceededThisAction = false;
	ComboContext.CurrentActionTag = ActionTag;
	if (LightComboIndex > 0)
	{
		ComboContext.LightComboIndex = LightComboIndex;
	}
	// 一旦主动展开招式或防卫，清零连续挨打脱出计数器。
	ComboContext.ResetHitChain();
	IdleSinceLastHitSeconds = 0.f;

	if (USprintComponent* SprintComp = CachedSprintComp.Get())
	{
		// 进入动作或架势立刻停掉冲刺，防止动作过程中维持奔跑倍率。
		if (TargetState != EMasterCombatState::Dodging)
		{
			SprintComp->StopSprinting();
		}
	}

	EnsureStandingFromCrouch();
	if (TargetState == EMasterCombatState::Stance ||
		TargetState == EMasterCombatState::Attacking ||
		TargetState == EMasterCombatState::Parrying ||
		TargetState == EMasterCombatState::Execution)
	{
		EnterCombatMode();
	}

	SetMasterState(TargetState);
}

void UCombatActionArbiterComponent::NotifyActiveActionBlendOut(UGameplayAbility* Ability)
{
	if (!Ability || Ability == ActiveMasterAbilityPtr.Get())
	{
		bActiveActionInBlendOut = true;
	}
}

void UCombatActionArbiterComponent::NotifyParrySucceeded()
{
	bParrySucceededThisAction = true;
	EnterCombatMode();
}

bool UCombatActionArbiterComponent::EnterPassiveReactionState(
	EDamageReactionType ReactionType,
	const FGameplayTag& IncomingAttackTag,
	AActor* InstigatorActor,
	float PostureDamageRatio,
	bool bSyncMirrorState)
{
	EnsureComponentsCached();
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return false;
	}

	// 1. 处决或转阶段锁定期间免疫外部打断
	if (ASC && (ASC->IsExecutionLocked() || ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition)))
	{
		return false;
	}

	// 2. 霸体 / 韧性保护下承受常规受击：不打断当前主动能力，分流至叠加受击反馈！
	if (ReactionType == EDamageReactionType::Hit && ASC &&
		(ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_SuperArmor) ||
		 ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_HyperArmor)))
	{
		++AdditiveReactionCount;
		OnAdditiveHitReactionRequested.Broadcast(IncomingAttackTag, InstigatorActor, PostureDamageRatio);
		return false;
	}

	// 3. 确定目标主态与原子清理
	EMasterCombatState NewPassiveState = EMasterCombatState::HitReact;
	switch (ReactionType)
	{
	case EDamageReactionType::Death:
		NewPassiveState = EMasterCombatState::Dead;
		break;
	case EDamageReactionType::KnockDown:
		NewPassiveState = EMasterCombatState::KnockDown;
		break;
	case EDamageReactionType::Stun:
	case EDamageReactionType::Block:
	case EDamageReactionType::HitBreak:
		NewPassiveState = EMasterCombatState::Stunned;
		break;
	case EDamageReactionType::Hit:
	default:
		NewPassiveState = EMasterCombatState::HitReact;
		break;
	}

	ComboContext.LastIncomingAttackTag = IncomingAttackTag;
	if (NewPassiveState == EMasterCombatState::HitReact)
	{
		++ComboContext.ConsecutiveHitCount;
		IdleSinceLastHitSeconds = 0.f;
	}
	else if (NewPassiveState == EMasterCombatState::Dead)
	{
		ComboContext.ResetAll();
	}

	ComboContext.ResetAttackCombo();
	EnsureStandingFromCrouch();
	CancelActiveCombatActionsForPreemption(true);

	if (ASC)
	{
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Status_Blocking, ReactionType == EDamageReactionType::Block);
	}
	SetMasterState(NewPassiveState, bSyncMirrorState);
	if (NewPassiveState != EMasterCombatState::Dead)
	{
		EnterCombatMode();
	}

	OnPassivePreempted.Broadcast(ReactionType, IncomingAttackTag);
	return true;
}

void UCombatActionArbiterComponent::ExitPassiveReactionState(EMasterCombatState ExpectedLeavingState)
{
	EnsureComponentsCached();
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return;
	}
	if (CurrentMasterState != ExpectedLeavingState &&
		!(ExpectedLeavingState == EMasterCombatState::Stunned && CurrentMasterState == EMasterCombatState::HitReact))
	{
		return;
	}

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Status_Blocking, false);
	}
	// 先通过权威 SetMasterState 退回 Idle（对称清理 State.Master.* 与 Stun/Knockdown 标签），
	// 再跑一次 Passive 栈以立刻结算处决结束后的延迟死亡（或回归真实地面/空中运动态）。
	SetMasterState(EMasterCombatState::Idle);
	if (!EvaluatePassiveTransitions(0.f))
	{
		SyncNeutralLocomotionState();
	}
}

bool UCombatActionArbiterComponent::RequestCombatAbilityByTag(
	const FGameplayTag& AbilityTag, EMasterCombatState DesiredMasterState)
{
	EnsureComponentsCached();
	if (IsHardControlledOrDead())
	{
		return false;
	}

	return TryActivateTaggedAbility(AbilityTag, DesiredMasterState, false);
}

void UCombatActionArbiterComponent::RequestDeferredDeath()
{
	EnsureComponentsCached();
	bDeathPending = true;
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
		!ASC || !ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred))
	{
		EvaluatePassiveTransitions(0.f);
	}
}

bool UCombatActionArbiterComponent::TryActivateTaggedAbility(
	const FGameplayTag& AbilityTag, EMasterCombatState ExpectedState, bool bCancelCurrentAction)
{
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	if (!ASC || !AbilityTag.IsValid())
	{
		return false;
	}

	if (bCancelCurrentAction && ActiveMasterAbilityHandle.IsValid())
	{
		// 在无阻塞切招时先取消旧主动能力，释放 FullBody 动画槽与标签。
		ASC->CancelAbilityHandle(ActiveMasterAbilityHandle);
		ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
		ActiveMasterAbilityPtr.Reset();
		if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
		{
			WindowComp->ForceCloseAllWindows(true);
		}
	}

	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(AbilityTag);
	const bool bActivated = ASC->TryActivateAbilitiesByTag(AbilityTags, true);
	if (bActivated)
	{
		bActiveActionInBlendOut = false;
		// 若能力本身在 ActivateAbility 中未手动上报，由仲裁器兜底收敛状态标签。
		if (CurrentMasterState != ExpectedState)
		{
			SetMasterState(ExpectedState);
		}
		ComboContext.CurrentActionTag = AbilityTag;
	}
	return bActivated;
}

AActor* UCombatActionArbiterComponent::FindCurrentExecutableTarget() const
{
	const UCombatTargetingComponent* Targeting = CachedTargetingComp.Get();
	AActor* LockedTarget = Targeting ? Targeting->GetCurrentTarget() : nullptr;
	if (!IsValid(LockedTarget))
	{
		return nullptr;
	}

	if (const UEscapeAbilitySystemComponent* TargetASC = LockedTarget->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		return TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable) ? LockedTarget : nullptr;
	}
	return nullptr;
}

bool UCombatActionArbiterComponent::TryExecuteExecutionRequest()
{
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	AActor* TargetActor = FindCurrentExecutableTarget();
	if (!ASC || !IsValid(TargetActor))
	{
		return false;
	}

	ASC->SetPendingExecutionTarget(TargetActor);
	const bool bNeedsCancel = IsInCombatActionState() && CurrentMasterState != EMasterCombatState::Execution;
	if (!TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_Execution, EMasterCombatState::Execution, bNeedsCancel))
	{
		ASC->SetPendingExecutionTarget(nullptr);
		return false;
	}
	return true;
}

bool UCombatActionArbiterComponent::TryExecuteDodgeOrRollRequest(bool bForceRoll)
{
	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround() || CharacterOwner->bPressedJump)
	{
		return false;
	}

	const bool bNeedsCancel = IsInCombatActionState() || CurrentMasterState == EMasterCombatState::HitReact;
	// HitReact 脱出取消状态机受击蒙太奇
	if (CurrentMasterState == EMasterCombatState::HitReact)
	{
		if (UStateMachineComponent* StateMachine = CachedStateMachineComp.Get())
		{
			StateMachine->ClearHitReaction();
		}
		if (ACharacter* MutableChar = CachedCharacter.Get())
		{
			MutableChar->StopAnimMontage();
		}
	}

	if (bForceRoll)
	{
		// RollAbility 本身会取消激活态的 DodgeAbility（或没有授予 Roll 时回退成普通 Dodge）。
		if (TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_Roll, EMasterCombatState::Dodging, bNeedsCancel && CurrentMasterState != EMasterCombatState::Dodging))
		{
			return true;
		}
	}

	return TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_Dodge, EMasterCombatState::Dodging, bNeedsCancel);
}

bool UCombatActionArbiterComponent::TryExecuteParryRequest()
{
	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround())
	{
		return false;
	}

	const bool bNeedsCancel = IsInCombatActionState();
	return TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_Parry, EMasterCombatState::Parrying, bNeedsCancel);
}

bool UCombatActionArbiterComponent::TryExecuteUseItemRequest()
{
	UInventoryComponent* Inventory = CachedInventoryComp.Get();
	if (!Inventory)
	{
		return false;
	}

	if (IsInCombatActionState() && CurrentMasterState != EMasterCombatState::UsingItem)
	{
		CancelActiveCombatActionsForPreemption(false);
	}
	Inventory->UseItem(GetOwnerSelectedSlotIndex());
	return true;
}

bool UCombatActionArbiterComponent::TryExecuteBuffRequest()
{
	const bool bNeedsCancel = IsInCombatActionState();
	return TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_Buff, EMasterCombatState::UsingItem, bNeedsCancel);
}

bool UCombatActionArbiterComponent::TryExecuteHeavyAttackRequest()
{
	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround() || CharacterOwner->bPressedJump)
	{
		return false;
	}

	const bool bHeldStance = CurrentMasterState == EMasterCombatState::Stance ||
		(CachedActionRequestComp.IsValid() && CachedActionRequestComp->IsActionHeld(ECombatActionRequest::Stance));
	ComboContext.bDerivedFromStance = bHeldStance;

	// 允许从 Stance/Attacking(Combo窗)/Dodging/Parrying 平滑派生重击
	const bool bNeedsCancel = IsInCombatActionState();
	const bool bActivated = TryActivateTaggedAbility(
		EscapeGameplayTags::Ability_Combat_PowerAttack, EMasterCombatState::Attacking, bNeedsCancel);
	if (!bActivated)
	{
		ComboContext.bDerivedFromStance = false;
	}
	return bActivated;
}

bool UCombatActionArbiterComponent::TryExecuteLightAttackRequest()
{
	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	if (!ASC || !Movement)
	{
		return false;
	}

	// 1. 空中起手自动转向跳劈
	if (Movement->IsFalling())
	{
		return TryActivateTaggedAbility(
			EscapeGameplayTags::Ability_Combat_AirAttack, EMasterCombatState::Attacking, false);
	}

	const bool bHeldStance = CurrentMasterState == EMasterCombatState::Stance ||
		(CachedActionRequestComp.IsValid() && CachedActionRequestComp->IsActionHeld(ECombatActionRequest::Stance));
	ComboContext.bDerivedFromStance = bHeldStance;

	// 2. 若玩家已在 LightCombo 内部，直接将意图递交连段推进器（保持能力实例连续）。
	if (CurrentMasterState == EMasterCombatState::Attacking &&
		ComboContext.CurrentActionTag == EscapeGameplayTags::Ability_Combat_LightCombo &&
		HasActiveMasterAbility())
	{
		ASC->HandleLightComboInput();
		return true;
	}

	// 3. 玩家常规起手走四段轻击；AI 宿主在无 LightCombo 能力时无缝路由到敌兵/Boss 攻击。
	const bool bNeedsCancel = IsInCombatActionState();
	if (TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_LightCombo, EMasterCombatState::Attacking, bNeedsCancel))
	{
		return true;
	}
	if (TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_EnemyMelee, EMasterCombatState::Attacking, bNeedsCancel))
	{
		return true;
	}
	if (TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_BossAttack, EMasterCombatState::Attacking, bNeedsCancel))
	{
		return true;
	}

	ComboContext.bDerivedFromStance = false;
	return false;
}

bool UCombatActionArbiterComponent::TryExecuteStanceEnterRequest()
{
	const ACharacter* CharacterOwner = CachedCharacter.Get();
	const UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround() || CharacterOwner->bPressedJump)
	{
		return false;
	}

	const bool bNeedsCancel = IsInCombatActionState() && CurrentMasterState != EMasterCombatState::Stance;
	return TryActivateTaggedAbility(EscapeGameplayTags::Ability_Combat_Stance, EMasterCombatState::Stance, bNeedsCancel);
}

bool UCombatActionArbiterComponent::TryExecuteJumpRequest()
{
	ACharacter* CharacterOwner = CachedCharacter.Get();
	UCharacterMovementComponent* Movement = CharacterOwner ? CharacterOwner->GetCharacterMovement() : nullptr;
	if (!CharacterOwner || !Movement || !Movement->IsMovingOnGround() || !CharacterOwner->CanJump())
	{
		return false;
	}

	// 处于非跳跃动作的 MoveCancel / BlendOut 收招窗口时允许起跳取消收招
	if (IsInCombatActionState())
	{
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get(); ASC && ActiveMasterAbilityHandle.IsValid())
		{
			ASC->CancelAbilityHandle(ActiveMasterAbilityHandle);
		}
		ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
		ActiveMasterAbilityPtr.Reset();
		if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
		{
			WindowComp->ForceCloseAllWindows(true);
		}
	}

	EnsureStandingFromCrouch();
	CharacterOwner->Jump();
	SetMasterState(EMasterCombatState::Jumping);
	return true;
}

bool UCombatActionArbiterComponent::TryExecuteMoveCancelRequest()
{
	if (!IsInCombatActionState())
	{
		return false;
	}

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get(); ASC && ActiveMasterAbilityHandle.IsValid())
	{
		ASC->CancelAbilityHandle(ActiveMasterAbilityHandle);
	}
	ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
	ActiveMasterAbilityPtr.Reset();
	if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
	{
		WindowComp->ForceCloseAllWindows(true);
	}
	SyncNeutralLocomotionState();
	return true;
}

bool UCombatActionArbiterComponent::HasActiveMasterAbility() const
{
	if (UGameplayAbility* ActiveAbility = ActiveMasterAbilityPtr.Get())
	{
		return ActiveAbility->IsActive();
	}
	const UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	if (ASC && ActiveMasterAbilityHandle.IsValid())
	{
		if (const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(ActiveMasterAbilityHandle))
		{
			return Spec->IsActive();
		}
	}
	return false;
}

void UCombatActionArbiterComponent::HandleASCAbilityEnded(const FAbilityEndedData& EndedData)
{
	const bool bMatchesHandle = ActiveMasterAbilityHandle.IsValid() &&
		EndedData.AbilitySpecHandle == ActiveMasterAbilityHandle;
	const bool bMatchesPtr = EndedData.AbilityThatEnded &&
		EndedData.AbilityThatEnded == ActiveMasterAbilityPtr.Get();
	if (!bMatchesHandle && !bMatchesPtr)
	{
		return;
	}

	ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
	ActiveMasterAbilityPtr.Reset();
	bActiveActionInBlendOut = false;
	bParrySucceededThisAction = false;

	if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
	{
		WindowComp->ForceCloseAllWindows(true);
	}

	// 只有当前处于主动动作态时才由结束回调收敛回中立；若已被被动抢占接管则保持被动状态。
	if (IsInCombatActionState() && !EvaluatePassiveTransitions(0.f))
	{
		SyncNeutralLocomotionState();
	}
}

int32 UCombatActionArbiterComponent::GetOwnerSelectedSlotIndex() const
{
	if (const AEscapeGameCharacter* EscapeChar = Cast<AEscapeGameCharacter>(CachedCharacter.Get()))
	{
		return EscapeChar->GetCurrentSelectedSlotIndex();
	}
	return 0;
}

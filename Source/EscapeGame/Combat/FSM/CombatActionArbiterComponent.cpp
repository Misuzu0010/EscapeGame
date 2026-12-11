#include "Combat/FSM/CombatActionArbiterComponent.h"

#include "Abilities/GameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Character/Components/SprintComponent.h"
#include "Character/EscapeGameCharacter.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/ItemDefinition.h"
#include "Templates/UnrealTemplate.h"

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

	/** 空中态禁止锁存二段起跳请求，杜绝滞空按键落地自动连跳。 */
	constexpr uint32 AirborneLatchMask =
		NeutralActionMask & ~CombatFSMHelpers::ToActionMask(ECombatActionRequest::Jump);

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
	// BeginPlay 时刷新一次组件缓存以吸收动态挂载组件，之后运行期不再每帧重扫。
	bOwnerComponentsCached = false;
	EnsureComponentsCached();
}

void UCombatActionArbiterComponent::EnsureComponentsCached()
{
	if (!bOwnerComponentsCached)
	{
		CacheOwnerComponents();
	}

	if (!CachedAttributeSet.IsValid())
	{
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
		{
			for (UAttributeSet* SpawnedSet : ASC->GetSpawnedAttributes())
			{
				if (UEscapeAttributeSet* EscapeAttrSet = Cast<UEscapeAttributeSet>(SpawnedSet))
				{
					CachedAttributeSet = EscapeAttrSet;
					EscapeAttrSet->OnDeathRequested.AddUniqueDynamic(this, &UCombatActionArbiterComponent::RequestDeferredDeath);
					break;
				}
			}
		}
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
	}
}

void UCombatActionArbiterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEscapeAttributeSet* Attributes = CachedAttributeSet.Get())
	{
		Attributes->OnDeathRequested.RemoveDynamic(this, &UCombatActionArbiterComponent::RequestDeferredDeath);
		CachedAttributeSet.Reset();
	}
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

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		if (!AbilityEndedDelegateHandle.IsValid())
		{
			AbilityEndedDelegateHandle = ASC->OnAbilityEnded.AddUObject(
				this, &UCombatActionArbiterComponent::HandleASCAbilityEnded);
		}
		// 仲裁器作为死亡状态权威中枢，直接订阅宿主属性集死亡广播，不依赖各角色子类 BeginPlay 手工转发。
		for (UAttributeSet* SpawnedSet : ASC->GetSpawnedAttributes())
		{
			if (UEscapeAttributeSet* EscapeAttrSet = Cast<UEscapeAttributeSet>(SpawnedSet))
			{
				CachedAttributeSet = EscapeAttrSet;
				EscapeAttrSet->OnDeathRequested.AddUniqueDynamic(this, &UCombatActionArbiterComponent::RequestDeferredDeath);
				break;
			}
		}
	}

	bOwnerComponentsCached = true;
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
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Lock_DeathDeferred, false);
		SetUniqueLooseTag(ASC, EscapeGameplayTags::State_Lock_PhaseTransition, false);
		bMasterTagInitialized = true;
		// 统一由 GAS 清理 GE_Dead、被动反应能力、移动输入锁、MOVE_Walking 与架势阈值重臂。
		ASC->ResetPassiveReactionsForRespawn();
	}

	CurrentMasterState = EMasterCombatState::Idle;
	SetComponentTickEnabled(true);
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
	auto IsWindowOpen = [WindowComp](const FGameplayTag& Tag) -> bool
	{
		return WindowComp && WindowComp->IsWindowOpen(Tag);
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
		OutLatchMask = bIsAirborne ? AirborneLatchMask : NeutralActionMask;
		// 空中仅允许触发跳劈；非跳跃动作仍可短时预输入，但滞空期禁止锁存二次起跳。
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
		OutLatchMask = bIsAirborne ? AirborneLatchMask : NeutralActionMask;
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
			if (ComboContext.CurrentActionTag == EscapeGameplayTags::Ability_Combat_LightCombo &&
				CachedASC.IsValid() &&
				CachedASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) &&
				CachedASC->CanStartPowerAttack())
			{
				OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack);
			}
		}
		if (IsWindowOpen(EscapeGameplayTags::Window_Combat_Combo))
		{
			OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance);
		}
		if (IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel))
		{
			// MoveCancel 属于后摇收招全放开阶段，权限严格高于 DodgeCancel，同时放行回避/弹反/架势/轻重击与移动。
			OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Execution) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Parry) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Stance) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::LightAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::HeavyAttack) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::UseItem) |
				CombatFSMHelpers::ToActionMask(ECombatActionRequest::Buff);
			const AEscapeGameCharacter* EscapeChar = Cast<AEscapeGameCharacter>(OwnerChar);
			if (!EscapeChar || EscapeChar->bAllowJumpCancelAttackRecovery)
			{
				OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::Jump);
			}
		}
		return;

	case EMasterCombatState::Dodging:
		OutLatchMask = NeutralActionMask | CombatFSMHelpers::ToActionMask(ECombatActionRequest::MoveCancel);
		if (ComboContext.CurrentActionTag == EscapeGameplayTags::Ability_Combat_Dodge)
		{
			// 单次闪避期间允许直接按翻滚键或连按闪避键升格为八向翻滚（进入翻滚本体后不再自取消刷键）。
			OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::Roll);
			if (bUpgradeChainedDodgeToRoll)
			{
				OutEmitMask |= CombatFSMHelpers::ToActionMask(ECombatActionRequest::Dodge);
			}
		}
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
		if (ASC)
		{
			ASC->RequestDeathReaction(false);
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
		// 松开 L2 退出架势（先清空活跃句柄并开启过渡守卫，避免 CancelAbilities 回调重入重复收敛）
		TGuardValue<bool> ExitGuard(bInAtomicAbilityTransition, true);
		ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
		ActiveMasterAbilityPtr.Reset();
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
		{
			FGameplayTagContainer StanceTags;
			StanceTags.AddTag(EscapeGameplayTags::Ability_Combat_Stance);
			ASC->CancelAbilities(&StanceTags);
		}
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
	// 1. 处决（显式请求；失败时不短路同帧其余动作请求，仅在真正激活成功时消费并结束本帧仲裁）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::Execution))
	{
		if (TryExecuteExecutionRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::Execution);
			return;
		}
		ActionRequest->RejectRequest(ECombatActionRequest::Execution, EActionRejectReason::ResourceOrStateBlocked);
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

	// 6. 轻击（R1：仅触发跳劈/架势轻击/地面轻连段；处决严格由独立 F 键触发，避免轻击误触）
	if (ActionRequest->HasActiveRequest(ECombatActionRequest::LightAttack))
	{
		if (TryExecuteLightAttackRequest())
		{
			ActionRequest->ConsumeRequest(ECombatActionRequest::LightAttack);
			return;
		}
		const bool bWaitingForAttackWindow =
			CurrentMasterState == EMasterCombatState::Attacking && HasActiveMasterAbility();
		ActionRequest->RejectRequest(
			ECombatActionRequest::LightAttack,
			bWaitingForAttackWindow ? EActionRejectReason::TimingNotReady : EActionRejectReason::ResourceOrStateBlocked);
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

void UCombatActionArbiterComponent::SetMasterState(EMasterCombatState NewState)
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
	}

	CurrentMasterState = NewState;

	if (NewState == EMasterCombatState::Dead)
	{
		// 死亡终态关闭每帧无意义轮询，在 ResetForRespawn 时恢复。
		SetComponentTickEnabled(false);
	}

	if (IsNeutralLocomotionState())
	{
		bActiveActionInBlendOut = false;
		bParrySucceededThisAction = false;
		if (!ComboContext.bKeepComboAcrossState)
		{
			ComboContext.ResetAttackCombo();
		}
	}

	OnMasterStateChanged.Broadcast(NewState, OldState);
}

void UCombatActionArbiterComponent::CancelActiveCombatActionsForPreemption(bool bClearBuffers)
{
	// 先置空主干引用再取消能力，防止 CancelAbilities 同步触发 HandleASCAbilityEnded 产生二次收敛。
	TGuardValue<bool> CancelGuard(bInAtomicAbilityTransition, true);
	ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
	ActiveMasterAbilityPtr.Reset();
	bActiveActionInBlendOut = false;
	bParrySucceededThisAction = false;

	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		FGameplayTagContainer CancelTags;
		CancelTags.AddTag(EscapeGameplayTags::Ability_Combat);
		ASC->CancelAbilities(&CancelTags);
	}

	if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
	{
		// 窗口关闭后统一单次调用 AttackRuntime->EndAllAttacks()，避免重复扫尾。
		WindowComp->ForceCloseAllWindows(false);
	}
	if (UEscapeAttackRuntimeComponent* AttackRuntime = CachedAttackRuntimeComp.Get())
	{
		AttackRuntime->EndAllAttacks();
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
	bool bTriggerPassiveAbility)
{
	EnsureComponentsCached();
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return false;
	}

	// 1. 先映射目标被动主态，再按严格单调优先级表判定抢占合法性。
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

	// 2. 延迟死亡锁拦截提前死亡；处决或转阶段锁定期间免疫常规被动打断。
	if (NewPassiveState == EMasterCombatState::Dead && ASC &&
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_DeathDeferred))
	{
		bDeathPending = true;
		return false;
	}
	if (NewPassiveState != EMasterCombatState::Dead && ASC &&
		(ASC->IsExecutionLocked() || ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition)))
	{
		return false;
	}

	// 3. 被动单调优先级守卫：Dead(4) > Execution(3) > KnockDown(2) > Stunned(1) > HitReact(0)。
	// 严禁低等级 Hit 降级覆盖 KnockDown/Stunned 导致硬控标签被剥离，也不重入覆写同等级硬控。
	const int32 CurrentPriority = CombatFSMHelpers::GetPassiveReactionPriority(CurrentMasterState);
	const int32 IncomingPriority = CombatFSMHelpers::GetPassiveReactionPriority(NewPassiveState);
	if (CurrentPriority >= 0)
	{
		if (IncomingPriority < CurrentPriority)
		{
			return false;
		}
		if (IncomingPriority == CurrentPriority && CurrentMasterState != EMasterCombatState::HitReact)
		{
			return false;
		}
	}

	// 4. 霸体 / 韧性保护（或 Boss 常驻基础韧性）下承受常规受击：不打断当前主动能力或 AI 选招，分流至叠加受击反馈。
	if (ReactionType == EDamageReactionType::Hit &&
		(bRouteNormalHitToAdditiveReaction ||
		 (ASC && (ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_SuperArmor) ||
				  ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_HyperArmor)))))
	{
		++AdditiveReactionCount;
		OnAdditiveHitReactionRequested.Broadcast(IncomingAttackTag, InstigatorActor, PostureDamageRatio);
		return false;
	}

	ComboContext.LastIncomingAttackTag = IncomingAttackTag;
	if (NewPassiveState == EMasterCombatState::HitReact)
	{
		++ComboContext.ConsecutiveHitCount;
		IdleSinceLastHitSeconds = 0.f;
	}
	else if (NewPassiveState == EMasterCombatState::Dead)
	{
		bDeathPending = false;
		ComboContext.ResetAll();
	}

	ComboContext.ResetAttackCombo();
	EnsureStandingFromCrouch();
	CancelActiveCombatActionsForPreemption(true);

	SetMasterState(NewPassiveState);
	if (bTriggerPassiveAbility && ASC)
	{
		// 当由外部/单元测试直接调用 EnterPassiveReactionState 时，统一经 GAS 被动能力授予对应 Debuff/Dead 标签。
		ASC->TriggerPassiveReactionAbilityFromArbiter(ReactionType);
	}
	if (NewPassiveState != EMasterCombatState::Dead)
	{
		EnterCombatMode();
	}

	OnPassivePreempted.Broadcast(ReactionType, IncomingAttackTag);
	return true;
}

bool UCombatActionArbiterComponent::EnterExecutionVictimState(AActor* InstigatorActor)
{
	EnsureComponentsCached();
	UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return false;
	}
	if (ASC && (ASC->IsExecutionLocked() || ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Lock_PhaseTransition)))
	{
		return false;
	}

	const int32 CurrentPriority = CombatFSMHelpers::GetPassiveReactionPriority(CurrentMasterState);
	const int32 ExecutionPriority = CombatFSMHelpers::GetPassiveReactionPriority(EMasterCombatState::Execution);
	if (CurrentPriority >= ExecutionPriority)
	{
		return false;
	}

	ComboContext.LastIncomingAttackTag = EscapeGameplayTags::Ability_Combat_Execution;
	ComboContext.ResetAttackCombo();
	EnsureStandingFromCrouch();
	CancelActiveCombatActionsForPreemption(true);
	if (ASC)
	{
		ASC->CancelPassiveReactionAbilities();
	}
	SetMasterState(EMasterCombatState::Execution);
	EnterCombatMode();
	OnPassivePreempted.Broadcast(EDamageReactionType::Stun, EscapeGameplayTags::Ability_Combat_Execution);
	return true;
}

void UCombatActionArbiterComponent::ExitPassiveReactionState(EMasterCombatState ExpectedLeavingState)
{
	EnsureComponentsCached();
	if (CurrentMasterState == EMasterCombatState::Dead || CurrentMasterState != ExpectedLeavingState)
	{
		return;
	}

	// 若由外部/测试直接提前调用退出，同步取消尚未自然结束的 GAS 被动能力以对称剥离 Debuff 标签与移动锁。
	if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
	{
		FGameplayTagContainer LeavingAbilityTags;
		if (ExpectedLeavingState == EMasterCombatState::HitReact)
		{
			LeavingAbilityTags.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);
		}
		else if (ExpectedLeavingState == EMasterCombatState::Stunned)
		{
			LeavingAbilityTags.AddTag(EscapeGameplayTags::Ability_Reaction_Stun);
			LeavingAbilityTags.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);
		}
		else if (ExpectedLeavingState == EMasterCombatState::KnockDown)
		{
			LeavingAbilityTags.AddTag(EscapeGameplayTags::Ability_Reaction_KnockDown);
		}
		if (!LeavingAbilityTags.IsEmpty())
		{
			ASC->CancelAbilities(&LeavingAbilityTags);
		}
	}
	// 退回 Idle 后再跑一次 Passive 栈以立刻结算处决结束后的延迟死亡（或回归真实地面/空中运动态）。
	SetMasterState(EMasterCombatState::Idle);
	if (!EvaluatePassiveTransitions(0.f))
	{
		SyncNeutralLocomotionState();
	}
}

void UCombatActionArbiterComponent::EvaluatePendingPassiveTransitions()
{
	EnsureComponentsCached();
	if (!EvaluatePassiveTransitions(0.f) && !IsInCombatActionState() && !IsHardControlledOrDead())
	{
		SyncNeutralLocomotionState();
	}
}

void UCombatActionArbiterComponent::GetPrecheckIgnoredTags(
	FGameplayTagContainer& OutIgnoredOwnedTags,
	FGameplayTagContainer& OutIgnoredBlockedAbilityTags) const
{
	if (!IsInCombatActionState() ||
		CurrentMasterState == EMasterCombatState::Execution ||
		CurrentMasterState == EMasterCombatState::Interacting)
	{
		return;
	}

	// 优先读取当前活跃主干能力的实际 ActivationOwnedTags / BlockAbilitiesWithTag，做到精确忽略待取消动作。
	const UGameplayAbility* ActiveAbility = ActiveMasterAbilityPtr.Get();
	if (!ActiveAbility)
	{
		if (const UEscapeAbilitySystemComponent* ASC = CachedASC.Get(); ASC && ActiveMasterAbilityHandle.IsValid())
		{
			if (const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(ActiveMasterAbilityHandle))
			{
				ActiveAbility = Spec->GetPrimaryInstance() ? Spec->GetPrimaryInstance() : Spec->Ability.Get();
			}
		}
	}

	if (const UEscapeGameplayAbility* EscapeAbility = Cast<UEscapeGameplayAbility>(ActiveAbility))
	{
		OutIgnoredOwnedTags.AppendTags(EscapeAbility->GetActivationOwnedTagsForArbiter());
		// 仅在当前动作进入 BlendOut 或 MoveCancel 收招尾段时才解除其 BlockAbilitiesWithTag，
		// 防止重击活跃前摇/挥砍期被轻击绕过 BlockAbilitiesWithTag 抢占。
		const bool bInRecoveryCancel = bActiveActionInBlendOut ||
			(CachedWindowComp.IsValid() && CachedWindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel));
		if (bInRecoveryCancel)
		{
			OutIgnoredBlockedAbilityTags.AppendTags(EscapeAbility->GetBlockAbilitiesWithTagForArbiter());
		}
		return;
	}

	// 若主态由外部通知写入而无具体 Ability 指针，仅忽略对应同层主动动作状态标签。
	switch (CurrentMasterState)
	{
	case EMasterCombatState::Stance:
		OutIgnoredOwnedTags.AddTag(EscapeGameplayTags::Action_State_Stance);
		break;
	case EMasterCombatState::Attacking:
		OutIgnoredOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
		break;
	case EMasterCombatState::Dodging:
		OutIgnoredOwnedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
		OutIgnoredOwnedTags.AddTag(EscapeGameplayTags::Action_State_Rolling);
		break;
	case EMasterCombatState::Parrying:
		OutIgnoredOwnedTags.AddTag(EscapeGameplayTags::Action_State_Parrying);
		break;
	case EMasterCombatState::UsingItem:
		OutIgnoredOwnedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
		break;
	default:
		break;
	}
}

bool UCombatActionArbiterComponent::CanActivateCombatAbilityByTag(const FGameplayTag& AbilityTag) const
{
	const UEscapeAbilitySystemComponent* ASC = CachedASC.Get();
	if (!ASC)
	{
		if (const AActor* Owner = GetOwner())
		{
			ASC = Owner->FindComponentByClass<UEscapeAbilitySystemComponent>();
		}
	}
	if (!ASC || !AbilityTag.IsValid() || !ASC->AbilityActorInfo.IsValid())
	{
		return false;
	}
	if (ASC->GetUserAbilityActivationInhibited() || ASC->IsExecutionLocked())
	{
		return false;
	}

	const bool bCanIgnoreCancellableActionTags =
		IsInCombatActionState() &&
		CurrentMasterState != EMasterCombatState::Execution &&
		CurrentMasterState != EMasterCombatState::Interacting;
	TGuardValue<bool> PrecheckGuard(bEvaluatingTransitionPrecheck, bCanIgnoreCancellableActionTags);

	const FGameplayAbilityActorInfo* ActorInfo = ASC->AbilityActorInfo.Get();
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (!Spec.Ability || !Spec.Ability->GetAssetTags().HasTag(AbilityTag))
		{
			continue;
		}
		if (ASC->IsAbilityInputBlocked(Spec.InputID))
		{
			continue;
		}
		const UGameplayAbility* Ability = Spec.GetPrimaryInstance() ? Spec.GetPrimaryInstance() : Spec.Ability.Get();
		if (!Ability)
		{
			continue;
		}
		if (Ability->CanActivateAbility(Spec.Handle, ActorInfo))
		{
			return true;
		}
	}
	return false;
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
	if (CurrentMasterState == EMasterCombatState::Dead)
	{
		return;
	}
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

	// Phase 1（原子预检）：先校验目标能力已授予且满足资源/目标/非同层可取消动作硬前置，不通过直接拒绝且不误断当前招式。
	if (!CanActivateCombatAbilityByTag(AbilityTag))
	{
		return false;
	}

	// Phase 2（原子过渡）：在 CancelAbilityHandle 前先清空活跃主干引用并开启过渡守卫，
	// 屏蔽旧能力结束回调触发伪 Idle 与 ResetAttackCombo() 抹除刚置位的 bDerivedFromStance。
	TGuardValue<bool> TransitionGuard(bInAtomicAbilityTransition, true);
	TransitionTargetAbilityTag = AbilityTag;
	bTransitionNewAbilityCancelled = false;

	bool bCancelledOldAction = false;
	if (bCancelCurrentAction && ActiveMasterAbilityHandle.IsValid())
	{
		const FGameplayAbilitySpecHandle OldHandle = ActiveMasterAbilityHandle;
		ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
		ActiveMasterAbilityPtr.Reset();
		bActiveActionInBlendOut = false;
		bParrySucceededThisAction = false;

		ASC->CancelAbilityHandle(OldHandle);
		if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
		{
			WindowComp->ForceCloseAllWindows(true);
		}
		bCancelledOldAction = true;
	}

	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(AbilityTag);
	const bool bActivated = ASC->TryActivateAbilitiesByTag(AbilityTags, true);
	TransitionTargetAbilityTag = FGameplayTag::EmptyTag;

	if (bActivated)
	{
		// 激活成功后兜底从 ASC 反查活跃 Spec 绑定句柄，避免能力未手动上报时主态与句柄脱节。
		if (!ActiveMasterAbilityHandle.IsValid() || !HasActiveMasterAbility())
		{
			for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
			{
				if (Spec.IsActive() && Spec.Ability && Spec.Ability->GetAssetTags().HasTag(AbilityTag))
				{
					ActiveMasterAbilityHandle = Spec.Handle;
					ActiveMasterAbilityPtr = Spec.GetPrimaryInstance() ? Spec.GetPrimaryInstance() : Spec.Ability.Get();
					break;
				}
			}
		}

		// 仅当目标能力确为 Active 时兜底写入 ExpectedState；若能力在 ActivateAbility 内同步自取消则不伪造主态。
		if (HasActiveMasterAbility())
		{
			bActiveActionInBlendOut = false;
			if (CurrentMasterState != ExpectedState)
			{
				SetMasterState(ExpectedState);
			}
			ComboContext.CurrentActionTag = AbilityTag;
			return true;
		}

		if (bCancelledOldAction && IsInCombatActionState() && CurrentMasterState != EMasterCombatState::Interacting)
		{
			SyncNeutralLocomotionState();
		}
		return !bTransitionNewAbilityCancelled;
	}

	if (bCancelledOldAction && IsInCombatActionState() && CurrentMasterState != EMasterCombatState::Interacting && !HasActiveMasterAbility())
	{
		SyncNeutralLocomotionState();
	}
	return false;
}

AActor* UCombatActionArbiterComponent::FindCurrentExecutableTarget() const
{
	const AActor* OwnerActor = GetOwner();
	const UEscapeAbilitySystemComponent* SelfASC = CachedASC.Get();
	if (!IsValid(OwnerActor))
	{
		return nullptr;
	}

	// 读取宿主已授予的处决能力实例（或 CDO），统一复用 CanExecuteTargetFromActor 门禁避免距离/角度不一致。
	const UEscapeExecutionAbility* ExecutionAbility = nullptr;
	if (SelfASC)
	{
		for (const FGameplayAbilitySpec& Spec : SelfASC->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_Execution))
			{
				const UGameplayAbility* Instance = Spec.GetPrimaryInstance() ? Spec.GetPrimaryInstance() : Spec.Ability.Get();
				ExecutionAbility = Cast<UEscapeExecutionAbility>(Instance);
				break;
			}
		}
	}

	auto IsCandidateExecutable = [OwnerActor, ExecutionAbility](AActor* Candidate) -> bool
	{
		if (!IsValid(Candidate) || Candidate == OwnerActor)
		{
			return false;
		}
		const UEscapeAbilitySystemComponent* TargetASC = Candidate->FindComponentByClass<UEscapeAbilitySystemComponent>();
		if (!TargetASC || !TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable) ||
			TargetASC->IsExecutionLocked())
		{
			return false;
		}
		if (ExecutionAbility)
		{
			return ExecutionAbility->CanExecuteTargetFromActor(OwnerActor, Candidate);
		}
		return !TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead) &&
			!TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible);
	};

	// 1. 优先检查当前锁定目标；若已锁定但在处决距离外，绝不吞掉普通轻击，顺延检查近身可执行目标。
	const UCombatTargetingComponent* Targeting = CachedTargetingComp.Get();
	AActor* LockedTarget = Targeting ? Targeting->GetCurrentTarget() : nullptr;
	if (IsCandidateExecutable(LockedTarget))
	{
		return LockedTarget;
	}

	// 2. 无锁定时（或锁定目标不在处决条件内）自动检索前方近身范围内带 State.Status.Executable 的最近有效目标。
	const UWorld* World = OwnerActor->GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const float BaseRange = ExecutionAbility ? FMath::Max(0.f, ExecutionAbility->MaxExecutionDistance) : 180.f;
	const float SearchRadius = BaseRange + 260.f;
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FindExecutableTarget), false, OwnerActor);
	const bool bHasOverlaps = World->OverlapMultiByChannel(
		Overlaps,
		OwnerActor->GetActorLocation(),
		FQuat::Identity,
		ECC_Pawn,
		FCollisionShape::MakeSphere(SearchRadius),
		QueryParams);
	if (!bHasOverlaps)
	{
		return nullptr;
	}

	const FVector OwnerLoc = OwnerActor->GetActorLocation();
	const FVector OwnerForward2D = OwnerActor->GetActorForwardVector().GetSafeNormal2D();
	const ACharacter* OwnerChar = Cast<ACharacter>(OwnerActor);
	const float OwnerRadius = (OwnerChar && OwnerChar->GetCapsuleComponent())
		? OwnerChar->GetCapsuleComponent()->GetScaledCapsuleRadius()
		: 0.f;

	AActor* BestCandidate = nullptr;
	float BestSurfaceDistance = TNumericLimits<float>::Max();
	float BestForwardDot = -2.f;
	TSet<const AActor*> CheckedActors;

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!IsValid(Candidate) || CheckedActors.Contains(Candidate))
		{
			continue;
		}
		CheckedActors.Add(Candidate);

		if (!IsCandidateExecutable(Candidate))
		{
			continue;
		}

		const ACharacter* CandidateChar = Cast<ACharacter>(Candidate);
		const float CandidateRadius = (CandidateChar && CandidateChar->GetCapsuleComponent())
			? CandidateChar->GetCapsuleComponent()->GetScaledCapsuleRadius()
			: 0.f;
		const FVector ToCandidate2D(Candidate->GetActorLocation().X - OwnerLoc.X, Candidate->GetActorLocation().Y - OwnerLoc.Y, 0.f);
		const float Dist2D = ToCandidate2D.Size();
		const float SurfaceDist = FMath::Max(0.f, Dist2D - OwnerRadius - CandidateRadius);
		const float ForwardDot = (Dist2D > KINDA_SMALL_NUMBER && !OwnerForward2D.IsNearlyZero())
			? FVector::DotProduct(OwnerForward2D, ToCandidate2D / Dist2D)
			: 1.f;

		if (SurfaceDist < BestSurfaceDistance - 5.f ||
			(FMath::Abs(SurfaceDist - BestSurfaceDistance) <= 5.f && ForwardDot > BestForwardDot))
		{
			BestCandidate = Candidate;
			BestSurfaceDistance = SurfaceDist;
			BestForwardDot = ForwardDot;
		}
	}

	return BestCandidate;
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

	const bool bWasHitReact = (CurrentMasterState == EMasterCombatState::HitReact);
	const bool bNeedsCancel = IsInCombatActionState();
	bool bActivated = false;

	if (bForceRoll)
	{
		// 当前处于单次闪避升格翻滚时，交由 RollAbility 支付耐力后自行替换 Dodge（耐力不足不误断原闪避）；
		// 若是从攻击/弹反/翻滚尾段 MoveCancel 发起新翻滚，则由两阶段原子切招先结束旧动作。
		const bool bUpgradingActiveDodge =
			CurrentMasterState == EMasterCombatState::Dodging &&
			ComboContext.CurrentActionTag == EscapeGameplayTags::Ability_Combat_Dodge;
		bActivated = TryActivateTaggedAbility(
			EscapeGameplayTags::Ability_Combat_Roll,
			EMasterCombatState::Dodging,
			bNeedsCancel && !bUpgradingActiveDodge);

		// 若宿主已授予 Roll 能力但前置校验失败（如耐力不足），直接失败且不静默降级为普通闪避。
		if (!bActivated)
		{
			bool bHasRollAbility = false;
			if (const UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
			{
				for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
				{
					if (Spec.Ability && Spec.Ability->GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_Roll))
					{
						bHasRollAbility = true;
						break;
					}
				}
			}
			if (bHasRollAbility || bUpgradingActiveDodge)
			{
				return false;
			}
		}
	}

	if (!bActivated)
	{
		bActivated = TryActivateTaggedAbility(
			EscapeGameplayTags::Ability_Combat_Dodge,
			EMasterCombatState::Dodging,
			bNeedsCancel);
	}

	// 仅在闪避/翻滚真正激活成功后才经 GAS 取消受击硬直能力，自动清理受击标签/计时器/移动输入锁。
	if (bActivated && bWasHitReact)
	{
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get())
		{
			ASC->CancelPassiveHitReactAbility();
		}
	}
	return bActivated;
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

	const int32 SlotIndex = GetOwnerSelectedSlotIndex();
	if (!Inventory->Items.IsValidIndex(SlotIndex))
	{
		return false;
	}

	const FItemStack& Stack = Inventory->Items[SlotIndex];
	UItemDefinition* ItemLogic = Stack.ItemData.ItemLogic;
	if (Stack.Count <= 0 || Stack.ItemData.ID.IsNone() || !IsValid(ItemLogic) || !ItemLogic->CanUse(GetOwner()))
	{
		return false;
	}

	if (Stack.ItemData.ItemType == EItemType::Consumable)
	{
		// 消耗品需先校验未预留库存与喝药能力前置，不通过直接返回 false 绝不误断当前招式。
		if (Inventory->GetDiscardableCount(SlotIndex) <= 0 ||
			!CanActivateCombatAbilityByTag(EscapeGameplayTags::Ability_Combat_DrinkPotion))
		{
			return false;
		}
		if (IsInCombatActionState() && CurrentMasterState != EMasterCombatState::UsingItem)
		{
			CancelActiveCombatActionsForPreemption(false);
		}
		return Inventory->StartConsumableUse(SlotIndex);
	}

	if (IsInCombatActionState() && CurrentMasterState != EMasterCombatState::UsingItem)
	{
		CancelActiveCombatActionsForPreemption(false);
	}
	Inventory->UseItem(SlotIndex);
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

	const bool bCanCancelFromRecovery = bActiveActionInBlendOut ||
		(CachedWindowComp.IsValid() && CachedWindowComp->IsWindowOpen(EscapeGameplayTags::Window_Combat_MoveCancel));

	// 1.5. 重击活跃期严禁被轻击抢占；仅进入 MoveCancel 或 BlendOut 收招尾段后允许轻击衔接起手。
	if (CurrentMasterState == EMasterCombatState::Attacking &&
		ComboContext.CurrentActionTag == EscapeGameplayTags::Ability_Combat_PowerAttack &&
		HasActiveMasterAbility() &&
		!bCanCancelFromRecovery)
	{
		ComboContext.bDerivedFromStance = false;
		return false;
	}

	// 2. 若玩家已在 LightCombo 内部，优先递交连段推进器；窗口未开且未到收招取消窗时返回 false 保留预输入。
	if (CurrentMasterState == EMasterCombatState::Attacking &&
		ComboContext.CurrentActionTag == EscapeGameplayTags::Ability_Combat_LightCombo &&
		HasActiveMasterAbility())
	{
		if (ASC->HandleLightComboInput())
		{
			return true;
		}
		if (!bCanCancelFromRecovery)
		{
			ComboContext.bDerivedFromStance = false;
			return false;
		}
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
		TGuardValue<bool> CancelGuard(bInAtomicAbilityTransition, true);
		const FGameplayAbilitySpecHandle OldHandle = ActiveMasterAbilityHandle;
		ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
		ActiveMasterAbilityPtr.Reset();
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get(); ASC && OldHandle.IsValid())
		{
			ASC->CancelAbilityHandle(OldHandle);
		}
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

	{
		TGuardValue<bool> CancelGuard(bInAtomicAbilityTransition, true);
		const FGameplayAbilitySpecHandle OldHandle = ActiveMasterAbilityHandle;
		ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
		ActiveMasterAbilityPtr.Reset();
		if (UEscapeAbilitySystemComponent* ASC = CachedASC.Get(); ASC && OldHandle.IsValid())
		{
			ASC->CancelAbilityHandle(OldHandle);
		}
		if (UCombatWindowComponent* WindowComp = CachedWindowComp.Get())
		{
			WindowComp->ForceCloseAllWindows(true);
		}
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

	if (bInAtomicAbilityTransition)
	{
		if (EndedData.AbilityThatEnded && TransitionTargetAbilityTag.IsValid() &&
			EndedData.AbilityThatEnded->GetAssetTags().HasTag(TransitionTargetAbilityTag))
		{
			bTransitionNewAbilityCancelled = bTransitionNewAbilityCancelled || EndedData.bWasCancelled;
		}
		if (bMatchesHandle || bMatchesPtr)
		{
			ActiveMasterAbilityHandle = FGameplayAbilitySpecHandle();
			ActiveMasterAbilityPtr.Reset();
		}
		// 原子切招期间严格屏蔽旧能力结束导致的伪 Idle 转换与连段/架势上下文清空。
		return;
	}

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

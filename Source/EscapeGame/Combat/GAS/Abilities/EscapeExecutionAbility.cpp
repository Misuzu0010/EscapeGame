#include "Combat/GAS/Abilities/EscapeExecutionAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BrainComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	UEscapeAbilitySystemComponent* GetExecutionASC(AActor* Actor)
	{
		const IAbilitySystemInterface* Interface = Cast<IAbilitySystemInterface>(Actor);
		return Interface ? Cast<UEscapeAbilitySystemComponent>(Interface->GetAbilitySystemComponent()) : nullptr;
	}

	bool IsExecutionParticipantAlive(const UEscapeAbilitySystemComponent* ASC)
	{
		const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
		return Attributes && Attributes->GetHealth() > 0.f &&
			!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead);
	}
}

UEscapeExecutionAbility::UEscapeExecutionAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Combat_Execution);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Invincible);
}

void UEscapeExecutionAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bEndingExecution = false;
	bResolvingHit = bCancelAfterHit = false;
	bPlaybackReady = bPendingHit = bHitProcessed = bDamageCommitted = false;
	bPlayerCompleted = bTargetCompleted = false;
	TargetMontageInstanceId = INDEX_NONE;
	ExecutionTarget = ResolveExecutionTarget(TriggerEventData);
	ACharacter* Player = Cast<ACharacter>(GetEscapeAvatarActor());
	ACharacter* Target = Cast<ACharacter>(ExecutionTarget);
	UEscapeAbilitySystemComponent* SelfASC = GetEscapeAbilitySystemComponent();
	UEscapeAbilitySystemComponent* TargetASC = GetExecutionASC(Target);
	if (!ActorInfo || !Player || !Target || !IsExecutionParticipantAlive(SelfASC) ||
		!IsExecutionTargetValid(Target, true) || SelfASC->IsExecutionLocked() || TargetASC->IsExecutionLocked())
	{
		CancelExecution();
		return;
	}

	PlayerMontage = ExecutionMontage.LoadSynchronous();
	TargetMontage = TargetExecutionMontage.LoadSynchronous();
	UAnimInstance* PlayerAnim = Player->GetMesh()->GetAnimInstance();
	UAnimInstance* TargetAnim = Target->GetMesh()->GetAnimInstance();
	if (!PlayerMontage || !TargetMontage || PlayerMontage->GetPlayLength() <= 0.f ||
		TargetMontage->GetPlayLength() <= 0.f || !PlayerAnim || !TargetAnim || ActorInfo->GetAnimInstance() != PlayerAnim ||
		!IsExecutionTargetValid(Target, true))
	{
		UE_LOG(LogTemp, Warning, TEXT("Execution 失败：双方处决 Montage、AnimInstance 或目标无效。"));
		CancelExecution();
		return;
	}

	// 先让目标经 TargetArbiter 进入受控 Execution 态，再加挂双方 TryReserveExecution 锁，
	// 避免先上锁导致 TargetArbiter 拒绝进入受控态；若进入失败则不占用任何锁。
	PlayerState.Arbiter = Player->FindComponentByClass<UCombatActionArbiterComponent>();
	TargetState.Arbiter = Target->FindComponentByClass<UCombatActionArbiterComponent>();
	if (UCombatActionArbiterComponent* TargetArbiter = TargetState.Arbiter.Get())
	{
		if (!TargetArbiter->EnterExecutionVictimState(Player))
		{
			CancelExecution();
			return;
		}
		TargetState.bEnteredArbiterExecutionState = true;
	}

	// 再占用两端并取消其他战斗能力，避免取消回调重入开启新的攻击或处决。
	if (!SelfASC->TryReserveExecution(this))
	{
		CancelExecution();
		return;
	}
	PlayerState.ASC = SelfASC;
	if (!TargetASC->TryReserveExecution(this))
	{
		CancelExecution();
		return;
	}
	TargetState.ASC = TargetASC;
	LockParticipant(PlayerState, Player);
	LockParticipant(TargetState, Target);
	FGameplayTagContainer CombatTags;
	CombatTags.AddTag(EscapeGameplayTags::Ability_Combat);
	SelfASC->CancelAbilities(&CombatTags, nullptr, this);
	TargetASC->CancelAbilities(&CombatTags, nullptr, this);
	if (!IsActive() || bEndingExecution)
	{
		return;
	}
	for (UEscapeAbilitySystemComponent* ParticipantASC : {SelfASC, TargetASC})
	{
		for (const FGameplayAbilitySpec& Spec : ParticipantASC->GetActivatableAbilities())
		{
			if (Spec.IsActive() && Spec.GetPrimaryInstance() != this && Spec.Ability &&
				Spec.Ability->GetAssetTags().HasAny(CombatTags))
			{
				// 不强制打破其他 Ability 的不可取消规则；无法独占双方时处决本身失败。
				CancelExecution();
				return;
			}
		}
	}
	if (!IsExecutionTargetValid(Target, true) || !AlignParticipants(Player, Target))
	{
		CancelExecution();
		return;
	}

	// 先初始化目标动作，再播放玩家动作。双方就绪前收到的伤害 Notify 只缓存。
	UAnimMontage* MontageToStart = TargetMontage;
	if (TargetAnim->Montage_Play(MontageToStart, 1.f) <= 0.f)
	{
		CancelExecution();
		return;
	}
	// Montage_Play 可同步触发旧动画回调；若本次处决在其中取消，停止刚开始的目标动画。
	if (!IsActive() || bEndingExecution)
	{
		TargetAnim->Montage_Stop(0.1f, MontageToStart);
		return;
	}
	FAnimMontageInstance* TargetInstance = TargetAnim->GetActiveInstanceForMontage(TargetMontage);
	if (!TargetInstance)
	{
		CancelExecution();
		return;
	}
	TargetMontageInstanceId = TargetInstance->GetInstanceID();
	FOnMontageEnded TargetEndDelegate;
	TargetEndDelegate.BindUObject(this, &UEscapeExecutionAbility::HandleTargetMontageEnded);
	TargetAnim->Montage_SetEndDelegate(TargetEndDelegate, TargetMontage);
	FOnMontageBlendingOutStarted TargetBlendDelegate;
	TargetBlendDelegate.BindUObject(this, &UEscapeExecutionAbility::HandleTargetMontageBlendOut);
	TargetAnim->Montage_SetBlendingOutDelegate(TargetBlendDelegate, TargetMontage);

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, PlayerMontage, 1.f, NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		CancelExecution();
		return;
	}
	MontageTask->OnCompleted.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeExecutionAbility::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
	if (!IsActive() || !MontageTask || bEndingExecution)
	{
		return;
	}
	bPlaybackReady = true;
	if (UCombatActionArbiterComponent* PlayerArbiter = PlayerState.Arbiter.Get())
	{
		PlayerArbiter->NotifyCombatAbilityActivated(
			this, EMasterCombatState::Execution, EscapeGameplayTags::Ability_Combat_Execution);
		PlayerState.bEnteredArbiterExecutionState = true;
	}
	if (bPendingHit)
	{
		HandleExecutionHit(Player->GetMesh(), PlayerMontage);
	}
}

void UEscapeExecutionAbility::HandleExecutionHit(USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation)
{
	ACharacter* Player = PlayerState.Character.Get();
	if (!IsActive() || bEndingExecution || bHitProcessed || !Player ||
		SourceMesh != Player->GetMesh() || Animation != PlayerMontage)
	{
		return;
	}
	if (!bPlaybackReady)
	{
		bPendingHit = true;
		return;
	}
	bPendingHit = false;
	bHitProcessed = true;
	UEscapeAbilitySystemComponent* SelfASC = PlayerState.ASC.Get();
	UEscapeAbilitySystemComponent* TargetASC = TargetState.ASC.Get();
	UAnimInstance* TargetAnim = TargetState.AnimInstance.Get();
	if (!IsExecutionParticipantAlive(SelfASC) || !IsExecutionTargetValid(ExecutionTarget, false) ||
		!TargetAnim || !TargetAnim->Montage_IsPlaying(TargetMontage))
	{
		CancelExecution();
		return;
	}
	const UEscapeAttributeSet* Attributes = TargetASC->GetSet<UEscapeAttributeSet>();
	const bool bBoss = TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_2) ||
		TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Boss_Phase_3) ||
		TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Enemy_Boss_Gatekeeper);
	const float Damage = bBoss ? Attributes->GetMaxHealth() * BossExecutionHealthFraction : ExecutionDamage;
	if (!FMath::IsFinite(Damage) || Damage <= 0.f ||
		(bBoss && (BossExecutionHealthFraction <= 0.f || BossExecutionHealthFraction > 1.f)))
	{
		CancelExecution();
		return;
	}
	const float HealthBefore = Attributes->GetHealth();
	bResolvingHit = true;
	bDamageCommitted = SelfASC->ApplyExecutionDamageToTarget(TargetASC, Damage) &&
		Attributes->GetHealth() < HealthBefore;
	// 生命伤害已生效后，即使同步委托中断演出，也完成本次结算，不回滚伤害。
	if (bDamageCommitted && IsExecutionParticipantAlive(TargetASC))
	{
		const float Recovery = Attributes->GetMaxPosture() - Attributes->GetPosture();
		if (Recovery > 0.f && !TargetASC->ApplyPostureRecoveryEffect(Recovery))
		{
			UE_LOG(LogTemp, Error, TEXT("Execution 已造成伤害，但回满架势失败，Target=%s。"), *GetNameSafe(ExecutionTarget));
			bCancelAfterHit = true;
		}
	}
	if (bDamageCommitted && TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable))
	{
		TargetASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Executable);
	}
	bResolvingHit = false;
	if (!bDamageCommitted || bCancelAfterHit)
	{
		CancelExecution();
	}
}

bool UEscapeExecutionAbility::CanExecuteTarget(AActor* TargetActor) const
{
	return IsExecutionTargetValid(TargetActor, true);
}

bool UEscapeExecutionAbility::IsExecutionTargetValid(AActor* TargetActor, bool bCheckGeometry) const
{
	AActor* Avatar = GetEscapeAvatarActor();
	UEscapeAbilitySystemComponent* ASC = GetExecutionASC(TargetActor);
	if (!Avatar || !IsValid(TargetActor) || TargetActor == Avatar || !IsExecutionParticipantAlive(ASC) ||
		!ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Executable) ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::State_Status_Invincible))
	{
		return false;
	}
	if (!bCheckGeometry)
	{
		return true;
	}
	const FVector ToTarget = TargetActor->GetActorLocation() - Avatar->GetActorLocation();
	return ToTarget.SizeSquared() <= FMath::Square(FMath::Max(0.f, MaxExecutionDistance)) &&
		FVector::DotProduct(Avatar->GetActorForwardVector(), ToTarget.GetSafeNormal()) >=
		FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxExecutionAngle, 0.f, 180.f)));
}

AActor* UEscapeExecutionAbility::ResolveExecutionTarget(const FGameplayEventData* TriggerEventData)
{
	AActor* PendingTarget = GetEscapeAbilitySystemComponent()
		? GetEscapeAbilitySystemComponent()->ConsumePendingExecutionTarget() : nullptr;
	return TriggerEventData && IsValid(TriggerEventData->Target.Get())
		? const_cast<AActor*>(TriggerEventData->Target.Get()) : PendingTarget;
}

void UEscapeExecutionAbility::LockParticipant(FEscapeExecutionParticipantState& State, ACharacter* Character)
{
	State.Character = Character;
	State.HealthChangedHandle = State.ASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetHealthAttribute())
		.AddUObject(this, &UEscapeExecutionAbility::HandleParticipantHealthChanged);
	State.bInputWasEnabled = Character->InputEnabled();
	State.bUseControllerYaw = Character->bUseControllerRotationYaw;
	State.bUseControllerPitch = Character->bUseControllerRotationPitch;
	State.bUseControllerRoll = Character->bUseControllerRotationRoll;
	Character->DisableInput(nullptr);
	Character->StopJumping();
	Character->ConsumeMovementInputVector();
	Character->bUseControllerRotationYaw = false;
	Character->bUseControllerRotationPitch = false;
	Character->bUseControllerRotationRoll = false;
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	State.MovementMode = Movement->MovementMode;
	State.CustomMovementMode = Movement->CustomMovementMode;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	State.AnimInstance = Character->GetMesh()->GetAnimInstance();
	if (UAnimInstance* Anim = State.AnimInstance.Get())
	{
		State.RootMotionMode = Anim->RootMotionMode;
		Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}
	if (AAIController* AI = Cast<AAIController>(Character->GetController()))
	{
		AI->StopMovement();
		if (UBrainComponent* Brain = AI->GetBrainComponent(); Brain && Brain->IsRunning() && !Brain->IsPaused())
		{
			State.PausedBrain = Brain;
			Brain->PauseLogic(TEXT("Execution"));
		}
	}
	if (UCombatPostureRecoveryComponent* Recovery = Character->FindComponentByClass<UCombatPostureRecoveryComponent>();
		Recovery && !Recovery->IsRecoveryPaused())
	{
		State.PausedRecovery = Recovery;
		Recovery->SetRecoveryPaused(true);
	}
	Character->OnEndPlay.AddDynamic(this, &UEscapeExecutionAbility::HandleParticipantEndPlay);
}

void UEscapeExecutionAbility::ReleaseParticipant(FEscapeExecutionParticipantState& State)
{
	UEscapeAbilitySystemComponent* ASC = State.ASC.Get();
	if (ASC)
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UEscapeAttributeSet::GetHealthAttribute()).Remove(State.HealthChangedHandle);
	}
	const bool bAlive = IsExecutionParticipantAlive(ASC);
	if (UAnimInstance* Anim = State.AnimInstance.Get())
	{
		Anim->SetRootMotionMode(static_cast<ERootMotionMode::Type>(State.RootMotionMode));
	}
	if (ACharacter* Character = State.Character.Get())
	{
		Character->OnEndPlay.RemoveDynamic(this, &UEscapeExecutionAbility::HandleParticipantEndPlay);
		Character->bUseControllerRotationYaw = State.bUseControllerYaw;
		Character->bUseControllerRotationPitch = State.bUseControllerPitch;
		Character->bUseControllerRotationRoll = State.bUseControllerRoll;
		if (bAlive)
		{
			if (State.bInputWasEnabled)
			{
				Character->EnableInput(nullptr);
			}
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			if (Movement->MovementMode == MOVE_None)
			{
				Movement->SetMovementMode(static_cast<EMovementMode>(State.MovementMode), State.CustomMovementMode);
			}
		}
	}
	if (UCombatPostureRecoveryComponent* Recovery = State.PausedRecovery.Get(); Recovery && bAlive)
	{
		Recovery->SetRecoveryPaused(false);
	}
	if (ASC)
	{
		ASC->ReleaseExecution(this);
	}
	if (UBrainComponent* Brain = State.PausedBrain.Get(); Brain && bAlive && Brain->IsPaused())
	{
		Brain->ResumeLogic(TEXT("Execution ended"));
	}
	State = FEscapeExecutionParticipantState{};
}

bool UEscapeExecutionAbility::AlignParticipants(ACharacter* Player, ACharacter* Target)
{
	if (!FMath::IsFinite(AlignmentDistance) || AlignmentDistance <= 0.f)
	{
		return false;
	}
	const FVector Facing = Target->GetActorForwardVector().GetSafeNormal2D();
	FVector Destination = Target->GetActorLocation() + Facing * AlignmentDistance;
	Destination.Z = Player->GetActorLocation().Z;
	const FVector OriginalLocation = Player->GetActorLocation();
	FHitResult Hit;
	Player->SetActorLocation(Destination, true, &Hit, ETeleportType::TeleportPhysics);
	if (!IsActive() || bEndingExecution || !IsValid(Target))
	{
		return false;
	}
	if (Hit.bBlockingHit || !Player->GetActorLocation().Equals(Destination, 1.f))
	{
		// 同步移动若只走了一部分，恢复起点，避免失败造成穿墙或滑步。
		Player->SetActorLocation(OriginalLocation, false, nullptr, ETeleportType::TeleportPhysics);
		return false;
	}
	Player->SetActorRotation((-Facing).Rotation());
	Target->SetActorRotation(Facing.Rotation());
	return true;
}

void UEscapeExecutionAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bEndingExecution)
	{
		return;
	}
	if (bResolvingHit)
	{
		bCancelAfterHit = true;
		return;
	}
	bEndingExecution = true;
	bPlaybackReady = bPendingHit = false;
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveDynamic(this, &UEscapeExecutionAbility::HandleMontageCompleted);
		MontageTask->OnInterrupted.RemoveDynamic(this, &UEscapeExecutionAbility::HandleMontageInterrupted);
		MontageTask->OnCancelled.RemoveDynamic(this, &UEscapeExecutionAbility::HandleMontageInterrupted);
		// 播放初始化内部失败时，Task 还未加入 ActiveTasks，显式覆盖这条收尾路径。
		MontageTask->TaskOwnerEnded();
		MontageTask = nullptr;
	}
	if (UAnimInstance* Anim = TargetState.AnimInstance.Get())
	{
		if (FAnimMontageInstance* Instance = Anim->GetMontageInstanceForID(TargetMontageInstanceId))
		{
			Instance->OnMontageEnded.Unbind();
			Instance->OnMontageBlendingOutStarted.Unbind();
			if (Anim->GetActiveInstanceForMontage(TargetMontage) == Instance)
			{
				Anim->Montage_Stop(0.1f, TargetMontage);
			}
		}
	}
	// 先由引擎结束玩家 Task 并停播，再解除双方锁，随后立即退出仲裁受控态并兑现 DeathDeferred。
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	UCombatActionArbiterComponent* TargetArbiter = TargetState.Arbiter.Get();
	const bool bTargetEnteredExecution = TargetState.bEnteredArbiterExecutionState;
	UCombatActionArbiterComponent* PlayerArbiter = PlayerState.Arbiter.Get();
	const bool bPlayerEnteredExecution = PlayerState.bEnteredArbiterExecutionState;
	ReleaseParticipant(TargetState);
	ReleaseParticipant(PlayerState);
	if (IsValid(TargetArbiter))
	{
		if (bTargetEnteredExecution)
		{
			// ExitPassiveReactionState 内部会对称清理 Execution 主态并立即调用 EvaluatePassiveTransitions(0.f) 兑现延迟死亡。
			TargetArbiter->ExitPassiveReactionState(EMasterCombatState::Execution);
		}
		else
		{
			TargetArbiter->EvaluatePendingPassiveTransitions();
		}
	}
	if (IsValid(PlayerArbiter))
	{
		if (bPlayerEnteredExecution)
		{
			PlayerArbiter->ExitPassiveReactionState(EMasterCombatState::Execution);
		}
		else
		{
			PlayerArbiter->EvaluatePendingPassiveTransitions();
		}
	}
	ExecutionTarget = nullptr;
	PlayerMontage = TargetMontage = nullptr;
	TargetMontageInstanceId = INDEX_NONE;
}

void UEscapeExecutionAbility::CancelExecution()
{
	if (CurrentActorInfo && !bEndingExecution)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeExecutionAbility::TryFinishExecution()
{
	if (!bDamageCommitted)
	{
		CancelExecution();
	}
	else if (bPlayerCompleted && bTargetCompleted && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeExecutionAbility::HandleMontageCompleted()
{
	bPlayerCompleted = true;
	TryFinishExecution();
}

void UEscapeExecutionAbility::HandleMontageInterrupted()
{
	CancelExecution();
}

void UEscapeExecutionAbility::HandleTargetMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (bEndingExecution || Montage != TargetMontage)
	{
		return;
	}
	if (bInterrupted)
	{
		CancelExecution();
		return;
	}
	bTargetCompleted = true;
	TryFinishExecution();
}

void UEscapeExecutionAbility::HandleTargetMontageBlendOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage == TargetMontage && bInterrupted)
	{
		CancelExecution();
	}
}

void UEscapeExecutionAbility::HandleParticipantEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	CancelExecution();
}

void UEscapeExecutionAbility::HandleParticipantHealthChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue <= 0.f && !bResolvingHit)
	{
		CancelExecution();
	}
}

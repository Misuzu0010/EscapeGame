#include "Combat/GAS/Abilities/EscapeDodgeAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimMontage.h"
#include "Character/Animation/CharacterAnimInstance.h"
#include "Combat/Animation/ANS_CombatWindow.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/Components/SprintComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"

namespace
{
	// 共享地面起手规则；排除已经请求起跳、但移动组件尚未切到 Falling 的同帧窗口。
	bool CanStartGroundDodge(const ACharacter* Character)
	{
		const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
		return Movement && Movement->IsMovingOnGround() && !Character->bPressedJump;
	}
}

UEscapeDodgeAbility::UEscapeDodgeAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_Dodge);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeDodgeAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	AddPreloadMontagePath(OutPaths, DodgeMontage);
	AddPreloadMontagePath(OutPaths, DodgeForwardMontage);
	AddPreloadMontagePath(OutPaths, DodgeForwardRightMontage);
	AddPreloadMontagePath(OutPaths, DodgeRightMontage);
	AddPreloadMontagePath(OutPaths, DodgeBackRightMontage);
	AddPreloadMontagePath(OutPaths, DodgeBackwardMontage);
	AddPreloadMontagePath(OutPaths, DodgeBackLeftMontage);
	AddPreloadMontagePath(OutPaths, DodgeLeftMontage);
	AddPreloadMontagePath(OutPaths, DodgeForwardLeftMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunForwardMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunForwardRightMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunRightMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunBackRightMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunBackwardMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunBackLeftMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunLeftMontage);
	AddPreloadMontagePath(OutPaths, DodgeToRunForwardLeftMontage);
}

bool UEscapeDodgeAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	OUT FGameplayTagContainer* OptionalRelevantTags) const
{
	// 自动化合约测试传入裸 AActor，仅当 Avatar 为角色时强制校验地面状态；真实激活阶段在 ActivateAbility 再次校验。
	if (const ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr)
	{
		if (!CanStartGroundDodge(Character))
		{
			return false;
		}
	}
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	if (!ASC)
	{
		return false;
	}
	if (!HasSufficientStamina(ASC))
	{
		return false;
	}

	// 若由仲裁器开启，连击/受击/闪避取消逻辑已由仲裁器统一裁决；保留无仲裁器旧路径的显式窗口守卫。
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (AvatarActor && AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
	{
		return true;
	}

	// 非攻击状态可直接闪避；攻击中只有动画显式打开 DodgeCancel 窗口才允许取消。
	const bool bIsAttacking = ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking);
	return !bIsAttacking || ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_DodgeCancel);
}

void UEscapeDodgeAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bPendingSprintAfterDodge = false;
	PendingSprintComp.Reset();
	bUsingDodgeToRunMontage = false;
	bDodgeMontageCompleted = false;
	bDodgeRunInputReleased = false;
	bRunHandoffCommitted = false;
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：ActorInfo 或 ASC 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!HasSufficientStamina(ASC))
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：当前耐力不足或 StaminaCost 非法，Cost=%.2f。"), StaminaCost);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	if (!Character)
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：Avatar 不是 ACharacter。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!CanStartGroundDodge(Character))
	{
		// 激活前再次核对，禁止直接激活或状态变化绕过规则；此时尚未扣耐力、取消攻击。
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 用户确认：普通 Dodge 与 Dodge_To_Run 是两种完整起手动作，不串行播放。
	bUsingDodgeToRunMontage = bAllowSprintAfterDodge && !GetDodgeWorldInput(Character).IsNearlyZero();
	const TSoftObjectPtr<UAnimMontage> SelectedDodgeMontage = bUsingDodgeToRunMontage
		? SelectDirectionalRunTransition(Character) : SelectDirectionalDodgeMontage(Character);
	UAnimMontage* Montage = ResolvePreloadedMontage(SelectedDodgeMontage);
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：当前方向的 %s Montage 未配置或加载失败。"),
			bUsingDodgeToRunMontage ? TEXT("Dodge_To_Run") : TEXT("Dodge"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowEnd);

	MontageTask = CreateAbilityMontageTask(Montage, 1.f, NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// Montage Task 创建成功后再通过独立耐力消耗 Effect 扣耐（不受 Invincible 拦截），避免基础设施创建失败仍消耗资源。
	if (!HasSufficientStamina(ASC) ||
		(StaminaCost > 0.f && !ASC->ConsumeStamina(StaminaCost)))
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：耐力消耗非法或应用失败，Cost=%.2f。"), StaminaCost);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 扣费的属性委托可能同步取消 Ability，不能再绑定或激活已清理的 Task。
	if (!IsActive() || IsEndingEscapeAbility() || !MontageTask)
	{
		return;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageCancelled);
	// 用户确认：取消窗口内成功支付闪避成本后，结束轻击或重击的完整生命周期。
	// 仅取消这两类攻击；不依赖 Montage 替换回调，覆盖旧攻击已在淡出的情况。
	FGameplayTagContainer AttackAbilityTags;
	AttackAbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	AttackAbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_PowerAttack);
	if (bReplaceActiveDodge)
	{
		AttackAbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Dodge);
	}
	ASC->CancelAbilities(&AttackAbilityTags, nullptr, this);
	if (bReplaceActiveDodge)
	{
		// 升级为翻滚并取消旧闪避后立即关闭旧 DodgeIFrame 残留窗口，防止新翻滚的 DodgeIFrame 被聚合边缘吞掉。
		if (UCombatWindowComponent* WindowComp = Character->FindComponentByClass<UCombatWindowComponent>())
		{
			WindowComp->EndWindowExplicit(EscapeGameplayTags::Window_Combat_DodgeIFrame, INDEX_NONE);
		}
	}
	if (!IsActive() || IsEndingEscapeAbility() || !MontageTask)
	{
		return;
	}
	MontageTask->ReadyForActivation();
	if (IsActive() && !IsEndingEscapeAbility() && MontageTask)
	{
		NotifyArbiterAbilityActivated(EMasterCombatState::Dodging);
		InitializeRunHandoff(Montage);
	}
}

void UEscapeDodgeAbility::InitializeRunHandoff(UAnimMontage* Montage)
{
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
	const int32 Direction = GetDodgeDirectionIndex(Character);
	if (!bUsingDodgeToRunMontage || !bAllowEarlyRunHandoff || !Instance || !GetWorld() ||
		!RunHandoffSettings.IsValidIndex(Direction) || !Cast<UCharacterAnimInstance>(Anim))
	{
		return;
	}
	const FDodgeRunHandoffSettings& Settings = RunHandoffSettings[Direction];
	if (!FMath::IsFinite(Settings.HandoffTime) || !FMath::IsFinite(RunHandoffBlendTime) ||
		RunHandoffBlendTime < 0.01f || Settings.RunStartPhases.Num() != 8)
	{
		return;
	}
	for (float Phase : Settings.RunStartPhases)
	{
		if (!FMath::IsFinite(Phase) || Phase < 0.f || Phase >= 1.f)
		{
			return;
		}
	}
	float LastInvincibleEnd = -1.f;
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		const UANS_CombatWindow* Window = Cast<UANS_CombatWindow>(Event.NotifyStateClass);
		if (Window && Window->WindowTag == EscapeGameplayTags::Window_Combat_DodgeIFrame)
		{
			LastInvincibleEnd = FMath::Max(LastInvincibleEnd, Event.GetEndTriggerTime());
		}
	}
	// 未装无敌窗口或交接点已到动作末尾时，完整播放，不能猜测安全时机。
	EffectiveRunHandoffTime = FMath::Max(Settings.HandoffTime, LastInvincibleEnd);
	if (LastInvincibleEnd < 0.f || EffectiveRunHandoffTime >= Montage->GetPlayLength())
	{
		return;
	}
	HandoffMontage = Montage;
	HandoffMontageInstanceId = Instance->GetInstanceID();
	HandoffDirectionIndex = Direction;
	bOriginalAutoBlendOut = Instance->bEnableAutoBlendOut;
	// 原资源会在无敌结束前开始淡出；只推迟当前实例，不改 Montage 或既有帧位。
	Instance->bEnableAutoBlendOut = false;
	GetWorld()->GetTimerManager().SetTimer(RunHandoffTimer, this,
		&UEscapeDodgeAbility::UpdateRunHandoff, 1.f / 120.f, true);
}

void UEscapeDodgeAbility::ClearRunHandoff()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RunHandoffTimer);
	}
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(HandoffMontageInstanceId) : nullptr;
	if (Instance && Instance->Montage == HandoffMontage)
	{
		Instance->bEnableAutoBlendOut = bOriginalAutoBlendOut;
	}
	HandoffMontage = nullptr;
	HandoffMontageInstanceId = INDEX_NONE;
	HandoffDirectionIndex = INDEX_NONE;
}

void UEscapeDodgeAbility::UpdateRunHandoff()
{
	if (!IsActive() || IsEndingEscapeAbility() || !CurrentActorInfo || bDodgeRunInputReleased)
	{
		ClearRunHandoff();
		return;
	}
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	UCharacterAnimInstance* Anim = Character && Character->GetMesh()
		? Cast<UCharacterAnimInstance>(Character->GetMesh()->GetAnimInstance()) : nullptr;
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(HandoffMontageInstanceId) : nullptr;
	if (!ASC || ASC->GetAnimatingAbility() != this || ASC->GetCurrentMontage() != HandoffMontage ||
		!Instance || Instance->Montage != HandoffMontage || !Instance->IsActive())
	{
		ClearRunHandoff();
		return;
	}
	if (Instance->GetPosition() >= HandoffMontage->GetPlayLength() - KINDA_SMALL_NUMBER)
	{
		// 无敌通知异常未关闭或运行时改动了播放位置，也不能因为推迟淡出而永久挂住 Ability。
		ClearRunHandoff();
		return;
	}
	if (Instance->GetPosition() < EffectiveRunHandoffTime || bAddedInvincibleTag || ScopeLockCount > 0)
	{
		return;
	}
	USprintComponent* Sprint = Character->FindComponentByClass<USprintComponent>();
	if (!Sprint || !Sprint->CanStartSprintingAfterDodge() || !Anim->CanTransitionGroundLocomotion() ||
		!RunHandoffSettings.IsValidIndex(HandoffDirectionIndex))
	{
		ClearRunHandoff();
		return;
	}
	const FDodgeRunHandoffSettings& Settings = RunHandoffSettings[HandoffDirectionIndex];
	const int32 TargetDirection = GetDodgeDirectionIndex(Character);
	if (!Settings.RunStartPhases.IsValidIndex(TargetDirection) ||
		!Anim->QueueDodgeRunHandoff(Settings.RunStartPhases[TargetDirection]))
	{
		ClearRunHandoff();
		return;
	}
	bRunHandoffCommitted = true;
	// 先结束 Task 的监听，主动淡出不会被当作外部取消，也不会被默认 Stop 重设混合。
	ClearMontageTask();
	ClearRunHandoff();
	// 通过 ASC 停播，同时维护 GAS 的 Montage 复制信息；Task 已解绑，不走取消分支。
	ASC->CurrentMontageStop(RunHandoffBlendTime);
	bDodgeMontageCompleted = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

bool UEscapeDodgeAbility::HasSufficientStamina(const UEscapeAbilitySystemComponent* ASC) const
{
	if (!ASC || StaminaCost < 0.f)
	{
		return false;
	}

	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	return Attributes && Attributes->GetStamina() >= StaminaCost;
}

TSoftObjectPtr<UAnimMontage> UEscapeDodgeAbility::SelectDirectionalDodgeMontage(const ACharacter* Character) const
{
	const TSoftObjectPtr<UAnimMontage>* DirectionalMontages[] = {
		&DodgeForwardMontage,
		&DodgeForwardRightMontage,
		&DodgeRightMontage,
		&DodgeBackRightMontage,
		&DodgeBackwardMontage,
		&DodgeBackLeftMontage,
		&DodgeLeftMontage,
		&DodgeForwardLeftMontage
	};

	const TSoftObjectPtr<UAnimMontage>& SelectedMontage = *DirectionalMontages[GetDodgeDirectionIndex(Character)];
	return SelectedMontage.IsNull() ? DodgeMontage : SelectedMontage;
}

int32 UEscapeDodgeAbility::GetDodgeDirectionIndex(const ACharacter* Character) const
{
	if (!Character)
	{
		return 0;
	}
	const FVector WorldInput = GetDodgeWorldInput(Character);
	if (WorldInput.IsNearlyZero())
	{
		return 0;
	}
	const FVector LocalInput = Character->GetActorTransform().InverseTransformVectorNoScale(WorldInput);
	const float AngleDegrees = FMath::RadiansToDegrees(FMath::Atan2(LocalInput.Y, LocalInput.X));
	return (FMath::RoundToInt(AngleDegrees / 45.f) + 8) % 8;
}

FVector UEscapeDodgeAbility::GetDodgeWorldInput(const ACharacter* Character) const
{
	if (!Character)
	{
		return FVector::ZeroVector;
	}
	const AEscapeGameCharacter* PlayerCharacter = Cast<AEscapeGameCharacter>(Character);
	return PlayerCharacter
		? PlayerCharacter->GetLastCameraRelativeMoveDirection().GetSafeNormal2D()
		: Character->GetLastMovementInputVector().GetSafeNormal2D();
}

TSoftObjectPtr<UAnimMontage> UEscapeDodgeAbility::SelectDirectionalRunTransition(const ACharacter* Character) const
{
	const TSoftObjectPtr<UAnimMontage>* DirectionalMontages[] = {
		&DodgeToRunForwardMontage,
		&DodgeToRunForwardRightMontage,
		&DodgeToRunRightMontage,
		&DodgeToRunBackRightMontage,
		&DodgeToRunBackwardMontage,
		&DodgeToRunBackLeftMontage,
		&DodgeToRunLeftMontage,
		&DodgeToRunForwardLeftMontage
	};
	return *DirectionalMontages[GetDodgeDirectionIndex(Character)];
}

void UEscapeDodgeAbility::NotifyMovementInputReleased()
{
	if (IsActive() && !IsEndingEscapeAbility() && bUsingDodgeToRunMontage)
	{
		// Dodge_To_Run 包含完整闪避，不因松方向截断动作或无敌窗口，只作废后续接跑。
		bDodgeRunInputReleased = true;
		ClearRunHandoff();
	}
}

void UEscapeDodgeAbility::ClearMontageTask()
{
	if (MontageTask)
	{
		if (bRunHandoffCommitted)
		{
			UAbilityTask_PlayMontageAndWait* Task = MontageTask;
			UAnimInstance* Anim = CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
			FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(HandoffMontageInstanceId) : nullptr;
			if (Instance)
			{
				if (Instance->OnMontageBlendingOutStarted.IsBoundToObject(Task))
				{
					Instance->OnMontageBlendingOutStarted.Unbind();
				}
				if (Instance->OnMontageEnded.IsBoundToObject(Task))
				{
					Instance->OnMontageEnded.Unbind();
				}
				if (Instance->OnMontageBlendedInEnded.IsBoundToObject(Task))
				{
					Instance->OnMontageBlendedInEnded.Unbind();
				}
			}
			StopAbilityMontageTask(MontageTask, false);
		}
		else
		{
			StopAbilityMontageTask(MontageTask, true);
		}
	}
}

void UEscapeDodgeAbility::OnEscapeAbilityEnd(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	ClearRunHandoff();
	bPendingSprintAfterDodge = !bWasCancelled && bUsingDodgeToRunMontage &&
		bDodgeMontageCompleted && !bDodgeRunInputReleased;
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	PendingSprintComp = Character ? Character->FindComponentByClass<USprintComponent>() : nullptr;
	bUsingDodgeToRunMontage = false;
	bDodgeMontageCompleted = false;
	bDodgeRunInputReleased = false;
	UnbindCombatDelegates();
	ClearMontageTask();
}

void UEscapeDodgeAbility::OnEscapeAbilityPostEnd(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	const bool bShouldStartSprint = bPendingSprintAfterDodge;
	const TWeakObjectPtr<USprintComponent> Sprint = PendingSprintComp;
	bPendingSprintAfterDodge = false;
	PendingSprintComp.Reset();
	// 归还 Dodging 标签后才接跑；组件再次检查方向、地面、体力和状态，防止结束回调改变条件。
	if (bShouldStartSprint && !IsActive() && Sprint.IsValid())
	{
		Sprint->StartSprintingAfterDodge();
	}
}

void UEscapeDodgeAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowEnd);

		if (bAddedInvincibleTag)
		{
			bAddedInvincibleTag = false;
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
		}
	}
}

void UEscapeDodgeAbility::HandleMontageCompleted()
{
	if (IsActive() && !IsEndingEscapeAbility() && CurrentActorInfo)
	{
		bDodgeMontageCompleted = true;
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeDodgeAbility::HandleMontageBlendOut()
{
	NotifyArbiterBlendOut();
}

void UEscapeDodgeAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeDodgeAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeDodgeAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	if (IsActive() && !IsEndingEscapeAbility() && !bAddedInvincibleTag &&
		WindowTag == EscapeGameplayTags::Window_Combat_DodgeIFrame)
	{
		// 无敌标签严格由动画 NotifyState 的开始与结束控制。
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
		{
			bAddedInvincibleTag = true;
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
		}
	}
}

void UEscapeDodgeAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_DodgeIFrame)
	{
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
		{
			if (bAddedInvincibleTag)
			{
				bAddedInvincibleTag = false;
				ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			}
		}
	}
}

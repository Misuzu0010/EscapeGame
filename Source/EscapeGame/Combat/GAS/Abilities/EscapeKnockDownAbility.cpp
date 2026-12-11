#include "Combat/GAS/Abilities/EscapeKnockDownAbility.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/CombatPostureRecoveryComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	const FName KnockDownMoveLockReason(TEXT("KnockDown"));
	const FName KnockDownPosturePauseReason(TEXT("KnockDown"));
}

UEscapeKnockDownAbility::UEscapeKnockDownAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Reaction_KnockDown);
	SetAssetTags(AssetTags);

	// 倒地状态由 GAS 唯一托管 State.Debuff.Knockdown。
	ActivationOwnedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);

	// 单调优先级：KnockDown > Stun > HitReact > Active Combat。
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Combat);
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Reaction_Stun);

	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Lock_PhaseTransition);

	FAbilityTriggerData& Trigger = AbilityTriggers.AddDefaulted_GetRef();
	Trigger.TriggerTag = EscapeGameplayTags::Event_Combat_Reaction_KnockDown;
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
}

void UEscapeKnockDownAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	bIsEnding = false;
	bFinishedNormally = false;
	bUsingUnifiedMontage = false;
	bLoopMinimumElapsed = false;
	PollStartSectionElapsedSeconds = 0.f;
	ActiveStage = EKnockDownStage::Inactive;
	ActiveKnockDownMontage = nullptr;

	ACharacter* OwnerCharacter = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	if (!OwnerCharacter || !ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	SetKnockDownPostureRecoveryPaused(true);
	ASC->AcquireHardControlMoveLock(KnockDownMoveLockReason);

	const UCombatReactionProfileDataAsset* Profile = ASC->GetReactionProfile();

	// 1. 优先使用单 Montage 三段整合资产（Start->Loop 自动衔接、Loop 自循环），通过 DefaultSlot 自然 BlendIn，不硬停旧蒙太奇。
	if (Profile && Profile->HasValidUnifiedKnockDownMontage())
	{
		bUsingUnifiedMontage = true;
		ActiveStage = EKnockDownStage::Start;
		ActiveKnockDownMontage = Profile->KnockDownMontage;
		const float PlayDuration = OwnerCharacter->PlayAnimMontage(
			ActiveKnockDownMontage, 1.f, Profile->KnockDownStartSectionName);
		if (PlayDuration > 0.f)
		{
			if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
			{
				AnimInstance->Montage_SetNextSection(
					Profile->KnockDownStartSectionName, Profile->KnockDownLoopSectionName, ActiveKnockDownMontage);
				AnimInstance->Montage_SetNextSection(
					Profile->KnockDownLoopSectionName, Profile->KnockDownLoopSectionName, ActiveKnockDownMontage);

				FOnMontageEnded MontageEndedDelegate;
				MontageEndedDelegate.BindUObject(this, &UEscapeKnockDownAbility::OnKnockDownMontageEnded);
				AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
			}

			const int32 StartSectionIdx = ActiveKnockDownMontage->GetSectionIndex(Profile->KnockDownStartSectionName);
			const float StartSectionLength = (StartSectionIdx != INDEX_NONE)
				? FMath::Max(0.f, ActiveKnockDownMontage->GetSectionLength(StartSectionIdx))
				: 0.f;
			const float MinimumLoopDuration = FMath::Max(2.f, Profile->KnockDownLoopMinimumDuration);
			const float TotalMinimumDuration = StartSectionLength + MinimumLoopDuration;

			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					TimerHandle_LoopMinimum,
					this,
					&UEscapeKnockDownAbility::OnKnockDownLoopMinimumElapsed,
					TotalMinimumDuration,
					false);
			}
			else
			{
				OnKnockDownLoopMinimumElapsed();
			}
			return;
		}

		UE_LOG(LogTemp, Warning, TEXT("GAS 整合倒地 Montage 播放失败：Owner=%s, Montage=%s；回退旧三段逻辑。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(ActiveKnockDownMontage));
		ActiveKnockDownMontage = nullptr;
		bUsingUnifiedMontage = false;
		ActiveStage = EKnockDownStage::Inactive;
	}
	else if (Profile && Profile->KnockDownMontage)
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS 整合倒地 Montage 缺少 Start/Loop/End Section：Owner=%s, Montage=%s；回退旧三段逻辑。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(Profile->KnockDownMontage));
	}

	// 2. 旧三段独立蒙太奇回退路径（含无蒙太奇时的纯计时器路径）。
	if (!Profile || !Profile->KnockDownStartMontage)
	{
		OwnerCharacter->StopAnimMontage();
		StartLegacyKnockDownLoop();
		return;
	}

	ActiveStage = EKnockDownStage::Start;
	ActiveKnockDownMontage = Profile->KnockDownStartMontage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveKnockDownMontage);
	if (PlayDuration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS KnockDown Start 播放失败：Owner=%s, Montage=%s。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(ActiveKnockDownMontage));
		ActiveKnockDownMontage = nullptr;
		StartLegacyKnockDownLoop();
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &UEscapeKnockDownAbility::OnKnockDownMontageBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, ActiveKnockDownMontage);

		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UEscapeKnockDownAbility::OnKnockDownMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
	}
}

void UEscapeKnockDownAbility::StartLegacyKnockDownLoop()
{
	if (!IsActive() || bIsEnding)
	{
		return;
	}

	ActiveStage = EKnockDownStage::Loop;
	bLoopMinimumElapsed = false;

	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;
	const float MinimumDuration = FMath::Max(2.f, Profile ? Profile->KnockDownLoopMinimumDuration : 2.f);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			TimerHandle_LoopMinimum,
			this,
			&UEscapeKnockDownAbility::OnKnockDownLoopMinimumElapsed,
			MinimumDuration,
			false);
	}

	if (!Profile || !Profile->KnockDownLoopMontage)
	{
		ActiveKnockDownMontage = nullptr;
		return;
	}
	PlayLegacyKnockDownLoopMontage();
}

void UEscapeKnockDownAbility::PlayLegacyKnockDownLoopMontage()
{
	if (!IsActive() || bIsEnding || ActiveStage == EKnockDownStage::Ending)
	{
		return;
	}

	ACharacter* OwnerCharacter = CurrentActorInfo ? Cast<ACharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;
	if (!OwnerCharacter || !Profile || !Profile->KnockDownLoopMontage)
	{
		return;
	}

	ActiveStage = EKnockDownStage::Loop;
	ActiveKnockDownMontage = Profile->KnockDownLoopMontage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveKnockDownMontage);
	if (PlayDuration <= 0.f)
	{
		ActiveKnockDownMontage = nullptr;
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &UEscapeKnockDownAbility::OnKnockDownMontageBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, ActiveKnockDownMontage);

		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UEscapeKnockDownAbility::OnKnockDownMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
	}
}

void UEscapeKnockDownAbility::OnKnockDownLoopMinimumElapsed()
{
	if (!IsActive() || bIsEnding)
	{
		return;
	}
	bLoopMinimumElapsed = true;
	TryFinishKnockDownLoop();
}

void UEscapeKnockDownAbility::PollReadyToEndKnockDown()
{
	if (!IsActive() || bIsEnding || ActiveStage == EKnockDownStage::Ending)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TimerHandle_PollReadyToEnd);
		}
		return;
	}
	TryFinishKnockDownLoop();
}

void UEscapeKnockDownAbility::TryFinishKnockDownLoop()
{
	if (!IsActive() || bIsEnding || !bLoopMinimumElapsed || ActiveStage == EKnockDownStage::Ending)
	{
		return;
	}

	ACharacter* OwnerCharacter = CurrentActorInfo ? Cast<ACharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround())
	{
		if (UWorld* World = GetWorld(); World && !World->GetTimerManager().IsTimerActive(TimerHandle_PollReadyToEnd))
		{
			World->GetTimerManager().SetTimer(
				TimerHandle_PollReadyToEnd, this, &UEscapeKnockDownAbility::PollReadyToEndKnockDown, 1.f / 60.f, true);
		}
		return;
	}

	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;

	if (bUsingUnifiedMontage && Profile)
	{
		UAnimInstance* AnimInstance = (OwnerCharacter && OwnerCharacter->GetMesh())
			? OwnerCharacter->GetMesh()->GetAnimInstance()
			: nullptr;
		if (!AnimInstance || !ActiveKnockDownMontage || !AnimInstance->Montage_IsPlaying(ActiveKnockDownMontage))
		{
			FinishKnockDownNormally();
			return;
		}

		const FName CurrentSection = AnimInstance->Montage_GetCurrentSection(ActiveKnockDownMontage);
		if (CurrentSection == Profile->KnockDownStartSectionName)
		{
			// 兜底限时：若已满最短倒地时长且连续 1.5 秒仍滞留在 Start Section（如极慢播速或异常资产），强制切入 End 避免永久锁死。
			constexpr float PollIntervalSeconds = 1.f / 60.f;
			constexpr float MaxStartSectionWaitSeconds = 1.5f;
			if (PollStartSectionElapsedSeconds < MaxStartSectionWaitSeconds)
			{
				PollStartSectionElapsedSeconds += PollIntervalSeconds;
				if (UWorld* World = GetWorld(); World && !World->GetTimerManager().IsTimerActive(TimerHandle_PollReadyToEnd))
				{
					World->GetTimerManager().SetTimer(
						TimerHandle_PollReadyToEnd, this, &UEscapeKnockDownAbility::PollReadyToEndKnockDown, PollIntervalSeconds, true);
				}
				return;
			}
			UE_LOG(LogTemp, Warning,
				TEXT("GAS KnockDown 等待离开 Start Section 超时（%.2fs），强制跳转 End 起身：Owner=%s, Montage=%s。"),
				PollStartSectionElapsedSeconds, *GetNameSafe(OwnerCharacter), *GetNameSafe(ActiveKnockDownMontage));
		}

		PollStartSectionElapsedSeconds = 0.f;
		ActiveStage = EKnockDownStage::Ending;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TimerHandle_PollReadyToEnd);
		}
		if (CurrentSection != Profile->KnockDownEndSectionName)
		{
			if (Profile->bWaitLoopCycleBeforeKnockDownEnd && CurrentSection == Profile->KnockDownLoopSectionName)
			{
				AnimInstance->Montage_SetNextSection(
					Profile->KnockDownLoopSectionName, Profile->KnockDownEndSectionName, ActiveKnockDownMontage);
			}
			else
			{
				AnimInstance->Montage_JumpToSection(Profile->KnockDownEndSectionName, ActiveKnockDownMontage);
			}
		}
		return;
	}

	ActiveStage = EKnockDownStage::Ending;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_PollReadyToEnd);
	}
	if (ActiveKnockDownMontage)
	{
		UAnimMontage* LoopMontageToStop = ActiveKnockDownMontage;
		ActiveKnockDownMontage = nullptr;
		OwnerCharacter->StopAnimMontage(LoopMontageToStop);
	}

	if (!Profile || !Profile->KnockDownEndMontage)
	{
		FinishKnockDownNormally();
		return;
	}

	ActiveKnockDownMontage = Profile->KnockDownEndMontage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(ActiveKnockDownMontage);
	if (PlayDuration <= 0.f)
	{
		FinishKnockDownNormally();
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UEscapeKnockDownAbility::OnKnockDownMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, ActiveKnockDownMontage);
	}
}

void UEscapeKnockDownAbility::OnKnockDownMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bIsEnding || bUsingUnifiedMontage || bInterrupted || Montage != ActiveKnockDownMontage)
	{
		return;
	}

	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;
	if (!Profile)
	{
		return;
	}

	if (Montage == Profile->KnockDownStartMontage)
	{
		ActiveKnockDownMontage = nullptr;
		StartLegacyKnockDownLoop();
	}
	else if (Montage == Profile->KnockDownLoopMontage)
	{
		ActiveKnockDownMontage = nullptr;
		TryFinishKnockDownLoop();
		if (IsActive() && !bIsEnding && ActiveStage != EKnockDownStage::Ending && !ActiveKnockDownMontage)
		{
			PlayLegacyKnockDownLoopMontage();
		}
	}
}

void UEscapeKnockDownAbility::OnKnockDownMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bIsEnding || Montage != ActiveKnockDownMontage)
	{
		return;
	}
	ActiveKnockDownMontage = nullptr;

	if (bUsingUnifiedMontage)
	{
		if (!bInterrupted || ActiveStage == EKnockDownStage::Ending || bLoopMinimumElapsed)
		{
			FinishKnockDownNormally();
		}
		return;
	}

	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;
	if (!Profile)
	{
		FinishKnockDownNormally();
		return;
	}

	if (Montage == Profile->KnockDownStartMontage)
	{
		StartLegacyKnockDownLoop();
	}
	else if (Montage == Profile->KnockDownLoopMontage)
	{
		TryFinishKnockDownLoop();
		if (IsActive() && !bIsEnding && ActiveStage != EKnockDownStage::Ending && !ActiveKnockDownMontage)
		{
			PlayLegacyKnockDownLoopMontage();
		}
	}
	else if (Montage == Profile->KnockDownEndMontage)
	{
		FinishKnockDownNormally();
	}
}

void UEscapeKnockDownAbility::FinishKnockDownNormally()
{
	if (!IsActive() || bIsEnding || !CurrentActorInfo)
	{
		return;
	}
	bFinishedNormally = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UEscapeKnockDownAbility::SetKnockDownPostureRecoveryPaused(bool bPaused)
{
	if (AActor* AvatarActor = CurrentActorInfo ? CurrentActorInfo->AvatarActor.Get() : nullptr)
	{
		if (UCombatPostureRecoveryComponent* Recovery = AvatarActor->FindComponentByClass<UCombatPostureRecoveryComponent>())
		{
			if (bPaused)
			{
				Recovery->AddRecoveryPauseReason(KnockDownPosturePauseReason);
			}
			else
			{
				Recovery->RemoveRecoveryPauseReason(KnockDownPosturePauseReason);
			}
		}
	}
}

void UEscapeKnockDownAbility::RestorePostureAfterKnockDown(const UCombatReactionProfileDataAsset* Profile)
{
	if (!Profile || !Profile->bPostureReactionEnabled ||
		!Profile->bRestorePostureOnKnockDownRecover || Profile->KnockDownRecoverPostureRatio <= 0.f)
	{
		return;
	}

	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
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

	const float TargetPosture = MaxPosture * FMath::Clamp(Profile->KnockDownRecoverPostureRatio, 0.f, 1.f);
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
		if (AActor* AvatarActor = CurrentActorInfo ? CurrentActorInfo->AvatarActor.Get() : nullptr)
		{
			if (UCombatPostureRecoveryComponent* Recovery = AvatarActor->FindComponentByClass<UCombatPostureRecoveryComponent>())
			{
				Recovery->ResetRecoveryTimers();
			}
		}
	}
}

void UEscapeKnockDownAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (bIsEnding)
	{
		return;
	}
	bIsEnding = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_LoopMinimum);
		World->GetTimerManager().ClearTimer(TimerHandle_PollReadyToEnd);
	}

	ActiveStage = EKnockDownStage::Inactive;
	bUsingUnifiedMontage = false;
	bLoopMinimumElapsed = false;
	PollStartSectionElapsedSeconds = 0.f;

	UAnimMontage* MontageToStop = ActiveKnockDownMontage;
	ActiveKnockDownMontage = nullptr;
	ACharacter* OwnerCharacter = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (bWasCancelled && MontageToStop && OwnerCharacter)
	{
		OwnerCharacter->StopAnimMontage(MontageToStop);
	}

	UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;

	// 无论自然起身还是被处决/死亡打断，均对称解除 KnockDown 架势恢复暂停锁。
	SetKnockDownPostureRecoveryPaused(false);

	// 仅在自然起身完成时恢复满架势、清除 Executable 并重臂下一轮破势/倒地（1397e1b 不变量）。
	if (!bWasCancelled && bFinishedNormally && ASC)
	{
		RestorePostureAfterKnockDown(ASC->GetReactionProfile());
	}

	if (ASC)
	{
		ASC->ReleaseHardControlMoveLock(KnockDownMoveLockReason);
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);

	if (!bWasCancelled && bFinishedNormally && OwnerCharacter)
	{
		if (UCombatActionArbiterComponent* Arbiter = OwnerCharacter->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->ExitPassiveReactionState(EMasterCombatState::KnockDown);
		}
	}
}

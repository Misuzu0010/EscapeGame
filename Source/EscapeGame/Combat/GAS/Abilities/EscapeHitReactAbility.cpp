#include "Combat/GAS/Abilities/EscapeHitReactAbility.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	const FName HitReactMoveLockReason(TEXT("HitReact"));
}

UEscapeHitReactAbility::UEscapeHitReactAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Reaction_HitReact);
	SetAssetTags(AssetTags);

	// 取消所有活跃主动战斗能力（Ability.Combat.*），不误伤同层或高优先级被动反应（Ability.Reaction.*）。
	CancelAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Combat);

	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Lock_PhaseTransition);

	auto AddEventTrigger = [this](const FGameplayTag& EventTag)
	{
		FAbilityTriggerData& Trigger = AbilityTriggers.AddDefaulted_GetRef();
		Trigger.TriggerTag = EventTag;
		Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	};
	AddEventTrigger(EscapeGameplayTags::Event_Combat_Reaction_Hit);
	AddEventTrigger(EscapeGameplayTags::Event_Combat_Reaction_HitBreak);
	AddEventTrigger(EscapeGameplayTags::Event_Combat_Reaction_Parried);
}

void UEscapeHitReactAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	bIsEnding = false;
	bFinishedNormally = false;
	bResumeAirLargeHitOnNormalEnd = false;
	ActiveReactionMontage = nullptr;
	ActiveAirLargeHitMontage = nullptr;
	AirLargeHitStage = EAirLargeHitStage::Inactive;
	OwnedReactionStateTag = FGameplayTag::EmptyTag;
	SecondaryReactionTag = FGameplayTag::EmptyTag;

	ACharacter* OwnerCharacter = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	if (!OwnerCharacter || !ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	const UCombatDamageReactionEventPayload* Payload = TriggerEventData
		? Cast<UCombatDamageReactionEventPayload>(TriggerEventData->OptionalObject.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC->GetReactionProfile();

	// 根据事件标签或载荷决定反应子类型。
	EDamageReactionType ReactionType = EDamageReactionType::Hit;
	if (Payload)
	{
		ReactionType = Payload->Selection.ReactionType;
		bResumeAirLargeHitOnNormalEnd = Payload->bResumeAirLargeHitAfterHitBreak;
	}
	else if (TriggerEventData)
	{
		if (TriggerEventData->EventTag == EscapeGameplayTags::Event_Combat_Reaction_HitBreak)
		{
			ReactionType = EDamageReactionType::HitBreak;
		}
		else if (TriggerEventData->EventTag == EscapeGameplayTags::Event_Combat_Reaction_Parried)
		{
			ReactionType = EDamageReactionType::Block;
		}
	}

	ActiveReactionType = ReactionType;
	const bool bIsBlock = (ReactionType == EDamageReactionType::Block);
	const bool bIsHitBreak = (ReactionType == EDamageReactionType::HitBreak);

	// 1. 精确授予对应的规范状态标签（绝不授予 State.Debuff.Stun，避免触发 ABP MainLocomotion::Stunned）。
	if (bIsBlock)
	{
		OwnedReactionStateTag = EscapeGameplayTags::State_Debuff_Parried;
		SecondaryReactionTag = EscapeGameplayTags::State_Status_Blocking;
	}
	else if (bIsHitBreak)
	{
		OwnedReactionStateTag = EscapeGameplayTags::State_Debuff_HitBreak;
	}
	else
	{
		OwnedReactionStateTag = EscapeGameplayTags::State_Control_HitReact;
	}

	if (OwnedReactionStateTag.IsValid())
	{
		ASC->AddLooseGameplayTag(OwnedReactionStateTag);
	}
	if (SecondaryReactionTag.IsValid())
	{
		ASC->AddLooseGameplayTag(SecondaryReactionTag);
	}

	ASC->AcquireHardControlMoveLock(HitReactMoveLockReason);

	// 2. 空中大型受击三段链分支（ToAir -> FloorLoop -> FloorEnd，由动画完成驱动结束）。
	const bool bAirborneLargeHit = Payload &&
		(Payload->Selection.bAirborneLargeHit || Payload->bResumeAirLargeHitAtFloorLoop);
	if (bAirborneLargeHit && !bIsBlock && !bIsHitBreak && Profile && Profile->HasValidAirLargeHitChain())
	{
		StartAirLargeHitChain(Profile, Payload->bResumeAirLargeHitAtFloorLoop);
		if (AirLargeHitStage != EAirLargeHitStage::Inactive)
		{
			return;
		}
	}

	// 3. 常规受击 / 破势 / 被弹反后摇的蒙太奇与时长计算（完整保留 1397e1b 的自动跟随蒙太奇时长规则）。
	const float ConfiguredHitDuration = Profile ? Profile->HitReactionDuration : 0.2f;
	const float ConfiguredHitBreakDuration = Profile ? Profile->HitBreakDuration : 0.5f;
	const float ConfiguredBlockDuration = Profile ? Profile->BlockRecoveryDuration : 0.f;

	float Duration = (bIsBlock || bIsHitBreak)
		? (ConfiguredHitBreakDuration > 0.f ? ConfiguredHitBreakDuration : 0.5f)
		: ConfiguredHitDuration;

	ActiveReactionMontage = Payload ? Payload->Selection.ReactionMontage.Get() : nullptr;
	if (!ActiveReactionMontage && Profile)
	{
		if (bIsBlock)
		{
			ActiveReactionMontage = Profile->BlockHitBreakMontage.Get();
		}
		else if (bIsHitBreak)
		{
			ActiveReactionMontage = Profile->HitBreakMontage.Get();
		}
	}

	if (ActiveReactionMontage)
	{
		float PlayDuration = 0.f;
		if (bIsBlock || bIsHitBreak)
		{
			if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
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
			UE_LOG(LogTemp, Warning, TEXT("GAS 受击 Montage 播放失败：Owner=%s, Reaction=%s, Montage=%s；硬直仍按配置时长结束。"),
				*GetNameSafe(OwnerCharacter),
				*UEnum::GetValueAsString(ReactionType),
				*GetNameSafe(ActiveReactionMontage));
			ActiveReactionMontage = nullptr;
		}
		else if (bIsBlock || (bIsHitBreak && ConfiguredHitBreakDuration <= 0.f))
		{
			// 自动模式使用完整蒙太奇的实际时长（含 RateScale 折算与起身恢复段），不在半途硬切回待机。
			Duration = PlayDuration;
		}
	}

	if (bIsBlock && ConfiguredBlockDuration > 0.f)
	{
		Duration = ConfiguredBlockDuration;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			TimerHandle_HitReaction,
			this,
			&UEscapeHitReactAbility::OnHitReactionTimerElapsed,
			FMath::Max(0.01f, Duration),
			false);
	}
	else
	{
		OnHitReactionTimerElapsed();
	}
}

void UEscapeHitReactAbility::OnHitReactionTimerElapsed()
{
	if (!IsActive() || bIsEnding || !CurrentActorInfo)
	{
		return;
	}
	bFinishedNormally = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UEscapeHitReactAbility::StartAirLargeHitChain(
	const UCombatReactionProfileDataAsset* Profile,
	bool bResumeAtFloorLoop)
{
	ACharacter* OwnerCharacter = CurrentActorInfo ? Cast<ACharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (!OwnerCharacter || !Movement || !Profile || !Profile->AirLargeHitFloorLoopMontage || !Profile->AirLargeHitFloorEndMontage)
	{
		ClearAirLargeHitChain(false);
		return;
	}

	if (bResumeAtFloorLoop)
	{
		if (Movement->IsMovingOnGround())
		{
			PlayAirLargeHitStage(Profile->AirLargeHitFloorEndMontage, EAirLargeHitStage::FloorEnd);
		}
		else
		{
			PlayAirLargeHitStage(Profile->AirLargeHitFloorLoopMontage, EAirLargeHitStage::FloorLoop);
		}
	}
	else if (Profile->AirLargeHitToAirMontage)
	{
		PlayAirLargeHitStage(Profile->AirLargeHitToAirMontage, EAirLargeHitStage::ToAir);
	}
	else
	{
		PlayAirLargeHitStage(Profile->AirLargeHitFloorLoopMontage, EAirLargeHitStage::FloorLoop);
	}
}

void UEscapeHitReactAbility::PlayAirLargeHitStage(UAnimMontage* Montage, EAirLargeHitStage Stage)
{
	ACharacter* OwnerCharacter = CurrentActorInfo ? Cast<ACharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
	if (!OwnerCharacter || !Montage || !IsActive() || bIsEnding)
	{
		ClearAirLargeHitChain(false);
		return;
	}

	AirLargeHitStage = Stage;
	ActiveAirLargeHitMontage = Montage;
	const float PlayDuration = OwnerCharacter->PlayAnimMontage(Montage);
	if (PlayDuration <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS 空中 Large Hit Montage 播放失败：Owner=%s, Montage=%s。"),
			*GetNameSafe(OwnerCharacter), *GetNameSafe(Montage));
		ClearAirLargeHitChain(false);
		OnHitReactionTimerElapsed();
		return;
	}

	if (UAnimInstance* AnimInstance = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		if (AirLargeHitStage == EAirLargeHitStage::ToAir || AirLargeHitStage == EAirLargeHitStage::FloorLoop)
		{
			// 在 BlendingOut 阶段交叉切入下一段，消除切段瞬间露出底层 Idle 姿势。
			FOnMontageBlendingOutStarted BlendingOutDelegate;
			BlendingOutDelegate.BindUObject(this, &UEscapeHitReactAbility::OnAirLargeHitMontageBlendingOut);
			AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, Montage);
		}

		FOnMontageEnded MontageEndedDelegate;
		MontageEndedDelegate.BindUObject(this, &UEscapeHitReactAbility::OnAirLargeHitMontageEnded);
		AnimInstance->Montage_SetEndDelegate(MontageEndedDelegate, Montage);
	}

	if (UWorld* World = GetWorld())
	{
		if (AirLargeHitStage == EAirLargeHitStage::FloorLoop)
		{
			World->GetTimerManager().SetTimer(
				TimerHandle_AirLandingPoll,
				this,
				&UEscapeHitReactAbility::PollAirLargeHitLanding,
				1.f / 60.f,
				true);
		}
		else
		{
			World->GetTimerManager().ClearTimer(TimerHandle_AirLandingPoll);
		}
	}
}

void UEscapeHitReactAbility::PollAirLargeHitLanding()
{
	if (!IsActive() || bIsEnding || AirLargeHitStage != EAirLargeHitStage::FloorLoop)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TimerHandle_AirLandingPoll);
		}
		return;
	}

	ACharacter* OwnerCharacter = CurrentActorInfo ? Cast<ACharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround() || !Profile || !Profile->AirLargeHitFloorEndMontage)
	{
		return;
	}

	UAnimMontage* LoopMontage = ActiveAirLargeHitMontage;
	ActiveAirLargeHitMontage = nullptr;
	if (LoopMontage && OwnerCharacter)
	{
		OwnerCharacter->StopAnimMontage(LoopMontage);
	}
	PlayAirLargeHitStage(Profile->AirLargeHitFloorEndMontage, EAirLargeHitStage::FloorEnd);
}

void UEscapeHitReactAbility::OnAirLargeHitMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (bInterrupted || !IsActive() || bIsEnding ||
		Montage != ActiveAirLargeHitMontage || AirLargeHitStage == EAirLargeHitStage::Inactive)
	{
		return;
	}

	if (AirLargeHitStage == EAirLargeHitStage::ToAir || AirLargeHitStage == EAirLargeHitStage::FloorLoop)
	{
		OnAirLargeHitMontageEnded(Montage, false);
	}
}

void UEscapeHitReactAbility::OnAirLargeHitMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bIsEnding ||
		Montage != ActiveAirLargeHitMontage || AirLargeHitStage == EAirLargeHitStage::Inactive)
	{
		return;
	}

	ActiveAirLargeHitMontage = nullptr;
	if (bInterrupted)
	{
		ClearAirLargeHitChain(false);
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	ACharacter* OwnerCharacter = CurrentActorInfo ? Cast<ACharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
	UCharacterMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	UEscapeAbilitySystemComponent* ASC = CurrentActorInfo
		? Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	const UCombatReactionProfileDataAsset* Profile = ASC ? ASC->GetReactionProfile() : nullptr;
	if (!Movement || !Profile)
	{
		ClearAirLargeHitChain(false);
		OnHitReactionTimerElapsed();
		return;
	}

	if (AirLargeHitStage == EAirLargeHitStage::ToAir)
	{
		if (Movement->IsMovingOnGround() && Profile->AirLargeHitFloorEndMontage)
		{
			PlayAirLargeHitStage(Profile->AirLargeHitFloorEndMontage, EAirLargeHitStage::FloorEnd);
		}
		else if (Profile->AirLargeHitFloorLoopMontage)
		{
			PlayAirLargeHitStage(Profile->AirLargeHitFloorLoopMontage, EAirLargeHitStage::FloorLoop);
		}
		else
		{
			ClearAirLargeHitChain(false);
			OnHitReactionTimerElapsed();
		}
	}
	else if (AirLargeHitStage == EAirLargeHitStage::FloorLoop)
	{
		PollAirLargeHitLanding();
		if (AirLargeHitStage == EAirLargeHitStage::FloorLoop && !ActiveAirLargeHitMontage && Profile->AirLargeHitFloorLoopMontage)
		{
			PlayAirLargeHitStage(Profile->AirLargeHitFloorLoopMontage, EAirLargeHitStage::FloorLoop);
		}
	}
	else if (AirLargeHitStage == EAirLargeHitStage::FloorEnd)
	{
		ClearAirLargeHitChain(false);
		OnHitReactionTimerElapsed();
	}
}

void UEscapeHitReactAbility::ClearAirLargeHitChain(bool bStopMontage)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_AirLandingPoll);
	}
	UAnimMontage* MontageToStop = ActiveAirLargeHitMontage;
	ActiveAirLargeHitMontage = nullptr;
	AirLargeHitStage = EAirLargeHitStage::Inactive;

	if (bStopMontage && MontageToStop)
	{
		if (ACharacter* OwnerCharacter = CurrentActorInfo ? Cast<ACharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr)
		{
			OwnerCharacter->StopAnimMontage(MontageToStop);
		}
	}
}

void UEscapeHitReactAbility::EndAbility(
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

	const EDamageReactionType LeavingType = ActiveReactionType;
	const bool bShouldResumeAirLargeHit = bResumeAirLargeHitOnNormalEnd && bFinishedNormally && !bWasCancelled;
	bResumeAirLargeHitOnNormalEnd = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_HitReaction);
	}

	ClearAirLargeHitChain(true);

	UAnimMontage* MontageToStop = ActiveReactionMontage;
	ActiveReactionMontage = nullptr;
	ACharacter* OwnerCharacter = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (MontageToStop && OwnerCharacter)
	{
		OwnerCharacter->StopAnimMontage(MontageToStop);
	}

	UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	if (ASC)
	{
		if (OwnedReactionStateTag.IsValid())
		{
			ASC->RemoveLooseGameplayTag(OwnedReactionStateTag);
		}
		if (SecondaryReactionTag.IsValid())
		{
			ASC->RemoveLooseGameplayTag(SecondaryReactionTag);
		}
		ASC->ReleaseHardControlMoveLock(HitReactMoveLockReason);
	}

	OwnedReactionStateTag = FGameplayTag::EmptyTag;
	SecondaryReactionTag = FGameplayTag::EmptyTag;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);

	// 仅在自然结束时通知仲裁器退回中立主态；被高优反应/闪避取消时由抢占方接管主态。
	if (!bWasCancelled && bFinishedNormally && OwnerCharacter)
	{
		if (UCombatActionArbiterComponent* Arbiter = OwnerCharacter->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			const EMasterCombatState ExpectedLeavingState =
				(LeavingType == EDamageReactionType::Block || LeavingType == EDamageReactionType::HitBreak)
				? EMasterCombatState::Stunned
				: EMasterCombatState::HitReact;
			Arbiter->ExitPassiveReactionState(ExpectedLeavingState);
		}

		// 若此前破势打断了空中大型受击链且当前仍在空中，通过 GameplayEvent 无缝续播 FloorLoop。
		if (bShouldResumeAirLargeHit && ASC)
		{
			UCombatDamageReactionEventPayload* ResumePayload = NewObject<UCombatDamageReactionEventPayload>(ASC);
			ResumePayload->Selection.ReactionType = EDamageReactionType::Hit;
			ResumePayload->Selection.HitSize = ECombatHitSize::Large;
			ResumePayload->Selection.bAirborneLargeHit = true;
			ResumePayload->bResumeAirLargeHitAtFloorLoop = true;

			FGameplayEventData EventData;
			EventData.EventTag = EscapeGameplayTags::Event_Combat_Reaction_Hit;
			EventData.Target = OwnerCharacter;
			EventData.OptionalObject = ResumePayload;
			if (UCombatActionArbiterComponent* Arbiter = OwnerCharacter->FindComponentByClass<UCombatActionArbiterComponent>())
			{
				Arbiter->EnterPassiveReactionState(EDamageReactionType::Hit, FGameplayTag::EmptyTag, nullptr, 0.f, false);
			}
			ASC->HandleGameplayEvent(EventData.EventTag, &EventData);
		}
	}
}

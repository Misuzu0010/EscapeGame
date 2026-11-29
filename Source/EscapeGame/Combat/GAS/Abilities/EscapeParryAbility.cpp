#include "Combat/GAS/Abilities/EscapeParryAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimMontage.h"
#include "AbilitySystemInterface.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Interfaces/EscapeCombatDamageable.h"

UEscapeParryAbility::UEscapeParryAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Combat_Parry);
	SetAssetTags(AssetTags);

	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Parrying);

	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Rolling);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Stance);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

bool UEscapeParryAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	OUT FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = ActorInfo
		? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
		: nullptr;
	return ASC && !ParryMontage.IsNull() && HasSufficientStamina(ASC);
}

void UEscapeParryAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC || ParryMontage.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("Parry 激活失败：ActorInfo、ASC 或 ParryMontage 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!HasSufficientStamina(ASC))
	{
		UE_LOG(LogTemp, Warning, TEXT("Parry 激活失败：当前耐力不足或 StaminaCost 非法，Cost=%.2f。"), StaminaCost);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 提前监听窗口以保留播放初始化期间的 Notify，但提交资源前不开放有效弹反。
	bParryWindowActive = false;
	bParryReady = false;
	bParrySucceeded = false;

	UAnimMontage* Montage = ParryMontage.LoadSynchronous();
	if (!Montage || Montage->GetPlayLength() <= 0.f || !ActorInfo->GetAnimInstance())
	{
		UE_LOG(LogTemp, Warning, TEXT("Parry 激活失败：ParryMontage 无效、无有效时长或 Avatar 没有 AnimInstance。"));
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f, NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeParryAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeParryAbility::HandleCombatWindowEnd);

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeParryAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeParryAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeParryAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeParryAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
	if (!IsActive() || !MontageTask)
	{
		// ReadyForActivation 播放失败时，取消回调已经结束 Ability；此时不得扣耐力。
		return;
	}

	// Montage Task 已完成激活后再扣耐力，避免播放初始化失败消耗资源。
	if (!HasSufficientStamina(ASC))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	const float StaminaBeforeCost = Attributes->GetStamina();
	if (StaminaCost > 0.f &&
		(!ASC->ApplyAttackEffectToTarget(ASC, 0.f, 0.f, StaminaCost) ||
		 Attributes->GetStamina() > StaminaBeforeCost - StaminaCost + KINDA_SMALL_NUMBER))
	{
		// 统一 Effect 可能被无敌门禁拦截数值输出；应用成功不等于实际支付成功。
		UE_LOG(LogTemp, Warning, TEXT("Parry 激活失败：耐力消耗未成功提交，Cost=%.2f。"), StaminaCost);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 属性委托可能在扣费过程中取消 Ability，不能重新注册已经结束的实例。
	if (!IsActive() || !MontageTask)
	{
		return;
	}
	bParryReady = true;
	ASC->RegisterActiveParryAbility(this);
	if (AActor* AvatarActor = GetEscapeAvatarActor())
	{
		if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->NotifyCombatAbilityActivated(
				this, EMasterCombatState::Parrying, EscapeGameplayTags::Ability_Combat_Parry);
		}
	}
	if (bParryWindowActive)
	{
		ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Parrying);
	}
}

void UEscapeParryAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	UnbindCombatDelegates();

	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveDynamic(this, &UEscapeParryAbility::HandleMontageCompleted);
		MontageTask->OnBlendOut.RemoveDynamic(this, &UEscapeParryAbility::HandleMontageBlendOut);
		MontageTask->OnInterrupted.RemoveDynamic(this, &UEscapeParryAbility::HandleMontageInterrupted);
		MontageTask->OnCancelled.RemoveDynamic(this, &UEscapeParryAbility::HandleMontageCancelled);
		// 激活回调内部失败时 Task 还未加入 Ability 的 ActiveTasks，需显式走拥有者结束路径。
		MontageTask->TaskOwnerEnded();
		MontageTask = nullptr;
	}

	// TaskOwnerEnded 使 Montage 按 bStopWhenAbilityEnds 停播，基类继续完成 GAS 收尾。
	// 提前 EndTask 会走 OnDestroy(false)，反而跳过引擎的停播逻辑。
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UEscapeParryAbility::NotifyParrySuccess(AActor* AttackerActor, const FGameplayTag& IncomingAttackTag)
{
	UEscapeAbilitySystemComponent* SelfASC = GetEscapeAbilitySystemComponent();
	if (!SelfASC || !IsActive() || !bParryReady || !bParryWindowActive || !IsValid(AttackerActor) ||
		AttackerActor == GetEscapeAvatarActor() ||
		!CanParryIncomingAttack(IncomingAttackTag) || ParryPostureDamage <= 0.f)
	{
		return false;
	}

	// 通过标准接口获取攻击者 ASC，不把弹反逻辑绑定到某一种敌人类。
	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(AttackerActor);
	UEscapeAbilitySystemComponent* AttackerASC = AbilityInterface
		? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!AttackerASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("Parry 成功处理失败：攻击者 %s 没有项目 ASC。"), *GetNameSafe(AttackerActor));
		return false;
	}

	// 弹反成功只削减攻击者 Posture；原攻击是否跳过由调用方根据 true 返回值决定。
	const TWeakObjectPtr<UEscapeAbilitySystemComponent> WeakAttackerASC(AttackerASC);
	const TWeakObjectPtr<AActor> WeakAttacker(AttackerActor);
	const UEscapeAttributeSet* AttackerAttributes = AttackerASC->GetSet<UEscapeAttributeSet>();
	const float OldPosture = AttackerAttributes ? AttackerAttributes->GetPosture() : 0.f;
	if (!SelfASC->ApplyAttackEffectToTarget(
		AttackerASC, 0.f, ParryPostureDamage, 0.f))
	{
		return false;
	}
	// 属性回调可能改变参与者；弹反判定已成立，后摇只通知仍有效的攻击者。
	bParrySucceeded = true;
	if (AActor* AvatarActor = GetEscapeAvatarActor())
	{
		if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->NotifyParrySucceeded();
		}
	}
	AttackerActor = WeakAttacker.Get();
	AttackerASC = WeakAttackerASC.Get();
	AttackerAttributes = AttackerASC ? AttackerASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (AttackerAttributes && AttackerActor && AttackerActor->Implements<UEscapeCombatDamageable>())
	{
		FCombatDamageContext DamageContext;
		DamageContext.PostureDamageValue = ParryPostureDamage;
		DamageContext.InstigatorActor = GetEscapeAvatarActor();
		DamageContext.TargetActor = AttackerActor;
		DamageContext.ActionTag = EscapeGameplayTags::Ability_Combat_Parry;
		FCombatDamageResult DamageResult;
		DamageResult.ActualPostureDamage = FMath::Max(0.f, OldPosture - AttackerAttributes->GetPosture());
		DamageResult.bPostureDamageApplied = DamageResult.ActualPostureDamage > 0.f;
		// 即使架势已经为零，成功弹反仍可触发配置好的攻击后摇。
		IEscapeCombatDamageable::Execute_RequestDamageReaction(AttackerActor, DamageContext, DamageResult);
	}

	return true;
}

bool UEscapeParryAbility::CanParryIncomingAttack(const FGameplayTag& IncomingAttackTag) const
{
	// 玩家自身轻重连段、跳劈、弹反与处决技能不触发弹反；其余 Boss/敌兵攻击及未标记的旧攻击均允许判定。
	if (IncomingAttackTag.MatchesTag(EscapeGameplayTags::Ability_Combat_LightCombo) ||
		IncomingAttackTag.MatchesTag(EscapeGameplayTags::Ability_Combat_PowerAttack) ||
		IncomingAttackTag.MatchesTag(EscapeGameplayTags::Ability_Combat_AirAttack) ||
		IncomingAttackTag.MatchesTag(EscapeGameplayTags::Ability_Combat_Parry) ||
		IncomingAttackTag.MatchesTag(EscapeGameplayTags::Ability_Combat_Execution))
	{
		return false;
	}
	return true;
}

bool UEscapeParryAbility::HasSufficientStamina(const UEscapeAbilitySystemComponent* ASC) const
{
	if (!ASC || StaminaCost < 0.f)
	{
		return false;
	}

	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	return Attributes && Attributes->GetStamina() >= StaminaCost;
}

void UEscapeParryAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeParryAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeParryAbility::HandleCombatWindowEnd);
		ASC->UnregisterActiveParryAbility(this);
		if (bParryReady && bParryWindowActive)
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Parrying);
		}
	}
	bParryWindowActive = false;
	bParryReady = false;
}

void UEscapeParryAbility::HandleMontageCompleted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeParryAbility::HandleMontageBlendOut()
{
	if (AActor* AvatarActor = GetEscapeAvatarActor())
	{
		if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->NotifyActiveActionBlendOut(this);
		}
	}
}

void UEscapeParryAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeParryAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeParryAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	if (IsActive() && WindowTag == EscapeGameplayTags::Window_Combat_Parry && !bParryWindowActive)
	{
		// 动画 NotifyState 是弹反有效帧的唯一来源。
		bParryWindowActive = true;
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent(); ASC && bParryReady)
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Parrying);
		}
	}
}

void UEscapeParryAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_Parry && bParryWindowActive)
	{
		bParryWindowActive = false;
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent(); ASC && bParryReady)
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Parrying);
		}
	}
}

#include "Combat/GAS/Abilities/EscapePowerAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Character/Components/StateMachineComponent.h"
#include "Character/EscapeGameCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EscapeGame.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Interfaces/EscapeCombatDamageable.h"

UEscapePowerAttackAbility::UEscapePowerAttackAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Combat_PowerAttack);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	// 重击占用攻击 Montage Slot 时，GAS 负责成对阻止和解锁新轻击。
	BlockAbilitiesWithTag.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Rolling);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Parrying);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
}

bool UEscapePowerAttackAbility::RequiresLockedTarget() const
{
	return GetClass()->GetDefaultObject<UEscapePowerAttackAbility>()->bRequireLockedTarget;
}

bool UEscapePowerAttackAbility::RequiresPowerAttackReadyTag() const
{
	return GetClass()->GetDefaultObject<UEscapePowerAttackAbility>()->bRequirePowerAttackReadyTag;
}

bool UEscapePowerAttackAbility::HasSufficientStamina(const UEscapeAbilitySystemComponent* ASC) const
{
	if (!ASC || StaminaCost < 0.f)
	{
		return false;
	}
	if (StaminaCost <= 0.f)
	{
		return true;
	}

	const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>();
	return Attributes && Attributes->GetStamina() >= StaminaCost;
}

bool UEscapePowerAttackAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	OUT FGameplayTagContainer* OptionalRelevantTags) const
{
	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const bool bNeedsTarget = RequiresLockedTarget();
	const auto Reject = [this, AvatarActor, bNeedsTarget](const TCHAR* Reason)
	{
		UE_LOG(LogEscapeGame, Log, TEXT("[重击] Ability 起手拒绝：%s。角色=%s，能力类=%s，检查对象=%s，Montage=%s，生效锁定配置=%d，实例锁定值=%d。"),
			Reason, *GetNameSafe(AvatarActor), *GetPathNameSafe(GetClass()),
			HasAnyFlags(RF_ClassDefaultObject) ? TEXT("类默认对象") : TEXT("运行时实例"),
			*PowerAttackMontage.ToString(), bNeedsTarget, bRequireLockedTarget);
		return false;
	};

	if (Cast<ACharacter>(AvatarActor) && PowerAttackMontage.IsNull())
	{
		return Reject(TEXT("重击 Montage 未配置"));
	}
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		// 只读失败时的现场，不重复运行蓝图或消耗检查。
		const UStateMachineComponent* StateMachine = AvatarActor ? AvatarActor->FindComponentByClass<UStateMachineComponent>() : nullptr;
		const FGameplayAbilitySpec* Spec = AbilitySystem ? AbilitySystem->FindAbilitySpecFromHandle(Handle) : nullptr;
		const FString Reason = FString::Printf(TEXT("基类门禁未通过：状态=%s，权限允许=%d，ASC有效=%d，Spec有效=%d，GAS输入抑制=%d，输入ID阻止=%d，ASC拥有标签=[%s]，ASC阻止能力标签=[%s]，失败标签=[%s]"),
			StateMachine ? *UEnum::GetValueAsString(StateMachine->GetCurrentState()) : TEXT("None"),
			AvatarActor && ShouldActivateAbility(AvatarActor->GetLocalRole()), AbilitySystem != nullptr, Spec != nullptr,
			AbilitySystem && AbilitySystem->GetUserAbilityActivationInhibited(),
			Spec && AbilitySystem->IsAbilityInputBlocked(Spec->InputID),
			AbilitySystem ? *AbilitySystem->GetOwnedGameplayTags().ToStringSimple() : TEXT(""),
			AbilitySystem ? *AbilitySystem->GetBlockedAbilityTags().ToStringSimple() : TEXT(""),
			OptionalRelevantTags ? *OptionalRelevantTags->ToStringSimple() : TEXT(""));
		return Reject(*Reason);
	}

	const UEscapeAbilitySystemComponent* ASC = Cast<UEscapeAbilitySystemComponent>(AbilitySystem);
	if (!ASC)
	{
		return Reject(TEXT("角色未使用 EscapeAbilitySystemComponent"));
	}
	if (RequiresPowerAttackReadyTag() && !ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady))
	{
		return Reject(TEXT("重击资格不存在或已过期"));
	}
	if (!HasSufficientStamina(ASC))
	{
		return Reject(TEXT("当前耐力不足以发动重击"));
	}
	// 当配置仍使用旧轻击四段出口模式时保持轻击接管门禁；独立 R2 允许由连击窗口或中立态直接切入。
	if (RequiresPowerAttackReadyTag() && !ASC->CanStartPowerAttack())
	{
		return Reject(TEXT("当前轻击不允许重击接管"));
	}

	if (!bNeedsTarget)
	{
		return AvatarActor != nullptr || Reject(TEXT("Avatar 无效"));
	}
	// 配置要求锁定时，目标必须满足接口、距离和前方角度；无效目标不消费资格。
	const UCombatTargetingComponent* Targeting = AvatarActor
		? AvatarActor->FindComponentByClass<UCombatTargetingComponent>()
		: nullptr;
	AActor* TargetActor = Targeting ? Targeting->GetCurrentTarget() : nullptr;
	if (!Targeting || !IsValidPowerAttackTarget(AvatarActor, TargetActor))
	{
		return Reject(TEXT("锁定目标缺失或不满足重击条件"));
	}

	return true;
}

void UEscapePowerAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bEndingAttack = false;
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC || PowerAttackMontage.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("PowerAttack 激活失败：ActorInfo、ASC 或 Montage 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if ((RequiresPowerAttackReadyTag() && (!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) || !ASC->CanStartPowerAttack())) ||
		!HasSufficientStamina(ASC))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveDamageMultiplier = DamageMultiplier;
	ActivePostureDamage = PostureDamage;
	AActor* AvatarActor = ActorInfo->AvatarActor.Get();
	UCombatActionArbiterComponent* Arbiter = AvatarActor
		? AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr;
	const bool bFromStanceOrReady =
		(Arbiter && Arbiter->IsDerivedFromStance()) ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) ||
		ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Stance);
	if (bFromStanceOrReady)
	{
		ActiveDamageMultiplier += StanceDamageMultiplierBonus;
		ActivePostureDamage += StancePostureDamageBonus;
	}
	if (Arbiter)
	{
		Arbiter->ClearDerivedFromStance();
	}
	const bool bNeedsTarget = RequiresLockedTarget();
	const UCombatTargetingComponent* Targeting = bNeedsTarget && AvatarActor
		? AvatarActor->FindComponentByClass<UCombatTargetingComponent>()
		: nullptr;
	AActor* TargetActor = Targeting ? Targeting->GetCurrentTarget() : nullptr;
	if (!IsValid(AvatarActor) || (bNeedsTarget && (!Targeting || !IsValidPowerAttackTarget(AvatarActor, TargetActor))))
	{
		UE_LOG(LogTemp, Warning, TEXT("PowerAttack 激活失败：角色无效或锁定目标不满足配置。Target=%s。"), *GetNameSafe(TargetActor));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAnimMontage* Montage = PowerAttackMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("PowerAttack 激活失败：Montage 加载失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 同步加载 Montage 期间目标可能死亡或离开判定范围；消费 Ready 前再做一次门禁。
	if (bNeedsTarget)
	{
		TargetActor = Targeting->GetCurrentTarget();
		if (!IsValidPowerAttackTarget(AvatarActor, TargetActor))
		{
			UE_LOG(LogTemp, Warning, TEXT("PowerAttack 激活失败：消费 Ready 前目标已失效。Target=%s。"), *GetNameSafe(TargetActor));
			EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
			return;
		}
	}

	// 仅在第四段出口接管轻击，先让旧 Ability 对称关闭窗口、检测和 Montage Task。
	FGameplayTagContainer CancelTags;
	CancelTags.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	CancelTags.AddTag(EscapeGameplayTags::Ability_Combat_Stance);
	ASC->CancelAbilities(&CancelTags);
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	if (Arbiter)
	{
		Arbiter->NotifyCombatAbilityActivated(
			this, EMasterCombatState::Attacking, EscapeGameplayTags::Ability_Combat_PowerAttack);
	}
	PowerAttackTarget = TargetActor;
	ActivePowerAttackMontage = Montage;
	ASC->OnMeleeDetectionWindowBegin.AddDynamic(this, &UEscapePowerAttackAbility::HandleMeleeDetectionWindowBegin);
	ASC->OnMeleeDetectionWindowEnd.AddDynamic(this, &UEscapePowerAttackAbility::HandleMeleeDetectionWindowEnd);

	// 闪避取消窗口覆盖淡出尾段，继续接收中断以清理当前攻击。
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f, NAME_None, true, 1.f, 0.f, true);
	if (!MontageTask)
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapePowerAttackAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();

	// 任务启动可能同步失败并结束技能，只有实际占用 Montage 时才提交资格与扣耐。
	if (IsActive() && !bEndingAttack && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == Montage)
	{
		ASC->ClearPowerAttackReady();
		if (StaminaCost > 0.f)
		{
			ASC->ApplyAttackEffectToTarget(ASC, 0.f, 0.f, StaminaCost);
		}
		UE_LOG(LogEscapeGame, Log, TEXT("[重击] Montage 已开始播放。角色=%s，Montage=%s。"),
			*GetNameSafe(AvatarActor), *GetNameSafe(Montage));
	}
	else
	{
		UE_LOG(LogEscapeGame, Warning, TEXT("[重击] GAS 已进入激活，但 Montage 未开始播放。角色=%s，Montage=%s。"),
			*GetNameSafe(AvatarActor), *GetNameSafe(Montage));
		if (IsActive() && !bEndingAttack)
		{
			EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		}
	}
}

void UEscapePowerAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (ScopeLockCount > 0)
	{
		// 保留 GAS 的延迟结束机制，解锁后再执行本 Ability 的完整收尾。
		Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
		return;
	}
	if (bEndingAttack)
	{
		return;
	}
	bEndingAttack = true;
	UnbindCombatDelegates();
	EndActiveAttack();
	if (MontageTask)
	{
		MontageTask->OnCompleted.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleMontageCompleted);
		MontageTask->OnBlendOut.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleMontageBlendOut);
		MontageTask->OnInterrupted.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleMontageInterrupted);
		MontageTask->OnCancelled.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleMontageCancelled);
		// 先停止检测再停播，旧 Notify 无法重新打开本次攻击。
		MontageTask->TaskOwnerEnded();
		MontageTask = nullptr;
	}
	ActivePowerAttackMontage = nullptr;
	PowerAttackTarget.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UEscapePowerAttackAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnMeleeDetectionWindowBegin.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleMeleeDetectionWindowBegin);
		ASC->OnMeleeDetectionWindowEnd.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleMeleeDetectionWindowEnd);
	}
}

void UEscapePowerAttackAbility::EndActiveAttack()
{
	if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor()))
	{
		if (Character->AttackRuntimeComp && ActiveAttackHandle.IsValid())
		{
			Character->AttackRuntimeComp->EndAttack(ActiveAttackHandle);
		}
	}
	ActiveAttackHandle = FEscapeAttackHandle();
	ActiveDetectionMesh.Reset();
	ActiveDetectionAnimation.Reset();
	ActiveMontageInstanceId = INDEX_NONE;
}

void UEscapePowerAttackAbility::HandleMontageCompleted()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapePowerAttackAbility::HandleMontageBlendOut()
{
	if (AActor* AvatarActor = GetEscapeAvatarActor())
	{
		if (UCombatActionArbiterComponent* Arbiter = AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>())
		{
			Arbiter->NotifyActiveActionBlendOut(this);
		}
	}
}

void UEscapePowerAttackAbility::HandleMontageInterrupted()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapePowerAttackAbility::HandleMontageCancelled()
{
	if (IsActive() && !bEndingAttack && CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapePowerAttackAbility::HandleMeleeDetectionWindowBegin(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor());
	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	const bool bNeedsTarget = RequiresLockedTarget();
	if (!IsActive() || bEndingAttack || !Character || !OwnerASC || !Character->AttackRuntimeComp || !IsValid(SourceMesh) ||
		SourceMesh != Character->GetMesh() || !Animation || MontageInstanceId == INDEX_NONE ||
		Animation != ActivePowerAttackMontage.Get() || (bNeedsTarget && !PowerAttackTarget.IsValid()) ||
		OwnerASC->GetAnimatingAbility() != this || OwnerASC->GetCurrentMontage() != ActivePowerAttackMontage.Get())
	{
		return;
	}
	const UAnimInstance* AnimInstance = SourceMesh->GetAnimInstance();
	const FAnimMontageInstance* MontageInstance = AnimInstance
		? AnimInstance->GetActiveInstanceForMontage(ActivePowerAttackMontage.Get()) : nullptr;
	if (!MontageInstance || MontageInstance->GetInstanceID() != MontageInstanceId)
	{
		return;
	}

	UWeaponDefinition* WeaponDefinition = Character->GetEquippedWeaponDef();
	UMeshComponent* WeaponMesh = Character->GetEquippedWeaponMesh();
	if (!WeaponDefinition || !IsValid(WeaponMesh))
	{
		UE_LOG(LogTemp, Warning, TEXT("PowerAttack 武器检测未启动：装备定义或武器 Mesh 缺失。"));
		return;
	}

	if (!ActiveAttackHandle.IsValid())
	{
		FEscapeAttackContext Context;
		Context.Attacker = Character;
		Context.DamageCauser = WeaponMesh->GetOwner();
		Context.SourceASC = OwnerASC;
		Context.ActionTag = AbilityTag;
		Context.IncomingAttackTag = EscapeGameplayTags::Ability_Combat_PowerAttack;
		Context.DamageTypeTag = WeaponDefinition->DamageTypeTag;
		Context.DamageMultiplier = ActiveDamageMultiplier;
		Context.PostureDamage = ActivePostureDamage;
		Context.HitSize = HitSize;
		Context.bRestrictToTarget = bNeedsTarget;
		Context.RestrictedTarget = PowerAttackTarget;
		const TWeakObjectPtr<AActor> WeakAvatar(Character);
		const TWeakObjectPtr<AActor> WeakTarget(PowerAttackTarget.Get());
		const bool bRestrictToLockedTarget = Context.bRestrictToTarget;
		const FEscapeAttackTargetGate TargetGate = FEscapeAttackTargetGate::CreateLambda(
			[this, WeakAvatar, WeakTarget, bRestrictToLockedTarget](AActor* Candidate)
			{
				return (!bRestrictToLockedTarget || Candidate == WeakTarget.Get()) &&
					IsValidPowerAttackTarget(WeakAvatar.Get(), Candidate);
			});
		ActiveAttackHandle = Character->AttackRuntimeComp->CreateAttack(
			Context, 0, FOnEscapeAttackResolved(), TargetGate);
		if (!ActiveAttackHandle.IsValid())
		{
			return;
		}
	}

	if (!Character->AttackRuntimeComp->BeginMeleeWeaponDetection(ActiveAttackHandle, WeaponMesh,
		WeaponDefinition->TraceStartSocketName, WeaponDefinition->TraceEndSocketName,
		WeaponDefinition->TraceRadius, WeaponDefinition->TraceMaxSampleSpacing,
		WeaponDefinition->TraceSoftQueryBudget))
	{
		return;
	}
	ActiveDetectionMesh = SourceMesh;
	ActiveDetectionAnimation = Animation;
	ActiveMontageInstanceId = MontageInstanceId;
}

void UEscapePowerAttackAbility::HandleMeleeDetectionWindowEnd(
	USkeletalMeshComponent* SourceMesh, UAnimSequenceBase* Animation, int32 MontageInstanceId)
{
	if (ActiveMontageInstanceId != MontageInstanceId ||
		ActiveDetectionMesh.Get() != SourceMesh || ActiveDetectionAnimation.Get() != Animation)
	{
		return;
	}
	if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetEscapeAvatarActor()))
	{
		if (Character->AttackRuntimeComp && ActiveAttackHandle.IsValid())
		{
			Character->AttackRuntimeComp->EndDetection(ActiveAttackHandle);
		}
	}
	ActiveDetectionMesh.Reset();
	ActiveDetectionAnimation.Reset();
	ActiveMontageInstanceId = INDEX_NONE;
}

bool UEscapePowerAttackAbility::IsValidPowerAttackTarget(
	const AActor* AvatarActor,
	const AActor* TargetActor) const
{
	if (!AvatarActor || !IsValid(TargetActor) || TargetActor == AvatarActor ||
		!TargetActor->Implements<UEscapeCombatDamageable>())
	{
		return false;
	}

	const IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(TargetActor);
	const UEscapeAbilitySystemComponent* TargetASC = TargetInterface
		? Cast<UEscapeAbilitySystemComponent>(TargetInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead))
	{
		return false;
	}

	const UEscapeAttributeSet* TargetAttributes = TargetASC->GetSet<UEscapeAttributeSet>();
	if (!TargetAttributes || TargetAttributes->GetHealth() <= 0.f)
	{
		return false;
	}

	const FVector ToTarget = TargetActor->GetActorLocation() - AvatarActor->GetActorLocation();
	if (ToTarget.SizeSquared() > FMath::Square(FMath::Max(0.f, TraceDistance)))
	{
		return false;
	}

	const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(70.f));
	return FVector::DotProduct(AvatarActor->GetActorForwardVector(), ToTarget.GetSafeNormal()) >= CosineLimit;
}

#include "Combat/GAS/Abilities/EscapePowerAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/Attack/EscapeAttackRuntimeComponent.h"
#include "Combat/Targeting/CombatTargetingComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Character/EscapeGameCharacter.h"
#include "Components/SkeletalMeshComponent.h"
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
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

bool UEscapePowerAttackAbility::CanActivateAbility(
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
	if (!ASC || !ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) || !ASC->CanStartPowerAttack())
	{
		return false;
	}

	if (!bRequireLockedTarget)
	{
		return ActorInfo && ActorInfo->AvatarActor.IsValid();
	}
	// 配置要求锁定时，目标必须满足接口、距离和前方角度；无效目标不消费资格。
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UCombatTargetingComponent* Targeting = AvatarActor
		? AvatarActor->FindComponentByClass<UCombatTargetingComponent>()
		: nullptr;
	AActor* TargetActor = Targeting ? Targeting->GetCurrentTarget() : nullptr;
	if (!Targeting || !IsValidPowerAttackTarget(AvatarActor, TargetActor))
	{
		return false;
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

	if (!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady) || !ASC->CanStartPowerAttack())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* AvatarActor = ActorInfo->AvatarActor.Get();
	const UCombatTargetingComponent* Targeting = bRequireLockedTarget && AvatarActor
		? AvatarActor->FindComponentByClass<UCombatTargetingComponent>()
		: nullptr;
	AActor* TargetActor = Targeting ? Targeting->GetCurrentTarget() : nullptr;
	if (!IsValid(AvatarActor) || (bRequireLockedTarget && (!Targeting || !IsValidPowerAttackTarget(AvatarActor, TargetActor))))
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
	if (bRequireLockedTarget)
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
	FGameplayTagContainer LightComboTags;
	LightComboTags.AddTag(EscapeGameplayTags::Ability_Combat_LightCombo);
	ASC->CancelAbilities(&LightComboTags);
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	// 所有前置校验和资源加载成功后才消费资格，失败激活不会浪费重击。
	ASC->ClearPowerAttackReady();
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
	if (!IsActive() || bEndingAttack || !Character || !OwnerASC || !Character->AttackRuntimeComp || !IsValid(SourceMesh) ||
		SourceMesh != Character->GetMesh() || !Animation || MontageInstanceId == INDEX_NONE ||
		Animation != ActivePowerAttackMontage.Get() || (bRequireLockedTarget && !PowerAttackTarget.IsValid()) ||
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
		Context.Damage = Damage;
		Context.PostureDamage = PostureDamage;
		Context.HitSize = HitSize;
		Context.bRestrictToTarget = bRequireLockedTarget;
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

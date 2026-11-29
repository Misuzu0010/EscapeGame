#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/EscapeCombatTraceLibrary.h"
#include "Core/EscapeGameplayTags.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "AbilitySystemInterface.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"

UEscapeBossAttackAbility::UEscapeBossAttackAbility()
{
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(EscapeGameplayTags::Ability_Combat_BossAttack);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Attacking);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

void UEscapeBossAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC || AttackMontage.IsNull())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAnimMontage* Montage = AttackMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Boss Attack 激活失败：Montage 加载失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 仅在 Ability 生命周期内接收该 Boss 动画发出的窗口与判定事件。
	ASC->OnCombatTraceRequested.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatTraceRequested);
	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowEnd);
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, FMath::Max(0.1f, PlayRate));
	if (!MontageTask)
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeBossAttackAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
}

void UEscapeBossAttackAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	UnbindCombatDelegates();
	if (MontageTask)
	{
		MontageTask->EndTask();
		MontageTask = nullptr;
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UEscapeBossAttackAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatTraceRequested.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatTraceRequested);
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeBossAttackAbility::HandleCombatWindowEnd);
	}
}

void UEscapeBossAttackAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	bAttackTraceWindowActive = WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace;
}

void UEscapeBossAttackAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		bAttackTraceWindowActive = false;
	}
}

void UEscapeBossAttackAbility::HandleMontageCompleted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeBossAttackAbility::HandleMontageBlendOut() {}

void UEscapeBossAttackAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBossAttackAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeBossAttackAbility::HandleCombatTraceRequested(FName DamageSourceBone)
{
	if (!bAttackTraceWindowActive)
	{
		return;
	}

	// 攻击目标来自行为树维护的黑板键，Ability 本身不参与目标选择决策。
	AActor* BossActor = GetEscapeAvatarActor();
	APawn* BossPawn = Cast<APawn>(BossActor);
	AAIController* AIController = BossPawn ? Cast<AAIController>(BossPawn->GetController()) : nullptr;
	AActor* TargetActor = nullptr;
	if (AIController && AIController->GetBlackboardComponent())
	{
		TargetActor = Cast<AActor>(AIController->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor")));
	}
	if (!IsValid(TargetActor) || !TargetActor->Implements<UEscapeCombatDamageable>())
	{
		return;
	}

	IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(TargetActor);
	UEscapeAbilitySystemComponent* TargetASC = TargetInterface
		? Cast<UEscapeAbilitySystemComponent>(TargetInterface->GetAbilitySystemComponent())
		: nullptr;
	UEscapeAbilitySystemComponent* OwnerASC = GetEscapeAbilitySystemComponent();
	if (!OwnerASC || !TargetASC)
	{
		return;
	}

	const FVector Start = BossActor->GetActorLocation();
	const FVector ToTarget = TargetActor->GetActorLocation() - Start;
	if (ToTarget.IsNearlyZero())
	{
		return;
	}
	const float TargetDistance = ToTarget.Size();
	if (TraceDistance > 0.f && TargetDistance > TraceDistance)
	{
		return;
	}
	if (MaxTargetAngle < 180.f)
	{
		const FVector Forward = BossActor->GetActorForwardVector().GetSafeNormal2D();
		const FVector DirectionToTarget = ToTarget.GetSafeNormal2D();
		const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxTargetAngle, 0.f, 180.f)));
		if (Forward.IsNearlyZero() || DirectionToTarget.IsNearlyZero() ||
			FVector::DotProduct(Forward, DirectionToTarget) < CosineLimit)
		{
			return;
		}
	}

	TArray<FHitResult> Hits;
	if (!UEscapeCombatTraceLibrary::SweepCombatTargets(
		GetWorld(), BossActor, Start, TargetActor->GetActorLocation(), FMath::Max(0.f, TraceRadius), Hits))
	{
		return;
	}

	// Sweep 只用于确认黑板目标在当前攻击体积中，不对其他命中 Actor 造成范围伤害。
	bool bTargetWasHit = false;
	FHitResult TargetHit;
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() == TargetActor)
		{
			bTargetWasHit = true;
			TargetHit = Hit;
			break;
		}
	}
	if (!bTargetWasHit)
	{
		return;
	}

	// 距离、角度与 Sweep 均确认命中后才允许弹反，避免攻击尚未碰到目标就触发成功。
	if (TargetASC->TryHandleIncomingAttack(BossActor, EscapeGameplayTags::Ability_Combat_BossAttack))
	{
		return;
	}

	// 根据 Effect 前后属性差构造实际结果，兼容无敌、Clamp 和零剩余架势等情况。
	const UEscapeAttributeSet* TargetAttributes = TargetASC->GetSet<UEscapeAttributeSet>();
	const float OldHealth = TargetAttributes ? TargetAttributes->GetHealth() : 0.f;
	const float OldPosture = TargetAttributes ? TargetAttributes->GetPosture() : 0.f;
	if (OwnerASC->ApplyAttackEffectToTarget(TargetASC, DamageMultiplier, PostureDamage, 0.f) && TargetAttributes)
	{
		const float ActualHealthDamage = FMath::Max(0.f, OldHealth - TargetAttributes->GetHealth());
		const float ActualPostureDamage = FMath::Max(0.f, OldPosture - TargetAttributes->GetPosture());
		if (ActualHealthDamage <= 0.f && ActualPostureDamage <= 0.f)
		{
			return;
		}

		FEscapeCombatHitResolvedData HitData;
		HitData.TargetActor = TargetActor;
		HitData.ActionTag = AbilityTag;
		HitData.DamageResult.bApplied = ActualHealthDamage > 0.f;
		HitData.DamageResult.ActualDamage = ActualHealthDamage;
		HitData.DamageResult.bKilled = TargetAttributes->GetHealth() <= 0.f && OldHealth > 0.f;
		HitData.DamageResult.ActualPostureDamage = ActualPostureDamage;
		HitData.DamageResult.bPostureDamageApplied = ActualPostureDamage > 0.f;

		FCombatDamageContext DamageContext;
		DamageContext.DamageMultiplier = DamageMultiplier;
		DamageContext.PostureDamageValue = PostureDamage;
		DamageContext.InstigatorActor = BossActor;
		DamageContext.TargetActor = TargetActor;
		DamageContext.ActionTag = AbilityTag;
		DamageContext.HitSize = HitSize;
		DamageContext.HitLocation = TargetHit.ImpactPoint;
		DamageContext.HitResult = TargetHit;
		if (DamageContext.HitLocation.IsNearlyZero())
		{
			DamageContext.HitLocation = TargetActor->GetActorLocation();
		}
		IEscapeCombatDamageable::Execute_RequestDamageReaction(TargetActor, DamageContext, HitData.DamageResult);
		OwnerASC->NotifyCombatHitResolved(HitData);
	}
}

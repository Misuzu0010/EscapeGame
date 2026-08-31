#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Combat/GAS/EscapeCombatTraceLibrary.h"
#include "Core/EscapeGameplayTags.h"
#include "Interfaces/EscapeCombatDamageable.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"

UEscapeBossAttackAbility::UEscapeBossAttackAbility()
{
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_BossAttack);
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

	if (TargetASC->TryHandleIncomingAttack(BossActor))
	{
		return;
	}

	const FVector Start = BossActor->GetActorLocation();
	const FVector ToTarget = TargetActor->GetActorLocation() - Start;
	if (ToTarget.IsNearlyZero())
	{
		return;
	}

	TArray<FHitResult> Hits;
	if (!UEscapeCombatTraceLibrary::SweepCombatTargets(
		GetWorld(), BossActor, Start, TargetActor->GetActorLocation(), 70.f, Hits))
	{
		return;
	}

	bool bTargetWasHit = false;
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() == TargetActor)
		{
			bTargetWasHit = true;
			break;
		}
	}
	if (!bTargetWasHit)
	{
		return;
	}

	const UEscapeAttributeSet* TargetAttributes = TargetASC->GetSet<UEscapeAttributeSet>();
	const float OldHealth = TargetAttributes ? TargetAttributes->GetHealth() : 0.f;
	const float OldPosture = TargetAttributes ? TargetAttributes->GetPosture() : 0.f;
	if (OwnerASC->ApplyCombatEffectToTarget(TargetASC, Damage, PostureDamage, 0.f) && TargetAttributes)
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
		OwnerASC->NotifyCombatHitResolved(HitData);
	}
}

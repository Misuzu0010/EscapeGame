#include "Combat/GAS/Abilities/EscapeBossAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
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

	if (OwnerASC->ApplyCombatEffectToTarget(TargetASC, Damage, PostureDamage, 0.f))
	{
		FEscapeCombatHitResolvedData HitData;
		HitData.TargetActor = TargetActor;
		HitData.ActionTag = AbilityTag;
		HitData.DamageResult.bApplied = true;
		HitData.DamageResult.ActualDamage = Damage;
		OwnerASC->NotifyCombatHitResolved(HitData);
	}
}

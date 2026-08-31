#include "Combat/GAS/Abilities/EscapePowerAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"

UEscapePowerAttackAbility::UEscapePowerAttackAbility()
{
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_PowerAttack);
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

	const UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	return ASC && ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady);
}

void UEscapePowerAttackAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC || PowerAttackMontage.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("PowerAttack 激活失败：ActorInfo、ASC 或 Montage 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!ASC->HasMatchingGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady))
	{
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

	ASC->RemoveLooseGameplayTag(EscapeGameplayTags::Combat_PowerAttackReady);
	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowEnd);
	ASC->OnCombatTraceRequested.AddDynamic(this, &UEscapePowerAttackAbility::HandleCombatTraceRequested);

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f);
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
	UnbindCombatDelegates();
	if (MontageTask)
	{
		MontageTask->EndTask();
		MontageTask = nullptr;
	}
	bAttackTraceWindowActive = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UEscapePowerAttackAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleCombatWindowEnd);
		ASC->OnCombatTraceRequested.RemoveDynamic(this, &UEscapePowerAttackAbility::HandleCombatTraceRequested);
	}
}

void UEscapePowerAttackAbility::HandleMontageCompleted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapePowerAttackAbility::HandleMontageBlendOut()
{
}

void UEscapePowerAttackAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapePowerAttackAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapePowerAttackAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	bAttackTraceWindowActive = WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace;
}

void UEscapePowerAttackAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_AttackTrace)
	{
		bAttackTraceWindowActive = false;
	}
}

void UEscapePowerAttackAbility::HandleCombatTraceRequested(FName DamageSourceBone)
{
	if (!bAttackTraceWindowActive)
	{
		return;
	}

	UE_LOG(LogTemp, VeryVerbose, TEXT("PowerAttack Trace 请求：Bone=%s，Damage=%.2f，PostureDamage=%.2f。"),
		*DamageSourceBone.ToString(), Damage, PostureDamage);
}

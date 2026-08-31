#include "Combat/GAS/Abilities/EscapeParryAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemInterface.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"

UEscapeParryAbility::UEscapeParryAbility()
{
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Parry);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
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

	bParryWindowActive = false;
	bParrySucceeded = false;
	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeParryAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeParryAbility::HandleCombatWindowEnd);
	ASC->RegisterActiveParryAbility(this);

	UAnimMontage* Montage = ParryMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Parry 激活失败：ParryMontage 加载失败。"));
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f);
	if (!MontageTask)
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeParryAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeParryAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeParryAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeParryAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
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
		MontageTask->EndTask();
		MontageTask = nullptr;
	}

	bParryWindowActive = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UEscapeParryAbility::NotifyParrySuccess(AActor* AttackerActor)
{
	UEscapeAbilitySystemComponent* SelfASC = GetEscapeAbilitySystemComponent();
	if (!SelfASC || !bParryWindowActive || !IsValid(AttackerActor) || ParryPostureDamage <= 0.f)
	{
		return false;
	}

	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(AttackerActor);
	UEscapeAbilitySystemComponent* AttackerASC = AbilityInterface
		? Cast<UEscapeAbilitySystemComponent>(AbilityInterface->GetAbilitySystemComponent())
		: nullptr;
	if (!AttackerASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("Parry 成功处理失败：攻击者 %s 没有项目 ASC。"), *GetNameSafe(AttackerActor));
		return false;
	}

	if (!SelfASC->ApplyCombatEffectToTarget(
		AttackerASC, 0.f, ParryPostureDamage, 0.f))
	{
		return false;
	}

	bParrySucceeded = true;
	return true;
}

void UEscapeParryAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeParryAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeParryAbility::HandleCombatWindowEnd);
		ASC->UnregisterActiveParryAbility(this);
		if (bParryWindowActive)
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Parrying);
		}
	}
	bParryWindowActive = false;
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
	if (WindowTag == EscapeGameplayTags::Window_Combat_Parry)
	{
		bParryWindowActive = true;
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Parrying);
		}
	}
}

void UEscapeParryAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_Parry)
	{
		bParryWindowActive = false;
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Parrying);
		}
	}
}

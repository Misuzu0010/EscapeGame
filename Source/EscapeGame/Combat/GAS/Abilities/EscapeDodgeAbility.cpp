#include "Combat/GAS/Abilities/EscapeDodgeAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "GameFramework/Character.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"

UEscapeDodgeAbility::UEscapeDodgeAbility()
{
	AbilityTags.AddTag(EscapeGameplayTags::Ability_Combat_Dodge);
	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
}

bool UEscapeDodgeAbility::CanActivateAbility(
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
	if (!ASC)
	{
		return false;
	}

	const bool bIsAttacking = ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Attacking);
	return !bIsAttacking || ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_DodgeCancel);
}

void UEscapeDodgeAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	if (!ActorInfo || !ASC || DodgeMontage.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：ActorInfo、ASC 或 DodgeMontage 无效。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAnimMontage* Montage = DodgeMontage.LoadSynchronous();
	if (!Montage)
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：DodgeMontage 加载失败。"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ASC->OnCombatWindowBegin.AddDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowBegin);
	ASC->OnCombatWindowEnd.AddDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowEnd);

	ApplyDodgeMovement();

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f);
	if (!MontageTask)
	{
		UnbindCombatDelegates();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (StaminaCost < 0.f || !ASC->ApplyCombatEffectToTarget(ASC, 0.f, 0.f, StaminaCost))
	{
		UE_LOG(LogTemp, Warning, TEXT("Dodge 激活失败：耐力消耗非法或应用失败，Cost=%.2f。"), StaminaCost);
		UnbindCombatDelegates();
		MontageTask->EndTask();
		MontageTask = nullptr;
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	MontageTask->OnCompleted.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageCompleted);
	MontageTask->OnBlendOut.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageBlendOut);
	MontageTask->OnInterrupted.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UEscapeDodgeAbility::HandleMontageCancelled);
	MontageTask->ReadyForActivation();
}

void UEscapeDodgeAbility::EndAbility(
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

void UEscapeDodgeAbility::UnbindCombatDelegates()
{
	if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
	{
		ASC->OnCombatWindowBegin.RemoveDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowBegin);
		ASC->OnCombatWindowEnd.RemoveDynamic(this, &UEscapeDodgeAbility::HandleCombatWindowEnd);

		if (bAddedInvincibleTag)
		{
			ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			bAddedInvincibleTag = false;
		}
	}
}

void UEscapeDodgeAbility::ApplyDodgeMovement()
{
	ACharacter* Character = Cast<ACharacter>(GetEscapeAvatarActor());
	if (!Character || DodgeLaunchStrength <= 0.f)
	{
		return;
	}

	FVector Direction = Character->GetLastMovementInputVector();
	Direction.Z = 0.f;
	if (Direction.IsNearlyZero())
	{
		Direction = Character->GetActorForwardVector();
	}

	Character->LaunchCharacter(Direction.GetSafeNormal() * DodgeLaunchStrength, true, false);
}

void UEscapeDodgeAbility::HandleMontageCompleted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UEscapeDodgeAbility::HandleMontageBlendOut()
{
}

void UEscapeDodgeAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeDodgeAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeDodgeAbility::HandleCombatWindowBegin(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_DodgeIFrame)
	{
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
		{
			ASC->AddLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
			bAddedInvincibleTag = true;
		}
	}
}

void UEscapeDodgeAbility::HandleCombatWindowEnd(FGameplayTag WindowTag)
{
	if (WindowTag == EscapeGameplayTags::Window_Combat_DodgeIFrame)
	{
		if (UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent())
		{
			if (bAddedInvincibleTag)
			{
				ASC->RemoveLooseGameplayTag(EscapeGameplayTags::State_Status_Invincible);
				bAddedInvincibleTag = false;
			}
		}
	}
}

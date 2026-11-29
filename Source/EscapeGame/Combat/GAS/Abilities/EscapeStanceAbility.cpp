#include "Combat/GAS/Abilities/EscapeStanceAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UEscapeStanceAbility::UEscapeStanceAbility()
{
	InitializeEscapeAbilityTags(EscapeGameplayTags::Ability_Combat_Stance);

	ActivationOwnedTags.AddTag(EscapeGameplayTags::Action_State_Stance);

	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dead);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Stun);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Debuff_Knockdown);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::State_Status_Executable);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Dodging);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Rolling);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_Parrying);
	ActivationBlockedTags.AddTag(EscapeGameplayTags::Action_State_UsingItem);
}

void UEscapeStanceAbility::ResolveStanceHeavyBonuses(
	const UAbilitySystemComponent* ASC,
	float FallbackDamageBonus,
	float FallbackPostureBonus,
	float& OutDamageBonus,
	float& OutPostureBonus)
{
	OutDamageBonus = FMath::Max(0.f, FallbackDamageBonus);
	OutPostureBonus = FMath::Max(0.f, FallbackPostureBonus);
	if (!ASC)
	{
		return;
	}

	// 收敛至已授予架势能力的单一配置源，避免 Stance 与 PowerAttack 各自维护一份强化数值。
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		const UEscapeStanceAbility* StanceAbility = Cast<UEscapeStanceAbility>(
			Spec.GetPrimaryInstance() ? Spec.GetPrimaryInstance() : Spec.Ability.Get());
		if (StanceAbility)
		{
			OutDamageBonus = FMath::Max(0.f, StanceAbility->HeavyFollowupDamageBonus);
			OutPostureBonus = FMath::Max(0.f, StanceAbility->HeavyFollowupPostureBonus);
			return;
		}
	}
}

void UEscapeStanceAbility::GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	AddPreloadMontagePath(OutPaths, StanceLoopMontage);
}

bool UEscapeStanceAbility::CanActivateAbility(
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

	const ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	return Movement && Movement->IsMovingOnGround() && !Character->bPressedJump;
}

void UEscapeStanceAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (!IsValid(AvatarActor))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	NotifyArbiterAbilityActivated(EMasterCombatState::Stance, 0);

	if (!StanceLoopMontage.IsNull() && ActorInfo->GetAnimInstance())
	{
		if (UAnimMontage* Montage = ResolvePreloadedMontage(StanceLoopMontage); Montage && Montage->GetPlayLength() > 0.f)
		{
			MontageTask = CreateAbilityMontageTask(Montage, 1.f, NAME_None, true, 1.f, 0.f, true);
			if (MontageTask)
			{
				MontageTask->OnCompleted.AddDynamic(this, &UEscapeStanceAbility::HandleMontageCompleted);
				MontageTask->OnInterrupted.AddDynamic(this, &UEscapeStanceAbility::HandleMontageInterrupted);
				MontageTask->OnCancelled.AddDynamic(this, &UEscapeStanceAbility::HandleMontageCancelled);
				MontageTask->ReadyForActivation();
			}
		}
	}
}

void UEscapeStanceAbility::OnEscapeAbilityEnd(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	StopAbilityMontageTask(MontageTask);
}

void UEscapeStanceAbility::HandleMontageCompleted()
{
	// 若配的是单次过渡/摆架动画，播完后仍由按住 L2 决定是否维持架势，不自行退出能力。
	if (MontageTask)
	{
		MontageTask->OnCompleted.Clear();
		MontageTask->OnInterrupted.Clear();
		MontageTask->OnCancelled.Clear();
		MontageTask = nullptr;
	}
}

void UEscapeStanceAbility::HandleMontageInterrupted()
{
	if (CurrentActorInfo && IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UEscapeStanceAbility::HandleMontageCancelled()
{
	if (CurrentActorInfo && IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

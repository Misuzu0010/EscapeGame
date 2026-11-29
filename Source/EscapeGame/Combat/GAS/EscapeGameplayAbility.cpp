#include "Combat/GAS/EscapeGameplayAbility.h"

#include "Character/Components/StateMachineComponent.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Core/EscapeGameplayTags.h"

UEscapeGameplayAbility::UEscapeGameplayAbility()
{
	// 每个 Avatar 保留独立 Ability 实例，允许安全保存连招段、窗口和 Montage Task 状态。
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

bool UEscapeGameplayAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* GameplayTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, GameplayTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (const UCombatActionArbiterComponent* Arbiter = AvatarActor
		? AvatarActor->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr)
	{
		if (Arbiter->IsHardControlledOrDead())
		{
			const EMasterCombatState MasterState = Arbiter->GetMasterState();
			const bool bIsDodgeOrRoll = GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_Dodge) ||
				GetAssetTags().HasTag(EscapeGameplayTags::Ability_Combat_Roll);
			const UActionRequestComponent* ActionReq = AvatarActor->FindComponentByClass<UActionRequestComponent>();
			const UEscapeAbilitySystemComponent* ASC = ActorInfo
				? Cast<UEscapeAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())
				: nullptr;
			const bool bHitEscapeReady = MasterState == EMasterCombatState::HitReact && bIsDodgeOrRoll &&
				((ActionReq && (ActionReq->HasActiveRequest(ECombatActionRequest::Dodge) ||
								ActionReq->HasActiveRequest(ECombatActionRequest::Roll))) ||
				 (ASC && ASC->HasMatchingGameplayTag(EscapeGameplayTags::Window_Combat_DodgeCancel)) ||
				 Arbiter->GetComboContext().ConsecutiveHitCount >= Arbiter->ChainHitEscapeThreshold);
			if (!bHitEscapeReady)
			{
				return false;
			}
		}
	}

	const UStateMachineComponent* StateMachine = AvatarActor
		? AvatarActor->FindComponentByClass<UStateMachineComponent>()
		: nullptr;
	if (!StateMachine)
	{
		return true;
	}

	const ECharacterState State = StateMachine->GetCurrentState();
	return State != ECharacterState::Dead && State != ECharacterState::Stunned &&
		State != ECharacterState::HitReact && State != ECharacterState::KnockDown && State != ECharacterState::Block;
}

UEscapeAbilitySystemComponent* UEscapeGameplayAbility::GetEscapeAbilitySystemComponent() const
{
	if (!CurrentActorInfo)
	{
		return nullptr;
	}

	return Cast<UEscapeAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get());
}

AActor* UEscapeGameplayAbility::GetEscapeAvatarActor() const
{
	return CurrentActorInfo ? CurrentActorInfo->AvatarActor.Get() : nullptr;
}

bool UEscapeGameplayAbility::HasEscapeGameplayTag(const FGameplayTag& TagToCheck) const
{
	if (!TagToCheck.IsValid())
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = GetEscapeAbilitySystemComponent();
	return ASC && ASC->HasMatchingGameplayTag(TagToCheck);
}

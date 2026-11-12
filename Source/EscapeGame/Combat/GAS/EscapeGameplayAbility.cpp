#include "Combat/GAS/EscapeGameplayAbility.h"

#include "Character/Components/StateMachineComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"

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
	const UStateMachineComponent* StateMachine = AvatarActor
		? AvatarActor->FindComponentByClass<UStateMachineComponent>()
		: nullptr;
	if (!StateMachine)
	{
		return true;
	}

	const ECharacterState State = StateMachine->GetCurrentState();
	return State != ECharacterState::Dead && State != ECharacterState::Stunned &&
		State != ECharacterState::HitReact && State != ECharacterState::KnockDown;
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

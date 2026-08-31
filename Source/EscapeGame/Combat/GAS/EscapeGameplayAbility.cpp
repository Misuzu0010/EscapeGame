#include "Combat/GAS/EscapeGameplayAbility.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"

UEscapeGameplayAbility::UEscapeGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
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

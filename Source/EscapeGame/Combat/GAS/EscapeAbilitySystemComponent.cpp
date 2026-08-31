#include "Combat/GAS/EscapeAbilitySystemComponent.h"

UEscapeAbilitySystemComponent::UEscapeAbilitySystemComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
}

void UEscapeAbilitySystemComponent::InitializeAbilityActorInfo(AActor* OwnerActor, AActor* AvatarActor)
{
	if (!IsValid(OwnerActor) || !IsValid(AvatarActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("GAS ActorInfo 初始化失败：OwnerActor=%s，AvatarActor=%s。"),
			*GetNameSafe(OwnerActor),
			*GetNameSafe(AvatarActor));
		return;
	}

	InitAbilityActorInfo(OwnerActor, AvatarActor);
}

#include "Combat/GAS/CombatPostureRecoveryComponent.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"

UCombatPostureRecoveryComponent::UCombatPostureRecoveryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCombatPostureRecoveryComponent::NotifyPostureDamaged()
{
	UWorld* World = GetWorld();
	if (!World || RecoveryRate <= 0.f)
	{
		return;
	}

	World->GetTimerManager().ClearTimer(RecoveryDelayTimerHandle);
	World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	if (RecoveryDelay <= 0.f)
	{
		BeginRecovery();
		return;
	}

	World->GetTimerManager().SetTimer(
		RecoveryDelayTimerHandle,
		this,
		&UCombatPostureRecoveryComponent::BeginRecovery,
		RecoveryDelay,
		false);
}

void UCombatPostureRecoveryComponent::BeginRecovery()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			RecoveryTimerHandle,
			this,
			&UCombatPostureRecoveryComponent::RecoverPosture,
			0.1f,
			true);
	}
}

void UCombatPostureRecoveryComponent::RecoverPosture()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return;
	}

	UEscapeAbilitySystemComponent* ASC = OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (!ASC || !Attributes || Attributes->GetPosture() >= Attributes->GetMaxPosture())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
		}
		return;
	}

	ASC->ApplyModToAttribute(
		UEscapeAttributeSet::GetPostureAttribute(),
		EGameplayModOp::Additive,
		RecoveryRate * 0.1f);
}

void UCombatPostureRecoveryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecoveryDelayTimerHandle);
		World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

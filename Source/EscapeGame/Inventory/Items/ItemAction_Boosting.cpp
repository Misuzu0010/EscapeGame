// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/Items/ItemAction_Boosting.h"

#include "Animation/AnimMontage.h"
#include "Character/Components/SprintComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

bool UItemAction_Boosting::CanUse_Implementation(AActor* TargetActor) const
{
	if (!IsValid(TargetActor))
	{
		return false;
	}

	if (!TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>() ||
		!TargetActor->FindComponentByClass<USprintComponent>())
	{
		return false;
	}

	if (const ACharacter* Character = Cast<ACharacter>(TargetActor))
	{
		if (const UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			if (Movement->IsMovingOnGround())
			{
				return IsValid(GroundBuffMontage) && GroundBuffMontage->GetPlayLength() > 0.0f;
			}
			if (Movement->IsFalling())
			{
				return IsValid(AirBuffMontage) && AirBuffMontage->GetPlayLength() > 0.0f;
			}
			return false;
		}
	}

	return true;
}

bool UItemAction_Boosting::StartBuffAction(AActor* TargetActor)
{
	if (!IsValid(TargetActor))
	{
		return false;
	}

	UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	return ASC && ASC->StartBuffAction(this);
}

bool UItemAction_Boosting::ApplyBuff(AActor* TargetActor) const
{
	if (!IsValid(TargetActor))
	{
		return false;
	}

	USprintComponent* SprintComp = TargetActor->FindComponentByClass<USprintComponent>();
	return SprintComp && SprintComp->ApplyTimedSpeedBuff(GetClass(), Duration, SpeedMultiplier);
}

bool UItemAction_Boosting::OnUse_Implementation(AActor* TargetActor)
{
	if (StartBuffAction(TargetActor))
	{
		UE_LOG(LogEscapeInventory, Log, TEXT("加速 Buff 动画已启动：Item=%s, 倍率=%.2f, 持续=%.2f 秒。"),
			*ItemName.Name.ToString(), SpeedMultiplier, Duration);
		return true;
	}

	UE_LOG(LogEscapeInventory, Warning, TEXT("启动加速 Buff 动画失败：目标=%s, Item=%s。"),
		*GetNameSafe(TargetActor), *ItemName.Name.ToString());
	return false;
}

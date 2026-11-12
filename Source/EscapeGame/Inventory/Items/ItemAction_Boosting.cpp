// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/Items/ItemAction_Boosting.h"
#include "Character/Components/SprintComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"

bool UItemAction_Boosting::StartBuffAction(AActor* TargetActor)
{
	if (!TargetActor)
	{
		return false;
	}
	UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	return ASC && ASC->StartBuffAction(this);
}

bool UItemAction_Boosting::ApplyBuff(AActor* TargetActor) const
{
	if (!TargetActor)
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
		UE_LOG(LogTemp, Log, TEXT("加速 Buff 动画已启动：Item=%s, 倍率=%.2f, 持续=%.2f 秒。"),
			*ItemName.Name.ToString(), SpeedMultiplier, Duration);
		return true;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("启动加速 Buff 动画失败：目标=%s, Item=%s。"),
			*GetNameSafe(TargetActor), *ItemName.Name.ToString());
		return false;
	}
}

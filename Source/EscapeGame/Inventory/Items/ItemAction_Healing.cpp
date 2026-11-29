// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/Items/ItemAction_Healing.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"

bool UItemAction_Healing::CanUse_Implementation(AActor* TargetActor) const
{
	const UEscapeAbilitySystemComponent* ASC = TargetActor
		? TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	return Attributes && !FMath::IsNearlyEqual(Attributes->GetHealth(), Attributes->GetMaxHealth());
}

//因为可能会给别的敌人使用回复道具 所以命名改为 TargetActor
bool UItemAction_Healing::OnUse_Implementation(AActor* TargetActor)
{
	if (!TargetActor) 
	{
		UE_LOG(LogTemp, Warning, TEXT("使用了治疗道具: %s,但是没东西喵"),*ItemName.Name.ToString());
		return false;
	}
	if (UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		if (!ASC->ApplyHealthRecoveryEffect(HealAmount))
		{
			return false;
		}

		UE_LOG(LogTemp, Log, TEXT("使用了目标道具: %s 喵"), *ItemName.Name.ToString());
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("使用治疗道具失败：目标没有 GAS 能力系统，物品=%s。"), *ItemName.Name.ToString());
	return false;
}


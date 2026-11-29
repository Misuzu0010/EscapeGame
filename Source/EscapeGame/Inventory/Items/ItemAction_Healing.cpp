// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/Items/ItemAction_Healing.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "GameFramework/Actor.h"

bool UItemAction_Healing::CanUse_Implementation(AActor* TargetActor) const
{
	if (!IsValid(TargetActor) || HealAmount <= 0.0f)
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	return Attributes && Attributes->GetHealth() < Attributes->GetMaxHealth() - KINDA_SMALL_NUMBER;
}

bool UItemAction_Healing::OnUse_Implementation(AActor* TargetActor)
{
	if (!IsValid(TargetActor))
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("使用治疗道具失败：TargetActor 无效，Item=%s。"), *ItemName.Name.ToString());
		return false;
	}

	if (UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>())
	{
		if (!ASC->ApplyHealthRecoveryEffect(HealAmount))
		{
			UE_LOG(LogEscapeInventory, Warning, TEXT("使用治疗道具失败：健康恢复 Effect 应用返回 false，目标=%s, Item=%s。"),
				*GetNameSafe(TargetActor), *ItemName.Name.ToString());
			return false;
		}

		UE_LOG(LogEscapeInventory, Log, TEXT("使用治疗道具成功：目标=%s, Item=%s, 恢复量=%.2f。"),
			*GetNameSafe(TargetActor), *ItemName.Name.ToString(), HealAmount);
		return true;
	}

	UE_LOG(LogEscapeInventory, Warning, TEXT("使用治疗道具失败：目标 %s 缺少 GAS 能力系统，Item=%s。"),
		*GetNameSafe(TargetActor), *ItemName.Name.ToString());
	return false;
}

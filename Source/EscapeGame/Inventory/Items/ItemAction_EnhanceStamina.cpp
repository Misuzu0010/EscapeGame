// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/Items/ItemAction_EnhanceStamina.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "GameFramework/Actor.h"

bool UItemAction_EnhanceStamina::CanUse_Implementation(AActor* TargetActor) const
{
	if (!IsValid(TargetActor) || StaminaBoostAmount <= 0.0f)
	{
		return false;
	}

	return TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>() != nullptr;
}

bool UItemAction_EnhanceStamina::OnUse_Implementation(AActor* TargetActor)
{
	if (!IsValid(TargetActor))
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("提升体力上限失败：TargetActor 无效，无法查找 EscapeAbilitySystemComponent。"));
		return false;
	}

	if (StaminaBoostAmount <= 0.0f)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("提升体力上限失败：StaminaBoostAmount=%.2f 必须大于 0。"), StaminaBoostAmount);
		return false;
	}

	UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	if (ASC && ASC->ApplyMaxStaminaChange(StaminaBoostAmount))
	{
		UE_LOG(LogEscapeInventory, Log, TEXT("提升体力上限成功：目标=%s, 增加值=%.2f。"),
			*GetNameSafe(TargetActor), StaminaBoostAmount);
		return true;
	}

	UE_LOG(LogEscapeInventory, Warning, TEXT("提升体力上限失败：目标 %s 缺少 EscapeAbilitySystemComponent 或效果应用失败。"),
		*GetNameSafe(TargetActor));
	return false;
}

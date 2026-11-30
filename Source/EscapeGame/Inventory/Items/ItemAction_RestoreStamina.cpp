// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/Items/ItemAction_RestoreStamina.h"

#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "GameFramework/Actor.h"

bool UItemAction_RestoreStamina::CanUse_Implementation(AActor* TargetActor) const
{
	if (!IsValid(TargetActor) || StaminaHealing <= 0.0f)
	{
		return false;
	}

	const UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	return Attributes && Attributes->GetStamina() < Attributes->GetMaxStamina() - KINDA_SMALL_NUMBER;
}

bool UItemAction_RestoreStamina::OnUse_Implementation(AActor* TargetActor)
{
	if (!IsValid(TargetActor))
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("恢复体力失败：TargetActor 无效，无法查找 EscapeAbilitySystemComponent。"));
		return false;
	}

	if (StaminaHealing <= 0.0f)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("恢复体力失败：StaminaHealing=%.2f 必须大于 0，Item=%s。"),
			StaminaHealing, *ItemName.Name.ToString());
		return false;
	}

	UEscapeAbilitySystemComponent* ASC = TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>();
	if (ASC && ASC->ApplyStaminaChange(StaminaHealing))
	{
		UE_LOG(LogEscapeInventory, Log, TEXT("恢复体力成功：目标=%s, 恢复值=%.2f。"),
			*GetNameSafe(TargetActor), StaminaHealing);
		return true;
	}

	UE_LOG(LogEscapeInventory, Warning, TEXT("恢复体力失败：目标 %s 缺少 EscapeAbilitySystemComponent 或效果应用失败。"),
		*GetNameSafe(TargetActor));
	return false;
}

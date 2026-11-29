// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/Items/ItemAction_EnhanceStamina.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"

bool UItemAction_EnhanceStamina::OnUse_Implementation(AActor* User)
{
	if (!User)
	{
		UE_LOG(LogTemp, Warning, TEXT("提升体力上限失败：User 为空，无法查找 EscapeAbilitySystemComponent。"));
		return false;
	}

	UEscapeAbilitySystemComponent* ASC = User->FindComponentByClass<UEscapeAbilitySystemComponent>();
	if (ASC && ASC->ApplyMaxStaminaChange(StaminaBoostAmount))
	{
		UE_LOG(LogTemp, Log, TEXT("提升体力上限成功：目标=%s, 增加值=%.2f"), *GetNameSafe(User), StaminaBoostAmount);
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("提升体力上限失败：目标 %s 身上没有 EscapeAbilitySystemComponent。"), *GetNameSafe(User));
	return false;
}

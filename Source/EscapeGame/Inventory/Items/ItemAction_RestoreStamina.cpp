// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/Items/ItemAction_RestoreStamina.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"

bool UItemAction_RestoreStamina::OnUse_Implementation(AActor* User)
{
	if (!User)
	{
		UE_LOG(LogTemp, Warning, TEXT("恢复体力失败：User 为空，无法查找 EscapeAbilitySystemComponent。"));
		return false;
	}

	UEscapeAbilitySystemComponent* ASC = User->FindComponentByClass<UEscapeAbilitySystemComponent>();
	if (ASC && ASC->ApplyStaminaChange(StaminaHealing))
	{
		UE_LOG(LogTemp, Log, TEXT("恢复体力成功：目标=%s, 恢复值=%.2f"), *GetNameSafe(User), StaminaHealing);
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("恢复体力失败：目标 %s 身上没有 EscapeAbilitySystemComponent。"), *GetNameSafe(User));
	return false;
}

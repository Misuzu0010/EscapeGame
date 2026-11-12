// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/Items/ItemAction_Healing.h"
#include "Character/Components/AttributeComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"

bool UItemAction_Healing::CanUse_Implementation(AActor* TargetActor) const
{
	const UEscapeAbilitySystemComponent* ASC = TargetActor
		? TargetActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (Attributes)
	{
		return !FMath::IsNearlyEqual(Attributes->GetHealth(), Attributes->GetMaxHealth());
	}

	const UAttributeComponent* AttributeComp = TargetActor
		? TargetActor->FindComponentByClass<UAttributeComponent>()
		: nullptr;
	return AttributeComp && !AttributeComp->IsFullHealth();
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

		if (UAttributeComponent* AttributeComp = TargetActor->FindComponentByClass<UAttributeComponent>())
		{
			if (const UEscapeAttributeSet* Attributes = ASC->GetSet<UEscapeAttributeSet>())
			{
				if (!FMath::IsNearlyEqual(AttributeComp->CurrentHealth, Attributes->GetHealth()) ||
					!FMath::IsNearlyEqual(AttributeComp->MaxHealth, Attributes->GetMaxHealth()))
				{
					AttributeComp->SynchronizeHealthMirror(Attributes->GetHealth(), Attributes->GetMaxHealth());
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("使用了目标道具: %s 喵"), *ItemName.Name.ToString());
		return true;
	}

	UAttributeComponent* AttributeComp = TargetActor->FindComponentByClass<UAttributeComponent>();

	if (AttributeComp)
	{
		AttributeComp->ApplyHealthChange(HealAmount);
		UE_LOG(LogTemp, Warning, TEXT("使用了目标道具: %s 喵"), *ItemName.Name.ToString());
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("使用了治疗道具: %s,但是目标没有属性组件喵"),*ItemName.Name.ToString());
	return false;
}


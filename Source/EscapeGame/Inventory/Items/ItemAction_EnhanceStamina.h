// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemDefinition.h"
#include "ItemAction_EnhanceStamina.generated.h"

/**
 * 提升最大耐力上限的道具行为定义。
 */
UCLASS()
class ESCAPEGAME_API UItemAction_EnhanceStamina : public UItemDefinition
{
	GENERATED_BODY()

public:
	/** 校验目标拥有 GAS 能力系统且提升量为正值。 */
	virtual bool CanUse_Implementation(AActor* TargetActor) const override;

	/** 通过 GAS 永久提升目标的最大耐力值。 */
	virtual bool OnUse_Implementation(AActor* TargetActor) override;

	/** 每次使用增加的最大耐力数值。 */
	UPROPERTY(EditDefaultsOnly, Category = "SprintBuff", meta = (DisplayName = "耐力提升量"))
	float StaminaBoostAmount = 15.0f;
};

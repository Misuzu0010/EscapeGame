// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemDefinition.h"
#include "ItemAction_RestoreStamina.generated.h"

/**
 * 耐力恢复道具行为定义。
 * 仅在目标具备有效 GAS 属性集、恢复量为正且当前耐力低于上限时允许触发。
 */
UCLASS()
class ESCAPEGAME_API UItemAction_RestoreStamina : public UItemDefinition
{
	GENERATED_BODY()

public:
	/** 每次提交时恢复的耐力值。 */
	UPROPERTY(EditDefaultsOnly, Category = "Heal", meta = (DisplayName = "耐力恢复量"))
	float StaminaHealing = 25.0f;

	/** 暴露给编辑器的道具名称与说明。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Config", meta = (DisplayName = "物品名称与说明"))
	FItemText ItemName;

	/** 校验目标拥有 GAS 能力系统与属性集、恢复量为正且耐力未满。 */
	virtual bool CanUse_Implementation(AActor* TargetActor) const override;

	/** 执行耐力恢复效果。 */
	virtual bool OnUse_Implementation(AActor* TargetActor) override;
};

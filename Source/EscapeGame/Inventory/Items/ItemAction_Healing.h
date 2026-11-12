// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemDefinition.h"
#include "ItemAction_Healing.generated.h"
class UAttributeComponent;

/**
 * 
 */
UCLASS()
class ESCAPEGAME_API UItemAction_Healing : public UItemDefinition
{
	GENERATED_BODY()
public:
	/** 每次药水提交时恢复的生命值，具体数值保存在治疗 DA 中。 */
	UPROPERTY(EditDefaultsOnly, Category = "物品|治疗", meta = (DisplayName = "生命恢复量"))
	float HealAmount = 25.0f;

	// 暴露给编辑器的变量：道具名字
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "物品|治疗", meta = (DisplayName = "物品文本"))
	FItemText ItemName;
	/** 治疗药水只在目标存在且未满血时允许开始动画。 */
	virtual bool CanUse_Implementation(AActor* TargetActor) const override;
	// 重写使用逻辑
	virtual bool OnUse_Implementation(AActor* TargetActor) override;



	
};

// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemDefinition.h"
#include "ItemAction_RestoreStamina.generated.h"

/**
 * 
 */

UCLASS()
class ESCAPEGAME_API UItemAction_RestoreStamina : public UItemDefinition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, Category = "Heal", meta = (DisplayName = "耐力恢复量"))
	float StaminaHealing = 25.0f;

	// 暴露给编辑器的变量：道具名字
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Config", meta = (DisplayName = "物品名称与说明"))
	FItemText ItemName;
	// 重写使用逻辑

	virtual bool OnUse_Implementation(AActor* TargetActor) override;


	
};

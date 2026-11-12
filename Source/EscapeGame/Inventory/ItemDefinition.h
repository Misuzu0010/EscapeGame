// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Inventory/ItemData.h"
#include "ItemDefinition.generated.h"

/**
 * 
 */
UCLASS()
class ESCAPEGAME_API UItemDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	//是否可消耗
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "物品|使用", meta = (DisplayName = "使用后消耗"))
	bool bConsumeOnUse = true;

	// 是否可堆叠
	UPROPERTY(EditAnywhere, Category = "物品|堆叠", meta = (DisplayName = "可堆叠"))
	bool bStackable = true;

	// 最大堆叠数量
	UPROPERTY(EditAnywhere, Category = "物品|堆叠", meta = (EditCondition = "bStackable", DisplayName = "最大堆叠数量"))
	int32 MaxStackCount = 99;


	// 【核心】当物品被使用时触发。
	// 传入 User (玩家)，这样物品就知道给谁加血/加速。
	UFUNCTION(BlueprintNativeEvent)
	bool OnUse(AActor* TargetActor);

	/** 动画开始前检查目标是否满足该物品的使用条件，不得产生使用效果。 */
	UFUNCTION(BlueprintNativeEvent)
	bool CanUse(AActor* TargetActor) const;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "物品|使用", meta = (DisplayName = "使用冷却时间"))
	float CoolDownTime=0.0f;
	
};

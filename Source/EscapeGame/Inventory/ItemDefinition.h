// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Inventory/ItemData.h"
#include "ItemDefinition.generated.h"

class AActor;

/**
 * 物品逻辑行为与堆叠规则基类（DataAsset）。
 * 所有具体道具效果应继承此类，作为物品行为的单一真源。
 */
UCLASS()
class ESCAPEGAME_API UItemDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 使用成功后是否消耗一份物品。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "物品|使用", meta = (DisplayName = "使用后消耗"))
	bool bConsumeOnUse = true;

	/** 该物品在背包中是否允许堆叠。 */
	UPROPERTY(EditAnywhere, Category = "物品|堆叠", meta = (DisplayName = "可堆叠"))
	bool bStackable = true;

	/** 单槽位最大堆叠数量（仅在可堆叠时生效）。 */
	UPROPERTY(EditAnywhere, Category = "物品|堆叠", meta = (EditCondition = "bStackable", DisplayName = "最大堆叠数量"))
	int32 MaxStackCount = 99;

	/** 当物品被主动使用时触发；同步道具直接执行效果，异步蒙太奇道具可在此发起动作。 */
	UFUNCTION(BlueprintNativeEvent)
	bool OnUse(AActor* TargetActor);

	/** 动画开始前或同步使用前检查目标是否满足使用条件，不得产生副作用。 */
	UFUNCTION(BlueprintNativeEvent)
	bool CanUse(AActor* TargetActor) const;

	/**
	 * 在异步动画 Notify 提交帧执行物品的最终效果。
	 * 默认委托给 OnUse(TargetActor)；异步蒙太奇物品（如 BuffItem）可重写此函数直接落地效果，避免重复拉起蒙太奇。
	 */
	virtual bool ApplyCommittedEffect(AActor* TargetActor);

	/** 使用冷却时间（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "物品|使用", meta = (DisplayName = "使用冷却时间"))
	float CoolDownTime = 0.0f;
};

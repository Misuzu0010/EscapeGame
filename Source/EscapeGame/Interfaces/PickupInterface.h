// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "PickupInterface.generated.h"

class AActor;
class APawn;

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class UPickupInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 拾取物兼容适配接口。
 * 推荐所有新建世界交互对象统一实现 IInteractableInterface；
 * 本接口保留用于兼容既有拾取物资产与蓝图调用链。
 */
class ESCAPEGAME_API IPickupInterface
{
	GENERATED_BODY()

public:
	/** 尝试由发起者拾取当前对象；返回 true 表示拾取成功。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool AttemptPickUp(APawn* InstigatorPawn);
	/** 默认 C++ 兜底实现，返回 false。 */
	virtual bool AttemptPickUp_Implementation(APawn* InstigatorPawn);

	/** 检查指定交互者当前是否允许拾取该对象。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool CanPickUp(AActor* Interactor) const;
	/** 默认 C++ 兜底实现：交互者有效即允许拾取，修复 BlueprintNativeEvent 默认返回 false 陷阱。 */
	virtual bool CanPickUp_Implementation(AActor* Interactor) const;

	/** 获取拾取交互显示文本。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	FText GetPickUpText(AActor* Interactor) const;
	/** 默认 C++ 兜底实现：返回空文本。 */
	virtual FText GetPickUpText_Implementation(AActor* Interactor) const;
};

// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "InventoryDragDropOperation.generated.h"

/**
 * 
 */
class UInventoryComponent;
class UInventorySlotWidget;
UCLASS()
class ESCAPEGAME_API UInventoryDragDropOperation : public UDragDropOperation
{
	GENERATED_BODY()
public:
	// 拖拽起点的真实背包槽位。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DragDrop", meta = (DisplayName = "来源背包槽位索引"))
	int32 SourceSlotIndex = INDEX_NONE;

	// ?? 来源组件 (弱指针引用，防止组件销毁后崩溃)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DragDrop", meta = (DisplayName = "来源背包组件"))
	TWeakObjectPtr<UInventoryComponent> SourceComponent;

	// 来源格子只持有弱引用，用于结束或取消拖拽时恢复外观。
	UPROPERTY()
	TWeakObjectPtr<UInventorySlotWidget> SourceWidget;

	// 开始拖拽时的物品身份，避免异步数量更新后移动错误物品。
	UPROPERTY()
	FName SourceItemId;

	// 开始拖拽时的数量快照。
	UPROPERTY()
	int32 SourceCount = 0;

	// 来源格子的绑定版本，防止回池重用后旧拖拽修改新绑定。
	UPROPERTY()
	uint32 SourceBindingRevision = 0;

	virtual void Drop_Implementation(const FPointerEvent& PointerEvent) override;
	virtual void DragCancelled_Implementation(const FPointerEvent& PointerEvent) override;
};

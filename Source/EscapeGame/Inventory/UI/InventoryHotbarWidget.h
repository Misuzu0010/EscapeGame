// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/UI/InventorySlotWidgetPool.h"
#include "InventoryHotbarWidget.generated.h"

/**
 * 
 */

class AEscapeGameCharacter;
class UHorizontalBox;
class UInventoryComponent;
class UInventorySlotWidget;

UCLASS()
class ESCAPEGAME_API UInventoryHotbarWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UInventoryHotbarWidget(const FObjectInitializer& ObjectInitializer);
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//初始化 绑定组件
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void InitializeHotbar(UInventoryComponent* InventoryComp);

	/** 绑定所属玩家角色以监听快捷栏 1..5 槽位切换事件；重复调用时对称解绑旧角色。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void BindCharacter(AEscapeGameCharacter* Character);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	//横向排
	UPROPERTY(meta = (BindWidget))
	UHorizontalBox* HotbarGrid;

	//格子显示个数
	UPROPERTY(EditDefaultsOnly,Category="Inventory", meta = (DisplayName = "快捷栏格子数量"))
	int32 NumSlot = 5;

	//格子UI类 
	UPROPERTY(EditDefaultsOnly,Category="Inventory", meta = (DisplayName = "背包格子控件类"))
	TSubclassOf<UInventorySlotWidget>SlotWidgetClass;

private:
	// 当前快捷栏对应的组件弱引用。
	TWeakObjectPtr<UInventoryComponent>InventoryRef;

	// 当前订阅槽位切换委托的玩家角色弱引用。
	TWeakObjectPtr<AEscapeGameCharacter> BoundCharacterRef;

	// 快捷栏格子对象池，数量减少或关闭时归还，重新显示时复用。
	UPROPERTY(Transient)
	FInventorySlotWidgetPool SlotPool;

	// 无角色实例时保留本地选中槽位，正常游戏同步角色的使用槽位。
	int32 SelectedSlotIndex = 0;

	void UnbindCharacter();
	void UpdateSelectedSlotVisuals();

	UFUNCTION()
	void HandleCharacterHotbarSlotChanged(int32 NewSlotIndex);

	UFUNCTION()
	void HandleSlotSelected(int32 SlotIndex);

	UFUNCTION()
	void RefreshHotbar();


	
};

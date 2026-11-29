// Fill out your copyright notice in the Description page of Project Settings.
//各种UI的改变逻辑集成
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "GameHUDWidget.generated.h"

/**
 * 
 */
class UProgressBar;
class UTextBlock;
class UInventoryComponent;
class UEscapeAttributeSet;
class UQuestTrackerWidget;

UCLASS()
class ESCAPEGAME_API UGameHUDWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	/** HUD 只订阅角色的 GAS 属性集，背包引用仅用于初始化快捷栏。 */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void InitializeGASWidget(UEscapeAttributeSet* NewAttributeSet, UInventoryComponent* NewInventoryComp);
protected:
	/** Widget 销毁时解除 GAS 属性的动态委托。 */
	virtual void NativeDestruct() override;

	//变量名称必须要和UI设计器中的控件名称一致
	UPROPERTY(meta=(BindWidget))
	UProgressBar* HealthProgressBar;

	//同理，绑定血量文本，文件名也必须一致
	UPROPERTY(meta=(BindWidget))
	UTextBlock* HealthText;

	//绑定体力值文本
	UPROPERTY(meta=(BindWidget))
	UProgressBar* StaminaProgressBar;

	/** 显示当前耐力与最大耐力的文本。 */
	UPROPERTY(meta=(BindWidget))
	UTextBlock* StaminaText;

	/** 显示背包快捷物品的控件。 */
	UPROPERTY(meta=(BindWidget))
	UInventoryHotbarWidget* HotbarWidget;

	/** HUD 内嵌的任务追踪控件；WBP_HUD 中应命名为 QuestTrackWidget。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UQuestTrackerWidget> QuestTrackWidget;

private:
	/** 获取 HUD 任务追踪控件并注入 GameInstance 的任务 Subsystem。 */
	void InitializeQuestTrackerForHUD();

	//回调函数，收到广播时更新血条
	UFUNCTION()
	void OnHealthUpdate(float CurrentHealth, float MaxHealth);

	/** 接收 GAS Health 变化并复用现有血条刷新逻辑。 */
	UFUNCTION()
	void OnGASHealthUpdate(float CurrentHealth, float MaxHealth);

	UFUNCTION()
	void OnStaminaUpdate(float CurrentStamina, float MaxStamina);

	/** 接收 GAS Stamina 变化并复用现有体力条刷新逻辑。 */
	UFUNCTION()
	void OnGASStaminaUpdate(float CurrentStamina, float MaxStamina);

	/** 当前 HUD 订阅的 GAS 属性集合弱引用，用于销毁时解绑。 */
	TWeakObjectPtr<UEscapeAttributeSet> AttributeSetRef;
	
};

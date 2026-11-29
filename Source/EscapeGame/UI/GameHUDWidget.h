// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "GameHUDWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UInventoryComponent;
class UEscapeAttributeSet;
class UQuestTrackerWidget;

/**
 * 玩家主 HUD 控件。
 * 负责订阅角色 GAS 生命/耐力属性、挂载背包快捷栏与初始化任务追踪子控件，
 * 并在重复初始化或销毁时严格对称解绑旧属性集动态委托。
 */
UCLASS()
class ESCAPEGAME_API UGameHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** HUD 订阅角色的 GAS 属性集并初始化快捷栏与任务追踪；支持重生或重复初始化时自动清理旧订阅。 */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void InitializeGASWidget(UEscapeAttributeSet* NewAttributeSet, UInventoryComponent* NewInventoryComp);

protected:
	/** Widget 销毁时解除 GAS 属性的动态委托。 */
	virtual void NativeDestruct() override;

	/** 生命值进度条（名称与 WBP_HUD 控件严格一致）。 */
	UPROPERTY(meta = (BindWidget))
	UProgressBar* HealthProgressBar;

	/** 生命值数值文本。 */
	UPROPERTY(meta = (BindWidget))
	UTextBlock* HealthText;

	/** 耐力值进度条。 */
	UPROPERTY(meta = (BindWidget))
	UProgressBar* StaminaProgressBar;

	/** 显示当前耐力与最大耐力的文本。 */
	UPROPERTY(meta = (BindWidget))
	UTextBlock* StaminaText;

	/** 显示背包快捷物品的控件。 */
	UPROPERTY(meta = (BindWidget))
	UInventoryHotbarWidget* HotbarWidget;

	/** HUD 内嵌的任务追踪控件；WBP_HUD 中应命名为 QuestTrackWidget。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UQuestTrackerWidget> QuestTrackWidget;

private:
	/** 对称解绑当前已订阅的 GAS 属性集并重置弱引用，防止重复初始化导致委托叠加。 */
	void UnbindAttributeSet();

	/** 获取 HUD 任务追踪控件并注入 GameInstance 的任务 Subsystem。 */
	void InitializeQuestTrackerForHUD();

	/** 更新血条与血量文本。 */
	UFUNCTION()
	void OnHealthUpdate(float CurrentHealth, float MaxHealth);

	/** 接收 GAS Health 变化并复用现有血条刷新逻辑。 */
	UFUNCTION()
	void OnGASHealthUpdate(float CurrentHealth, float MaxHealth);

	/** 更新耐力条与耐力文本。 */
	UFUNCTION()
	void OnStaminaUpdate(float CurrentStamina, float MaxStamina);

	/** 接收 GAS Stamina 变化并复用现有体力条刷新逻辑。 */
	UFUNCTION()
	void OnGASStaminaUpdate(float CurrentStamina, float MaxStamina);

	/** 当前 HUD 订阅的 GAS 属性集合弱引用，用于重复初始化与销毁时对称解绑。 */
	TWeakObjectPtr<UEscapeAttributeSet> AttributeSetRef;
};

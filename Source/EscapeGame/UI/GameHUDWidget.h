// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "GameHUDWidget.generated.h"

class AEscapeGameCharacter;
class UInteractComponent;
class UProgressBar;
class UTextBlock;
class UInventoryComponent;
class UEscapeAttributeSet;
class UQuestTrackerWidget;
class UWidget;

/**
 * 玩家主 HUD 控件。
 * 负责订阅角色 GAS 生命/耐力/架势属性、挂载背包快捷栏、世界交互提示条与初始化任务追踪子控件，
 * 并在重复初始化或销毁时严格对称解绑旧属性集与交互组件动态委托。
 */
UCLASS()
class ESCAPEGAME_API UGameHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** HUD 订阅角色的 GAS 属性集并初始化快捷栏与任务追踪；支持重生或重复初始化时自动清理旧订阅。 */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void InitializeGASWidget(UEscapeAttributeSet* NewAttributeSet, UInventoryComponent* NewInventoryComp);

	/** 绑定角色世界交互组件，实时驱动 HUD 交互提示条显隐与文案。 */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void BindInteractComponent(UInteractComponent* NewInteractComp);

	/** 将当前控制的角色注入快捷栏子控件以响应 1..5 槽位切换高亮。 */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void BindHotbarCharacter(AEscapeGameCharacter* Character);

protected:
	/** Widget 销毁时解除 GAS 属性与交互组件的动态委托。 */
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

	/** 可选架势值进度条；在 WBP_HUD 中命名为 PostureProgressBar 时自动绑定。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> PostureProgressBar;

	/** 可选架势值数值文本；在 WBP_HUD 中命名为 PostureText 时自动绑定。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PostureText;

	/** 显示背包快捷物品的控件。 */
	UPROPERTY(meta = (BindWidget))
	UInventoryHotbarWidget* HotbarWidget;

	/** HUD 内嵌的任务追踪控件；WBP_HUD 中应命名为 QuestTrackWidget。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UQuestTrackerWidget> QuestTrackWidget;

	/** 可选世界交互提示容器（无目标时自动 Collapsed）；在 WBP_HUD 中命名为 InteractPromptContainer。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> InteractPromptContainer;

	/** 可选世界交互提示文案文本块；在 WBP_HUD 中命名为 InteractPromptText。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InteractPromptText;

private:
	/** 对称解绑当前已订阅的 GAS 属性集并重置弱引用，防止重复初始化导致委托叠加。 */
	void UnbindAttributeSet();

	/** 对称解绑当前已订阅的交互组件。 */
	void UnbindInteractComponent();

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

	/** 接收 GAS Posture 变化并刷新架势条与文本。 */
	UFUNCTION()
	void OnGASPostureUpdate(float CurrentPosture, float MaxPosture);

	/** 接收世界交互焦点变化，切换交互提示条显隐与 "[E] ..." 文本。 */
	UFUNCTION()
	void HandleFocusedInteractableChanged(AActor* NewTarget, const FText& PromptText);

	/** 当前 HUD 订阅的 GAS 属性集合弱引用，用于重复初始化与销毁时对称解绑。 */
	TWeakObjectPtr<UEscapeAttributeSet> AttributeSetRef;

	/** 当前 HUD 订阅的交互组件弱引用。 */
	TWeakObjectPtr<UInteractComponent> InteractCompRef;
};

// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "GameHUDWidget.generated.h"

class AEscapeBossCharacter;
class AEscapeGameCharacter;
class UImage;
class UInteractComponent;
class UProgressBar;
class UTextBlock;
class UInventoryComponent;
class UEscapeAttributeSet;
class UQuestTrackerWidget;
class UWidget;

/**
 * 玩家主 HUD 控件。
 * 负责订阅角色 GAS 生命/耐力/架势属性（含扣血残影条）、Boss 血条与架势条、顶部罗盘方向、
 * 挂载背包快捷栏、世界交互提示条与初始化任务追踪子控件，
 * 并在重复初始化或销毁时严格对称解绑旧属性集、Boss 与交互组件动态委托。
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

	/** 绑定当前交战/锁定的首领角色，驱动底部 Boss 血条与架势条显隐及实时刷新。 */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void BindBossCharacter(AEscapeBossCharacter* InBoss);

	/** 主动解绑并隐藏底部 Boss 血条。 */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void ClearBossCharacter();

protected:
	/** 驱动扣血残影平滑衰减、罗盘方位更新与附近存活 Boss 自动探测。 */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Widget 销毁时解除 GAS 属性、Boss 与交互组件的动态委托。 */
	virtual void NativeDestruct() override;

	/** 生命值进度条（名称与 WBP_HUD 控件严格一致）。 */
	UPROPERTY(meta = (BindWidget))
	UProgressBar* HealthProgressBar;

	/** 可选生命值扣血延迟残影条（T_HUD_Bar_Fill_HPGhost）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthGhostProgressBar;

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

	/** 可选星月菱印激活态微光叠加层（低血量/战斗紧张态柔和亮起）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_CrestActiveGlow;

	/** 显示背包快捷物品的控件。 */
	UPROPERTY(meta = (BindWidget))
	UInventoryHotbarWidget* HotbarWidget;

	/** HUD 内嵌的任务追踪控件；WBP_HUD 中应命名为 QuestTrackWidget。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UQuestTrackerWidget> QuestTrackWidget;

	/** 可选世界交互提示容器（无目标时自动 Collapsed）；在 WBP_HUD 中命名为 InteractPromptContainer。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> InteractPromptContainer;

	/** 可选世界交互键帽字母文本块（置于 T_HUD_Keycap_Square 内，避免与 InteractPromptText 重复显示 [E]）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InteractKeyText;

	/** 可选世界交互提示文案文本块；在 WBP_HUD 中命名为 InteractPromptText。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InteractPromptText;

	/** 可选顶部罗盘方位字母文本块。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassCardinalText;

	/** 可选底部 Boss 血条总容器（无活跃首领时自动 Collapsed）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> BossBarContainer;

	/** 可选 Boss 名称文本块。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> BossNameText;

	/** 可选 Boss 生命进度条。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> BossHealthProgressBar;

	/** 可选 Boss 扣血延迟残影条。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> BossHealthGhostProgressBar;

	/** 可选 Boss 架势破防进度条。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> BossPostureProgressBar;

private:
	/** 对称解绑当前已订阅的 GAS 属性集并重置弱引用，防止重复初始化导致委托叠加。 */
	void UnbindAttributeSet();

	/** 对称解绑当前已订阅的交互组件。 */
	void UnbindInteractComponent();

	/** 对称解绑当前已订阅的 Boss 属性集。 */
	void UnbindBossCharacter();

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

	/** 接收 Boss 生命变化。 */
	UFUNCTION()
	void OnBossHealthUpdate(float CurrentHealth, float MaxHealth);

	/** 接收 Boss 架势变化。 */
	UFUNCTION()
	void OnBossPostureUpdate(float CurrentPosture, float MaxPosture);

	/** 接收 Boss 死亡事件并自动隐藏 Boss 血条。 */
	UFUNCTION()
	void OnBossDeathRequested();

	/** 接收世界交互焦点变化，切换交互提示条显隐与文本。 */
	UFUNCTION()
	void HandleFocusedInteractableChanged(AActor* NewTarget, const FText& PromptText);

	/** 按距离低频探测场景中存活的 Boss，实现未锁定时同样平滑展示 Boss 血条。 */
	void ProbeNearbyBoss();

	/** 按摄像机水平偏航角更新顶部罗盘方位指示。 */
	void UpdateCompassHeading();

	/** 当前 HUD 订阅的 GAS 属性集合弱引用，用于重复初始化与销毁时对称解绑。 */
	TWeakObjectPtr<UEscapeAttributeSet> AttributeSetRef;

	/** 当前 HUD 订阅的交互组件弱引用。 */
	TWeakObjectPtr<UInteractComponent> InteractCompRef;

	/** 当前 HUD 绑定的首领与属性集弱引用。 */
	TWeakObjectPtr<AEscapeBossCharacter> BoundBossRef;
	TWeakObjectPtr<UEscapeAttributeSet> BossAttributeSetRef;

	/** 玩家与 Boss 扣血延迟残影条状态。 */
	float TargetHealthPercent = 1.0f;
	float DisplayedHealthGhostPercent = 1.0f;
	float HealthGhostHoldRemaining = 0.0f;

	float TargetBossHealthPercent = 1.0f;
	float DisplayedBossHealthGhostPercent = 1.0f;
	float BossHealthGhostHoldRemaining = 0.0f;

	/** 低频 Boss 探测计时器与上次罗盘偏航角缓存。 */
	float BossProbeAccumulator = 0.0f;
	int32 LastCompassSector = INDEX_NONE;
};

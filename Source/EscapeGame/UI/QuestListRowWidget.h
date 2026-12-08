// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeQuestTypes.h"

#include "QuestListRowWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;

/** 任务行被点击时向 Journal 广播自身缓存的稳定 QuestID。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnQuestListRowSelected, FGameplayTag, QuestID);

UCLASS()
class ESCAPEGAME_API UQuestListRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 把一份只读显示快照写入本行，同时缓存 QuestID 并设置初始选中状态。
	 * Row 不保存 Subsystem 指针，也不从运行时 Map 主动拉取数据。
	 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetQuestData(const FQuestDisplayData& QuestDisplayData, bool bSelected);

	/** 供任务日志对象池折叠回收本行时清空缓存的 QuestID、展示文案与选中视觉。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void ResetQuestRow();

	/** 通知 WBP 切换选中视觉；具体 Brush、颜色和动画仍由美术蓝图决定。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetSelected(bool bSelected);

	/** 更新该行是否对应全局追踪任务的视觉标识（标题前显示 ★）。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetTracked(bool bInTracked);

	/** 返回本行当前代表的任务 ID，供 Journal 按 ID 更新选中态，避免依赖数组索引对齐。 */
	UFUNCTION(BlueprintPure, Category="Quest")
	FGameplayTag GetQuestID() const { return CachedQuestID; }

	/** 玩家单击本行后广播，由 UQuestJournalWidget 负责修改 SelectedQuestID。 */
	UPROPERTY(BlueprintAssignable, Category="Quest", meta = (DisplayName = "任务选中事件"))
	FOnQuestListRowSelected OnQuestSelected;

protected:
	/** 同一 Row 实例首次初始化时绑定固定选择按钮，避免重复绑定。 */
	virtual void NativeOnInitialized() override;

	/** 控件重新进入视口时幂等恢复按钮绑定，兼容复用。 */
	virtual void NativeConstruct() override;

	/** 控件销毁或移出视口时对称解绑按钮事件，防止残留回调。 */
	virtual void NativeDestruct() override;

	/** 覆盖整行的选择按钮；必须在 WBP_QuestRow 中勾选 Is Variable。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> Button_SelectQuest;

	/** 显示 FQuestDisplayData::QuestTitle 的标题文本。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestTitle;

	/**
	 * 任务目标距离文本。
	 * 当前尚无可靠世界目标位置，固定显示“--”，字段保留给后续距离解析切片。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestDistance;

	/** 显示统一本地化任务状态文本（共享 EscapeQuestText::GetQuestStateDisplayText）。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestStatus;

	/** 可选选中态背景高亮叠加图（T_Quest_Row_Selected），在 C++ SetSelected 中自动切换显隐。 */
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta=(BindWidgetOptional))
	TObjectPtr<UImage> Image_SelectedBackground;

	/** 可选任务状态/追踪徽标（T_Quest_Badge_Tracked / Active / Done）。 */
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta=(BindWidgetOptional))
	TObjectPtr<UImage> Image_QuestBadge;

	// 美术选中态由 WBP 自己表现，C++ 只通知状态变化。
	UFUNCTION(BlueprintImplementableEvent, Category="Quest", meta=(DisplayName="应用任务行选中状态"))
	void BP_ApplySelectedState(bool bSelected);

private:
	/** 按缓存标题与追踪状态刷新标题与状态徽标。 */
	void RefreshTitleText();
	void RefreshQuestBadge();

	/** Button_SelectQuest 的内部回调；验证 CachedQuestID 后再发出 OnQuestSelected。 */
	UFUNCTION()
	void HandleSelectQuestClicked();

	/**
	 * 本行对应的稳定任务标识，由 SetQuestData 写入。
	 * 点击事件只传递该 ID，不传递可能过期的 FQuestDisplayData 指针。
	 */
	FGameplayTag CachedQuestID;

	FText CachedQuestTitle;
	EQuestState CachedQuestState = EQuestState::Active;
	bool bCachedTracked = false;
};

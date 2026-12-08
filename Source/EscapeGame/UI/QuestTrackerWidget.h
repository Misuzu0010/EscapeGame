// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeQuestTypes.h"
#include "GameplayTagContainer.h"

#include "QuestTrackerWidget.generated.h"

class UDialogueQuestSubsystem;
class UQuestObjectiveRowWidget;
class UButton;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class UWidget;

/** Journal 预览模式下点击追踪按钮时广播；Tracker 自身不知道当前 SelectedQuestID。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTrackQuestRequested);

UCLASS()
class ESCAPEGAME_API UQuestTrackerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 初始化 HUD 自动追踪模式。
	 * 保存 Subsystem 弱引用，监听任务内容变化和全局追踪目标变化，并隐藏 Journal 专用按钮。
	 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void InitializeQuestTracker(UDialogueQuestSubsystem* NewDialogueQuestSubsystem);

	/** 重新查询 Subsystem 当前全局追踪任务；无有效任务时清空并隐藏 HUD Tracker。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void RefreshTrackedQuest();

	/**
	 * 初始化 Journal 手动预览模式。
	 * 该模式解绑 Subsystem，只接受 Journal 主动传入的快照，并显示追踪请求按钮。
	 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void InitializeJournalPreview();

	/** 在 Journal 预览模式中显示指定快照，不改变 Subsystem 的全局追踪任务。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void DisplayQuestData(const FQuestDisplayData& QuestDisplayData);

	/** 清空标题、描述、状态并折叠动态目标行，但保留 Tracker 的静态背景结构与行池。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void ClearDisplayedQuest();

	/** 根据 Journal 是否有有效 SelectedQuestID，启用或禁用追踪请求按钮。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetTrackRequestEnabled(bool bEnabled);

	/** 同时更新 Journal 预览模式下追踪按钮的启用态与文案（追踪任务 / 取消追踪）。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetTrackButtonState(bool bEnabled, bool bIsCurrentlyTracked);

	/** Journal 监听此事件，并用自己的 SelectedQuestID 形成完整追踪请求。 */
	UPROPERTY(BlueprintAssignable, Category="Quest", meta = (DisplayName = "追踪任务请求事件"))
	FOnTrackQuestRequested OnTrackQuestRequested;

protected:
	/** 同一 Tracker 实例首次初始化时绑定固定按钮 Button_TrackQuest。 */
	virtual void NativeOnInitialized() override;

	/** 重新挂载到视口时幂等恢复按钮绑定，兼容 RemoveFromParent 后的实例复用。 */
	virtual void NativeConstruct() override;

	/** Widget 真正拆除时解绑 Subsystem 和按钮，防止残留回调。 */
	virtual void NativeDestruct() override;

	/** 显示任务标题，对应 FQuestDisplayData::QuestTitle。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestTitle;

	/** 显示任务详细说明，对应 FQuestDisplayData::QuestDisplayDescription。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestDescription;

	/** 显示当前 EQuestState 转换后的本地化文本。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestState;

	/**
	 * 动态目标行容器。
	 * 通过 ObjectiveRowPool 池化复用 UQuestObjectiveRowWidget，多余行折叠隐藏。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> VerticalBox_ObjectiveList;

	/**
	 * 覆盖在 FoldRow 视觉区域上的透明按钮。
	 * HUD 模式隐藏，Journal 模式显示；点击只广播请求，不直接修改任务规则。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> Button_TrackQuest;

	/** 追踪按钮上的文案文本块；用于同步切换“追踪任务 / 取消追踪”。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_TrackQuestLabel;

	/** 可选 HUD 模式轻量化顶带底图（T_HUD_Quest_Ribbon）；Journal 预览模式自动折叠。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> HUDHeaderBacking;

	/** 可选 HUD 模式任务说明暗烟底衬；Journal 预览模式自动折叠。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> HUDBodyBacking;

	/** 可选 Journal 预览模式内嵌暗石背板（T_Menu_Panel_Inset_9Slice）；HUD 模式自动折叠。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> JournalPanelBacking;

	/** 可选顶部模式标签（HUD 显示“当前追踪”，Journal 显示“任务详情”）。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_HeaderCaption;

	/** 可选主列容器，用于在 HUD 紧凑模式与 Journal 宽裕留白模式之间切换内边距。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> VBox_TrackerContent;

	/** 可选目标分区副标题（Journal 预览模式显示“阶段目标”，HUD 模式折叠）。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> Text_ObjectivesCaption;

	/** 可选一体化任务卡片容器（HUD 模式下自动包紧内容，Journal 模式下 Fill 占满右栏使底部按钮贴底）。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> Overlay_UnifiedQuestCard;

	/** 可选目标滚动容器高度上限盒（HUD 模式下限高 180px 且贴紧说明，Journal 模式下解除限高并 Fill）。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> SizeBox_ObjectivesScroll;

	/** 动态目标行使用的 WBP 类，应在 WBP_QuestTracker Class Defaults 中配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务目标行控件类"))
	TSubclassOf<UQuestObjectiveRowWidget> QuestObjectiveRowClass;

private:
	/** 任务运行时变化后的 HUD 模式刷新回调；忽略与当前全局追踪任务无关的后台任务通知。 */
	UFUNCTION()
	void HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID);

	/** 全局 TrackedGameplayTag 改变后的 HUD 模式刷新回调。 */
	UFUNCTION()
	void HandleTrackedQuestChanged(FGameplayTag NewTrackedQuestID);

	/** 透明追踪按钮回调；只有 Journal 预览模式会向外广播。 */
	UFUNCTION()
	void HandleTrackQuestClicked();

	/** 把一份快照应用到现有文本控件并按池化策略更新目标行。 */
	void ApplyQuestDisplayData(const FQuestDisplayData& QuestDisplayData);

	/** 清空所有动态显示数据并折叠全部池化目标行，不切换整个 Tracker 的可见性。 */
	void ClearQuestDisplay();

	/** 对称解绑 HUD 模式注册的两个 Subsystem 委托，并清空弱引用。 */
	void UnbindQuestRuntimeChanged();

	/**
	 * HUD 模式使用的任务 Subsystem 弱引用。
	 * Journal 模式会主动清空它，确保右栏预览不会被全局事件意外覆盖。
	 */
	TWeakObjectPtr<UDialogueQuestSubsystem> DialogueQuestSubsystem;

	/**
	 * 池化复用的任务目标行控件列表，避免每次目标计数变动频繁 ClearChildren 与 CreateWidget。
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UQuestObjectiveRowWidget>> ObjectiveRowPool;

	/**
	 * false 表示 HUD 自动模式，true 表示 Journal 手动预览模式。
	 * 此字段决定是否允许 DisplayQuestData 和追踪按钮请求。
	 */
	bool bJournalPreviewMode = false;
};

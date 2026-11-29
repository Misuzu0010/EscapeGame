// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeDialogueTypes.h"
#include "GameplayTagContainer.h"

#include "QuestTrackerWidget.generated.h"

class UDialogueQuestSubsystem;
class UQuestObjectiveRowWidget;
class UButton;
class UTextBlock;
class UVerticalBox;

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

	/** 清空标题、描述、状态和动态目标行，但保留 Tracker 的静态背景结构。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void ClearDisplayedQuest();

	/** 根据 Journal 是否有有效 SelectedQuestID，启用或禁用追踪请求按钮。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetTrackRequestEnabled(bool bEnabled);

	/** Journal 监听此事件，并用自己的 SelectedQuestID 形成完整追踪请求。 */
	UPROPERTY(BlueprintAssignable, Category="Quest", meta = (DisplayName = "追踪任务请求事件"))
	FOnTrackQuestRequested OnTrackQuestRequested;

protected:
	/** 同一 Tracker 实例只执行一次，用于绑定自身固定的 Button_TrackQuest。 */
	virtual void NativeOnInitialized() override;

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
	 * 每次 ApplyQuestDisplayData 都会清空，然后按 Objectives 创建 UQuestObjectiveRowWidget。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> VerticalBox_ObjectiveList;

	/**
	 * 覆盖在 FoldRow 视觉区域上的透明按钮。
	 * HUD 模式隐藏，Journal 模式显示；点击只广播请求，不直接修改任务规则。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> Button_TrackQuest;

	/** 动态目标行使用的 WBP 类，应在 WBP_QuestTracker Class Defaults 中配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务目标行控件类"))
	TSubclassOf<UQuestObjectiveRowWidget> QuestObjectiveRowClass;

private:
	/** 任意任务内容变化后的 HUD 模式刷新回调。 */
	UFUNCTION()
	void HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID);

	/** 全局 TrackedGameplayTag 改变后的 HUD 模式刷新回调。 */
	UFUNCTION()
	void HandleTrackedQuestChanged(FGameplayTag NewTrackedQuestID);

	/** 透明追踪按钮回调；只有 Journal 预览模式会向外广播。 */
	UFUNCTION()
	void HandleTrackQuestClicked();

	/** 把一份快照应用到现有文本控件并完整重建目标行。 */
	void ApplyQuestDisplayData(const struct FQuestDisplayData& QuestDisplayData);

	/** 清空所有动态显示数据，不切换整个 Tracker 的可见性。 */
	void ClearQuestDisplay();

	/** 对称解绑 HUD 模式注册的两个 Subsystem 委托，并清空弱引用。 */
	void UnbindQuestRuntimeChanged();

	/**
	 * HUD 模式使用的任务 Subsystem 弱引用。
	 * Journal 模式会主动清空它，确保右栏预览不会被全局事件意外覆盖。
	 */
	TWeakObjectPtr<UDialogueQuestSubsystem> DialogueQuestSubsystem;

	/**
	 * false 表示 HUD 自动模式，true 表示 Journal 手动预览模式。
	 * 此字段决定是否允许 DisplayQuestData 和追踪按钮请求。
	 */
	bool bJournalPreviewMode = false;
};

// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeQuestTypes.h"

#include "QuestJournalWidget.generated.h"

class UButton;
class UDialogueQuestSubsystem;
class UQuestListRowWidget;
class UQuestTrackerWidget;
class UTextBlock;
class UVerticalBox;

/**
 * Journal 右栏请求把当前预览任务设为全局追踪任务时广播。
 * 这里只传递稳定的 QuestID，不传 Widget 或运行时状态指针，避免 UI 与规则层相互持有。
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnQuestJournalTrackRequested, FGameplayTag, QuestID);

/** Journal 关闭按钮或 Esc 快捷键触发时广播，由 PlayerController 统一管理隐藏与输入模式切换。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnQuestJournalCloseRequested);

UCLASS()
class ESCAPEGAME_API UQuestJournalWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 注入任务 Subsystem，并建立 Journal 对任务变化事件的监听。
	 * 重复调用时会先解绑旧 Subsystem，因此角色重生或 GameInstance 切换不会留下重复回调。
	 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void InitializeQuestJournal(UDialogueQuestSubsystem* NewQuestSubsystem);

	/** 显示常驻的 Journal；只有缓存为脏时才刷新任务行池。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void ShowQuestJournal();

	/** 使用 Collapsed 隐藏 Journal，保留动态任务行池、快照缓存和 Subsystem 委托。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void HideQuestJournal();

	/**
	 * 从 Subsystem 获取最新快照，完成过滤、排序、池化行复用和选择恢复。
	 * 这是完整刷新入口，不应该在 Tick 中调用。
	 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void RefreshQuestJournal();

	/** 返回逻辑上的打开状态；不要用 IsInViewport，因为本 Widget 会一直留在 Viewport 中。 */
	UFUNCTION(BlueprintPure, Category="Quest")
	bool IsQuestJournalVisible() const { return bIsJournalVisible; }

	/**
	 * UI 层向外发送的追踪命令。
	 * 规则层 SetTrackedQuest 消费本事件并执行合法性校验；UI 不直接写 TrackedGameplayTag。
	 */
	UPROPERTY(BlueprintAssignable, Category="Quest", meta = (DisplayName = "追踪任务请求事件"))
	FOnQuestJournalTrackRequested OnTrackQuestRequested;

	/** Journal 关闭请求事件；由 PlayerController 接管隐藏与输入模式切换，避免蓝图绕过状态机。 */
	UPROPERTY(BlueprintAssignable, Category="Quest", meta = (DisplayName = "关闭任务日志事件"))
	FOnQuestJournalCloseRequested OnCloseRequested;

protected:
	/** 首次初始化时开启键盘焦点并绑定关闭按钮。 */
	virtual void NativeOnInitialized() override;

	/** 进入视口时幂等恢复关闭按钮绑定。 */
	virtual void NativeConstruct() override;

	/** Widget 真正退出生命周期时解绑子系统、右栏 Tracker、关闭按钮及池内所有任务行委托。 */
	virtual void NativeDestruct() override;

	/** 支持 Esc / 任务快捷键关闭，以及背包/属性快捷键无缝切页。 */
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** WBP_QuestJournal 关闭按钮，统一由 C++ 转发给 Controller 关闭。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> Button_CloseJournal;

	/** 顶部统一菜单导航按钮：切换至角色属性页。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> Button_NavAttributes;

	/** 顶部统一菜单导航按钮：切换至背包页。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> Button_NavInventory;

	/**
	 * WBP_QuestJournal 左栏中的动态任务容器。
	 * 通过 QuestRows 池化复用 WBP_QuestRow，多余行折叠并重置显示。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> VerticalBox_QuestList;

	/**
	 * Journal 右栏嵌入的 WBP_QuestTracker 实例。
	 * 它工作在手动预览模式，只显示 SelectedQuestID 对应快照，不自动读取全局追踪任务。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UQuestTrackerWidget> QuestTrackWidget;

	/**
	 * 动态任务行使用的 Widget Blueprint 类，Class Defaults 中应配置为 WBP_QuestRow。
	 * 使用 TSubclassOf 保证编辑器只能选择 UQuestListRowWidget 的派生类。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务行控件类"))
	TSubclassOf<UQuestListRowWidget> QuestRowClass;

private:
	/** 响应关闭按钮或 Esc 键，通过 OnCloseRequested 交还控制器。 */
	UFUNCTION()
	void HandleCloseButtonClicked();

	/** 顶部导航页签切换至角色属性页。 */
	UFUNCTION()
	void HandleNavAttributesClicked();

	/** 顶部导航页签切换至背包页。 */
	UFUNCTION()
	void HandleNavInventoryClicked();

	/** Subsystem 告知某项任务状态变化；打开时立即刷新，关闭时只设置 Dirty。 */
	UFUNCTION()
	void HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID);

	/** Subsystem 告知全局追踪任务变化；同步刷新左栏追踪星标与右栏按钮文案。 */
	UFUNCTION()
	void HandleTrackedQuestChanged(FGameplayTag NewTrackedQuestID);

	/** 接收某个动态任务行的点击结果，并把该 QuestID 设为 Journal 当前预览选择。 */
	UFUNCTION()
	void HandleQuestRowSelected(FGameplayTag QuestID);

	/** 接收右栏 Tracker 的按钮请求，并把当前 SelectedQuestID 通过公共委托交给规则层。 */
	UFUNCTION()
	void HandleTrackQuestRequested();

	/** 按需更新左栏空列表提示文案显隐。 */
	void UpdateEmptyListIndicator(bool bShowEmpty);

	/** 从当前 Subsystem 解绑任务变化事件，并清空弱引用。 */
	void UnbindQuestSubsystem();

	/** 列表刷新后按“旧选择 -> 全局追踪 -> 第一项”的顺序恢复有效选择。 */
	void RestoreSelection();

	/** 应用新的选择 ID，同时更新所有任务行的选中视觉和右栏预览。 */
	void ApplySelectedQuest(FGameplayTag QuestID);

	/** 根据 SelectedQuestID 从缓存中找到快照，并交给右栏 Tracker 显示。 */
	void RefreshSelectedQuestPreview();

	/** 在当前 UI 快照缓存中按稳定 QuestID 查找任务；不直接访问 QuestRuntimeMap。 */
	const FQuestDisplayData* FindCachedQuestData(FGameplayTag QuestID) const;

	/**
	 * 任务数据源的弱引用。
	 * Journal 不拥有 GameInstanceSubsystem；使用弱引用可在外部生命周期结束后安全判空。
	 */
	TWeakObjectPtr<UDialogueQuestSubsystem> QuestSubsystem;

	/**
	 * 池化复用的动态任务行实例列表。
	 * UPROPERTY 保证 GC 能追踪这些 UObject；超出可见任务数的行设为 Collapsed 并重置状态。
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UQuestListRowWidget>> QuestRows;

	/** 列表为空时展示在 VerticalBox_QuestList 内的提示文案。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EmptyListText;

	/**
	 * 当前所有可见任务行的显示快照缓存（仅包含本轮可见任务）。
	 * 它只是 UI 缓存，不是任务真相；任务真相始终位于 UDialogueQuestSubsystem。
	 */
	TArray<FQuestDisplayData> CachedQuestList;

	/**
	 * Journal 当前正在右栏预览的任务 ID。
	 * 它与 Subsystem 的全局 TrackedGameplayTag 相互独立，单击任务行只修改此字段。
	 */
	FGameplayTag SelectedQuestID;

	/**
	 * true 表示 Subsystem 在上次刷新后发生了任务变化，或某个任务行创建失败需要重试。
	 * Journal 关闭时只设置该标记；下次打开才进行完整刷新。
	 */
	bool bQuestListDirty = true;

	/**
	 * Journal 的逻辑可见状态。
	 * 不能用 IsInViewport 代替，因为缓存策略要求 Widget 创建后始终留在 Viewport。
	 */
	bool bIsJournalVisible = false;
};

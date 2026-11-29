#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeDialogueTypes.h"

#include "QuestListRowWidget.generated.h"

class UButton;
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

	/** 通知 WBP 切换选中视觉；具体 Brush、颜色和动画仍由美术蓝图决定。 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetSelected(bool bSelected);

	/** 返回本行当前代表的任务 ID，供 Journal 按 ID 更新选中态，避免依赖数组索引对齐。 */
	UFUNCTION(BlueprintPure, Category="Quest")
	FGameplayTag GetQuestID() const { return CachedQuestID; }

	/** 玩家单击本行后广播，由 UQuestJournalWidget 负责修改 SelectedQuestID。 */
	UPROPERTY(BlueprintAssignable, Category="Quest", meta = (DisplayName = "任务选中事件"))
	FOnQuestListRowSelected OnQuestSelected;

protected:
	/** 同一 Row 实例只调用一次，在这里绑定固定按钮可避免重复 AddDynamic。 */
	virtual void NativeOnInitialized() override;

	/** 覆盖整行的选择按钮；必须在 WBP_QuestRow 中勾选 Is Variable。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> Button_SelectQuest;

	/** 显示 FQuestDisplayData::QuestTitle 的标题文本。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestTitle;

	/**
	 * 任务目标距离文本。
	 * 本轮尚无可靠世界目标位置，因此固定显示“--”，字段保留给后续距离解析切片。
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestDistance;

	/** 显示任务状态；本轮只映射 Active=进行中、ReadyToTurnIn=可提交。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestStatus;

	// 美术选中态由 WBP 自己表现，C++ 只通知状态变化。
	UFUNCTION(BlueprintImplementableEvent, Category="Quest", meta=(DisplayName="应用任务行选中状态"))
	void BP_ApplySelectedState(bool bSelected);

private:
	/** Button_SelectQuest 的内部回调；验证 CachedQuestID 后再发出 OnQuestSelected。 */
	UFUNCTION()
	void HandleSelectQuestClicked();

	/**
	 * 本行对应的稳定任务标识，由 SetQuestData 写入。
	 * 点击事件只传递该 ID，不传递可能过期的 FQuestDisplayData 指针。
	 */
	FGameplayTag CachedQuestID;
};

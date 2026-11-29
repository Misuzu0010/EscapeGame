// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeDialogueRuntimeTypes.h"
#include "GameplayTagContainer.h"
#include "DialogueWidget.generated.h"

class UButton;
class UDialogueQuestSubsystem;
class UDialogueOptionWidget;
class UImage;
class UTextBlock;
class UVerticalBox;

// 主对话界面控件。
// 弱持有 UDialogueQuestSubsystem，监听节点切换与会话结束，池化复用选项控件并支持无选项节点继续/跳过。
UCLASS()
class ESCAPEGAME_API UDialogueWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 注入对话子系统弱引用、绑定节点变化与会话结束事件，并立即刷新当前对白内容。
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void InitializeDialogueWidget(UDialogueQuestSubsystem* InDialogueSubsystem);

	// 从当前活跃会话拉取节点正文、说话者信息、头像、继续提示与可用选项（池化复用）。
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void RefreshFromDialogue();

	// 供蓝图安全读取当前弱引用的对话子系统。
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	UDialogueQuestSubsystem* GetDialogueSubsystem() const { return DialogueSubsystem.Get(); }

	// 选项控件点击回调，提交选择给子系统并在停留在同节点时兜底刷新。
	UFUNCTION()
	void HandleDialogueOptionClicked(FGameplayTag OptionID);

protected:
	// 控件首次初始化时开启键盘焦点支持并单次绑定跳过按钮。
	virtual void NativeOnInitialized() override;

	// 控件重新进入视口时幂等恢复按钮与池化选项委托，兼容 Controller 复用实例。
	virtual void NativeConstruct() override;

	// 控件移出视口或销毁时对称解绑子系统、跳过按钮及池内选项委托。
	virtual void NativeDestruct() override;

	// 支持 SpaceBar / Enter / Escape 推进无选项节点或触发可跳过关闭，避免对白卡死。
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// 动态选项列表容器，需与 WBP_Dialogue 契约保持一致。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> OptionsBox;

	// 说话者名称文本块。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SpeakerNameTextBlock;

	// 当前节点对白正文文本块。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SpeakerContextTextBlock;

	// 跳过/继续工具按钮，对接 WBP_Dialogue 既有控件。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_Skip;

	// 说话者头像图像控件，对接 WBP_Dialogue 既有控件。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SpeakerPortrait;

	// 无选项节点时展示的继续指示图标，提示玩家可按键或点击推进关闭。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_ContinueIndicator;

	// 动态创建的对话选项行蓝图类，需在 WBP_Dialogue Class Defaults 配置为 WBP_DialogueOption。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dialogue", meta = (DisplayName = "对话选项控件类"))
	TSubclassOf<UDialogueOptionWidget> OptionWidgetClass;

private:
	// 监听子系统节点切换通知，触发界面内容与选项池刷新。
	UFUNCTION()
	void HandleDialogueNodeChanged(FGameplayTag NewNodeID);

	// 监听子系统对话结束通知，折叠全部选项与继续提示。
	UFUNCTION()
	void HandleConversationEnded(EInterruptReason Reason);

	// 响应跳过按钮点击：无选项时推进关闭，有选项时尝试按策略跳过。
	UFUNCTION()
	void HandleSkipButtonClicked();

	// 对称解绑当前对话子系统的节点变化与会话结束委托。
	void UnbindDialogueSubsystem();

	// 折叠全部池化选项控件，避免切节点或关闭后残留可见按钮。
	void CollapseAllPooledOptions();

	// 对话子系统弱引用，避免 Widget 反向强持 GameInstanceSubsystem。
	TWeakObjectPtr<UDialogueQuestSubsystem> DialogueSubsystem;

	// 池化复用的对话选项控件列表，按需扩容，多余项折叠隐藏而非频繁销毁重建。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UDialogueOptionWidget>> OptionWidgetPool;
};

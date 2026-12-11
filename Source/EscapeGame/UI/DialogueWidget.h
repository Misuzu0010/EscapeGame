// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeDialogueRuntimeTypes.h"
#include "GameplayTagContainer.h"
#include "DialogueWidget.generated.h"

class UBorder;
class UButton;
class UDialogueQuestSubsystem;
class UDialogueOptionWidget;
class UImage;
class UOverlay;
class UScrollBox;
class UTextBlock;
class UVerticalBox;

// 主对话界面控件。
// 弱持有 UDialogueQuestSubsystem，监听节点切换与会话结束，池化复用选项控件并支持历史回看、禁用提示与无选项继续/跳过。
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

	// 开关当前会话的对白历史回看面板。
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void ToggleHistoryOverlay();

	// 供蓝图安全读取当前弱引用的对话子系统。
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	UDialogueQuestSubsystem* GetDialogueSubsystem() const { return DialogueSubsystem.Get(); }

	// 选项控件点击回调，提交选择给子系统并在停留在同节点时兜底刷新。
	UFUNCTION()
	void HandleDialogueOptionClicked(FGameplayTag OptionID);

protected:
	// 控件首次初始化时开启键盘焦点支持并单次绑定跳过/历史按钮。
	virtual void NativeOnInitialized() override;

	// 控件重新进入视口时幂等恢复按钮与池化选项委托，兼容 Controller 复用实例。
	virtual void NativeConstruct() override;

	// 控件移出视口或销毁时对称解绑子系统、按钮及池内选项委托。
	virtual void NativeDestruct() override;

	// 预览阶段拦截 SpaceBar / Enter / Escape，避免子按钮持有焦点导致快捷键失效。
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// 点击对白面板空白区可在无选项节点推进/关闭会话。
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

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

	// 历史回看工具按钮，对接 WBP_Dialogue 既有控件。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_History;

	// 说话者头像图像控件，对接 WBP_Dialogue 既有控件。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SpeakerPortrait;

	// 左侧头像整框容器；无有效头像纹理时自动收折，避免显示空白八角框。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> Overlay_Portrait;

	// 说话者铭牌容器；无头像时自动左对齐至主框左侧，保持版面平衡。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> Overlay_Nameplate;

	// 对白正文滚动容器；防止长文本溢出底线并随头像显隐同步调整左右宽度。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UScrollBox> ScrollBox_SpeakerContext;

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

	// 响应历史按钮点击：开关本场会话的滚动对白记录面板。
	UFUNCTION()
	void HandleHistoryButtonClicked();

	// 响应历史弹窗内关闭按钮点击。
	UFUNCTION()
	void HandleCloseHistoryClicked();

	// 按需构建并刷新历史回看浮层。
	void EnsureHistoryOverlayBuilt();
	void RefreshHistoryOverlay();
	void SetHistoryOverlayVisible(bool bVisible);

	// 对称解绑当前对话子系统的节点变化与会话结束委托。
	void UnbindDialogueSubsystem();

	// 折叠全部池化选项控件，避免切节点或关闭后残留可见按钮。
	void CollapseAllPooledOptions();

	// 对话子系统弱引用，避免 Widget 反向强持 GameInstanceSubsystem。
	TWeakObjectPtr<UDialogueQuestSubsystem> DialogueSubsystem;

	// 池化复用的对话选项控件列表，按需扩容，多余项折叠隐藏而非频繁销毁重建。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UDialogueOptionWidget>> OptionWidgetPool;

	// 运行时按需构造的轻量对话历史回看浮层。
	UPROPERTY(Transient)
	TObjectPtr<UBorder> HistoryOverlayBorder;

	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> HistoryScrollBox;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> HistoryLinesBox;

	UPROPERTY(Transient)
	TObjectPtr<UButton> HistoryCloseButton;

	bool bHistoryOverlayVisible = false;
};

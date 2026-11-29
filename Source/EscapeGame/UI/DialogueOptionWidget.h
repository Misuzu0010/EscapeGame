// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"

#include "DialogueOptionWidget.generated.h"

class UButton;
class UTextBlock;

// 单个对话选项按钮点击后广播该选项的稳定 GameplayTag。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDialogueOptionClicked, FGameplayTag, OptionID);

// 对话选项单行控件，支持被 UDialogueWidget 池化复用。
UCLASS()
class ESCAPEGAME_API UDialogueOptionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 写入本选项的标识与展示文本；按钮点击委托已在生命周期钩子中单次绑定，此处不重复绑定。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void InitializeOption(const FGameplayTag& InOptionID, const FText& InOptionText);

	// 设置该选项的可用状态（对应 bHideWhenUnavailable=false 的条件未满足选项）及不可选提示。
	UFUNCTION(BlueprintCallable, Category="Dialogue")
	void SetOptionEnabled(bool bInEnabled, const FText& InUnavailableHint = FText::GetEmpty());

	// 玩家点击该选项时触发，由上层 DialogueWidget 转发给子系统。
	UPROPERTY(BlueprintAssignable, Category="Dialogue", meta = (DisplayName = "对话选项点击事件"))
	FOnDialogueOptionClicked OnOptionClicked;

protected:
	// 控件初始化时单次绑定 OptionButton 点击事件。
	virtual void NativeOnInitialized() override;

	// 控件重新进入视口时幂等恢复按钮绑定，兼容 RemoveFromParent 后复用。
	virtual void NativeConstruct() override;

	// 控件移出视口或销毁时对称解绑按钮事件，防止残留回调。
	virtual void NativeDestruct() override;

	// 选项点击按钮，需在 WBP_DialogueOption 中勾选 Is Variable。
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> OptionButton;

	// 选项文案文本块。
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> OptionTextBlock;

private:
	// 本选项当前绑定的稳定选项标识。
	UPROPERTY()
	FGameplayTag OptionID;

	// 内部按钮点击回调，校验有效 OptionID 后对外广播。
	UFUNCTION()
	void HandleButtonClicked();
};

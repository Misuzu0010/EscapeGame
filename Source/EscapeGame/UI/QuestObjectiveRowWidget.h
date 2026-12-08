// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeQuestTypes.h"

#include "QuestObjectiveRowWidget.generated.h"

class UImage;
class UTextBlock;

UCLASS()
class ESCAPEGAME_API UQuestObjectiveRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 用一份目标显示快照刷新本行。
	 * 本控件只负责文字映射，不持有 Subsystem，也不修改目标运行时进度。
	 */
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetObjectiveData(const FQuestObjectiveDisplayData& ObjectiveData);

protected:
	/** 显示任务定义中的目标描述，例如“收集大门钥匙”。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ObjectiveDescription;

	/** 显示运行时进度与定义目标数，格式为“CurrentCount / RequiredCount”。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ObjectiveProgress;

	/** 目标完成时显示完成标记，未完成时保持空文本。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ObjectiveCompletion;

	/** 可选目标星菱标记图标（进行中 T_HUD_Quest_StarPin_Active / 已完成 T_HUD_Quest_StarPin_Done）。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> Image_ObjectivePin;
};

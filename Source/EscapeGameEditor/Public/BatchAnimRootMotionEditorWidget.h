#pragma once

#include "CoreMinimal.h"
#include "EditorUtilityWidget.h"
#include "BatchAnimRootMotionEditorWidget.generated.h"

class UButton;
class UCheckBox;
class UTextBlock;

UCLASS()
class ESCAPEGAMEEDITOR_API UBatchAnimRootMotionEditorWidget : public UEditorUtilityWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;

private:
	/** 执行批处理的按钮。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ExecuteButton = nullptr;

	/** 根骨骼运动目标值：勾选启用，不勾选关闭。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCheckBox> EnableRootMotionValue = nullptr;

	/** 强制根骨骼锁定目标值：勾选启用，不勾选关闭。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCheckBox> ForceRootLockValue = nullptr;

	/** 标准化根运动范围目标值：勾选启用，不勾选关闭。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCheckBox> UseNormalizedRootMotionScaleValue = nullptr;

	/** 显示最近一次批处理结果。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText = nullptr;

	UFUNCTION()
	void ExecuteBatch();
};

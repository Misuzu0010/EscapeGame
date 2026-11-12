#pragma once

#include "CoreMinimal.h"
#if WITH_EDITOR
#include "EditorUtilityWidget.h"
#include "BatchAnimRootMotionEditorWidget.generated.h"

class UButton;
class UCheckBox;
class UTextBlock;

UCLASS()
class ESCAPEGAME_API UBatchAnimRootMotionEditorWidget : public UEditorUtilityWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;

private:
	// 执行批处理的按钮。
#if WITH_EDITORONLY_DATA
	UPROPERTY(meta = (BindWidget))
	UButton* ExecuteButton = nullptr;
	// 根骨骼运动目标值：勾选启用，不勾选关闭。
	UPROPERTY(meta = (BindWidget))
	UCheckBox* EnableRootMotionValue = nullptr;
	// 强制根骨骼锁定目标值：勾选启用，不勾选关闭。
	UPROPERTY(meta = (BindWidget))
	UCheckBox* ForceRootLockValue = nullptr;
	// 标准化根运动范围目标值：勾选启用，不勾选关闭。
	UPROPERTY(meta = (BindWidget))
	UCheckBox* UseNormalizedRootMotionScaleValue = nullptr;

	// 显示最近一次批处理结果。
	UPROPERTY(meta = (BindWidget))
	UTextBlock* StatusText = nullptr;
#endif

	UFUNCTION()
	void ExecuteBatch();
};
#endif

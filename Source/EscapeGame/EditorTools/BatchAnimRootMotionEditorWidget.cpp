#include "BatchAnimRootMotionEditorWidget.h"

#if WITH_EDITOR
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/TextBlock.h"
#include "EditorAssetLibrary.h"
#include "EditorUtilityLibrary.h"
#include "Animation/AnimSequence.h"

void UBatchAnimRootMotionEditorWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ExecuteButton)
	{
		ExecuteButton->OnClicked.RemoveDynamic(this, &UBatchAnimRootMotionEditorWidget::ExecuteBatch);
		ExecuteButton->OnClicked.AddDynamic(this, &UBatchAnimRootMotionEditorWidget::ExecuteBatch);
	}
}

void UBatchAnimRootMotionEditorWidget::ExecuteBatch()
{
	int32 ChangedCount = 0;
	int32 UnchangedCount = 0;
	int32 SkippedCount = 0;
	int32 FailedCount = 0;

	const TArray<UObject*> SelectedAssets = UEditorUtilityLibrary::GetSelectedAssets();
	for (UObject* Asset : SelectedAssets)
	{
		UAnimSequence* Sequence = Cast<UAnimSequence>(Asset);
		if (!Sequence)
		{
			++SkippedCount;
			continue;
		}

		bool bAssetChanged = false;
		Sequence->Modify();
		if (EnableRootMotionValue && Sequence->bEnableRootMotion != EnableRootMotionValue->IsChecked())
		{
			Sequence->bEnableRootMotion = EnableRootMotionValue->IsChecked();
			bAssetChanged = true;
		}
		if (UseNormalizedRootMotionScaleValue && Sequence->bUseNormalizedRootMotionScale != UseNormalizedRootMotionScaleValue->IsChecked())
		{
			Sequence->bUseNormalizedRootMotionScale = UseNormalizedRootMotionScaleValue->IsChecked();
			bAssetChanged = true;
		}
		if (ForceRootLockValue && Sequence->bForceRootLock != ForceRootLockValue->IsChecked())
		{
			Sequence->bForceRootLock = ForceRootLockValue->IsChecked();
			bAssetChanged = true;
		}

		if (!bAssetChanged)
		{
			++UnchangedCount;
			continue;
		}
		Sequence->PostEditChange();
		if (UEditorAssetLibrary::SaveLoadedAsset(Sequence, true))
		{
			++ChangedCount;
		}
		else
		{
			++FailedCount;
		}
	}

	const FString Summary = FString::Printf(
		TEXT("资产批处理完成\n修改并保存：%d\n值未变化：%d\n跳过非 Anim Sequence：%d\n失败：%d"),
		ChangedCount, UnchangedCount, SkippedCount, FailedCount);
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Summary));
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Summary);
}
#endif

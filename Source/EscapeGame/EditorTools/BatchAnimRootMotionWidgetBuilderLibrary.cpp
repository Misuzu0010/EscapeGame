#include "BatchAnimRootMotionWidgetBuilderLibrary.h"

#if WITH_EDITOR
#include "BatchAnimRootMotionEditorWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/CheckBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "WidgetBlueprint.h"

bool UBatchAnimRootMotionWidgetBuilderLibrary::BuildBatchAnimRootMotionWidget(UWidgetBlueprint* WidgetBlueprint)
{
	if (!WidgetBlueprint)
	{
		return false;
	}

	WidgetBlueprint->Modify();
	WidgetBlueprint->ParentClass = UBatchAnimRootMotionEditorWidget::StaticClass();

	UWidgetTree* NewWidgetTree = NewObject<UWidgetTree>(WidgetBlueprint, NAME_None, RF_Transactional);
	WidgetBlueprint->WidgetTree = NewWidgetTree;

	UVerticalBox* Root = NewWidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Root"));
	NewWidgetTree->RootWidget = Root;

	UTextBlock* Instructions = NewWidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Instructions"));
	Instructions->SetText(FText::FromString(TEXT("选中 Anim Sequence 后点击应用。每项勾选=启用，不勾选=关闭。")));
	Root->AddChildToVerticalBox(Instructions);

	auto AddBooleanRule = [NewWidgetTree, Root](const FName ValueName, const FString& Label, const bool bDefaultValue)
	{
		UHorizontalBox* Row = NewWidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* ApplyLabel = NewWidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		ApplyLabel->SetText(FText::FromString(Label));
		UCheckBox* ValueCheck = NewWidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), ValueName);
		ValueCheck->bIsVariable = true;
		ValueCheck->SetIsChecked(bDefaultValue);
		Row->AddChildToHorizontalBox(ApplyLabel);
		Row->AddChildToHorizontalBox(ValueCheck);
		Root->AddChildToVerticalBox(Row);
	};

	AddBooleanRule(TEXT("EnableRootMotionValue"), TEXT("启用根骨骼运动"), true);
	AddBooleanRule(TEXT("ForceRootLockValue"), TEXT("强制根骨骼锁定"), true);
	AddBooleanRule(TEXT("UseNormalizedRootMotionScaleValue"), TEXT("使用标准化根运动范围"), true);

	UTextBlock* Status = NewWidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StatusText"));
	Status->bIsVariable = true;
	Status->SetText(FText::FromString(TEXT("等待执行。")));
	Root->AddChildToVerticalBox(Status);

	UButton* Button = NewWidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ExecuteButton"));
	Button->bIsVariable = true;
	UTextBlock* ButtonLabel = NewWidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ExecuteButtonLabel"));
	ButtonLabel->SetText(FText::FromString(TEXT("应用批处理设置")));
	Button->AddChild(ButtonLabel);
	Root->AddChildToVerticalBox(Button);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
	FKismetEditorUtilities::CompileBlueprint(WidgetBlueprint);
	return WidgetBlueprint->GeneratedClass != nullptr
		&& WidgetBlueprint->ParentClass == UBatchAnimRootMotionEditorWidget::StaticClass()
		&& WidgetBlueprint->WidgetTree->FindWidget(TEXT("ExecuteButton")) != nullptr
		&& WidgetBlueprint->WidgetTree->FindWidget(TEXT("StatusText")) != nullptr
		&& WidgetBlueprint->WidgetTree->FindWidget(TEXT("EnableRootMotionValue")) != nullptr
		&& WidgetBlueprint->WidgetTree->FindWidget(TEXT("ForceRootLockValue")) != nullptr
		&& WidgetBlueprint->WidgetTree->FindWidget(TEXT("UseNormalizedRootMotionScaleValue")) != nullptr;
}
#else
bool UBatchAnimRootMotionWidgetBuilderLibrary::BuildBatchAnimRootMotionWidget(UWidgetBlueprint* WidgetBlueprint)
{
	return false;
}
#endif

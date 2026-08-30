#include "UI/QuestListRowWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "QuestListRowWidget"

namespace
{
// Row 只处理 Journal 本轮允许显示的两种状态；其他状态属于错误输入。
FText GetJournalQuestStateText(const EQuestState QuestState)
{
	switch (QuestState)
	{
	case EQuestState::Active:
		return LOCTEXT("QuestStateActive", "进行中");
	case EQuestState::ReadyToTurnIn:
		return LOCTEXT("QuestStateReadyToTurnIn", "可提交");
	default:
		return LOCTEXT("QuestStateUnavailable", "不可用");
	}
}
}

void UQuestListRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!Button_SelectQuest)
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestRow 初始化失败：Button_SelectQuest 未绑定。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	// NativeOnInitialized 对同一实例只执行一次，适合绑定自身固定按钮。
	Button_SelectQuest->OnClicked.AddDynamic(this, &UQuestListRowWidget::HandleSelectQuestClicked);
}

void UQuestListRowWidget::SetQuestData(const FQuestDisplayData& QuestDisplayData, const bool bSelected)
{
	// 先缓存 ID，后续按钮点击只需广播稳定标识，不依赖外部快照的内存地址。
	CachedQuestID = QuestDisplayData.QuestID;

	if (Text_QuestTitle)
	{
		Text_QuestTitle->SetText(QuestDisplayData.QuestTitle);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestRow 显示不完整：Text_QuestTitle 未绑定。QuestID=%s。"),
			*CachedQuestID.ToString());
	}

	if (Text_QuestStatus)
	{
		Text_QuestStatus->SetText(GetJournalQuestStateText(QuestDisplayData.QuestState));
	}

	if (Text_QuestDistance)
	{
		// 距离目标的数据来源尚未设计，本轮明确显示占位而不是伪造距离。
		Text_QuestDistance->SetText(LOCTEXT("QuestDistanceUnavailable", "--"));
	}

	SetSelected(bSelected);
}

void UQuestListRowWidget::SetSelected(const bool bSelected)
{
	// C++ 不猜测美术层使用换图、颜色还是动画，只把逻辑状态交给 WBP。
	BP_ApplySelectedState(bSelected);
}

void UQuestListRowWidget::HandleSelectQuestClicked()
{
	if (!CachedQuestID.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestRow 点击被忽略：缓存的 QuestID 无效。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	OnQuestSelected.Broadcast(CachedQuestID);
}

#undef LOCTEXT_NAMESPACE

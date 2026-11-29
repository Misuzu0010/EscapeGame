// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Character/EscapeGameCharacter.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Core/EscapeGameplayTags.h"
#include "Dialogue/DialogueDefinition.h"
#include "Dialogue/DialogueParticipantComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Dialogue/QuestDefinition.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Actor.h"
#include "Interaction/InteractComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/ItemDefinition.h"
#include "Misc/AutomationTest.h"
#include "UI/CharacterAttributesMenuWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeUIPostureAndCombatPowerTest,
	"EscapeGame.UI.PostureDelegateAndCombatPower",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeUIPostureAndCombatPowerTest::RunTest(const FString& Parameters)
{
	AActor* DummyOwner = NewObject<AActor>(GetTransientPackage());
	UEscapeAttributeSet* Attr = NewObject<UEscapeAttributeSet>(DummyOwner);
	TestNotNull(TEXT("AttributeSet created"), Attr);
	if (!Attr)
	{
		return false;
	}

	Attr->InitHealth(100.f);
	Attr->InitMaxHealth(100.f);
	Attr->InitStamina(100.f);
	Attr->InitMaxStamina(100.f);
	Attr->InitPosture(100.f);
	Attr->InitMaxPosture(100.f);
	Attr->InitAttackPower(20.f);
	Attr->InitDefense(10.f);
	Attr->InitCriticalChance(20.f);
	Attr->InitCriticalDamage(150.f);

	const int32 BasePower = UCharacterAttributesMenuWidget::ComputeCombatPower(Attr);
	TestTrue(TEXT("CombatPower differs from raw AttackPower"), BasePower > FMath::RoundToInt(Attr->GetAttackPower()));

	Attr->InitAttackPower(35.f);
	const int32 HigherAttackPower = UCharacterAttributesMenuWidget::ComputeCombatPower(Attr);
	TestTrue(TEXT("CombatPower rises with AttackPower"), HigherAttackPower > BasePower);

	Attr->InitDefense(25.f);
	const int32 HigherDefensePower = UCharacterAttributesMenuWidget::ComputeCombatPower(Attr);
	TestTrue(TEXT("CombatPower rises with Defense"), HigherDefensePower > HigherAttackPower);

	Attr->InitCriticalChance(50.f);
	const int32 HigherCritPower = UCharacterAttributesMenuWidget::ComputeCombatPower(Attr);
	TestTrue(TEXT("CombatPower rises with CriticalChance"), HigherCritPower > HigherDefensePower);

	TestEqual(TEXT("Null AttributeSet returns 0 CombatPower"), UCharacterAttributesMenuWidget::ComputeCombatPower(nullptr), 0);

	// 验证架势变化经 PostAttributeChange 广播与上限钳制
	Attr->InitPosture(40.f);
	Attr->PostAttributeChange(UEscapeAttributeSet::GetPostureAttribute(), 100.f, 40.f);
	TestEqual(TEXT("Posture updated to 40"), Attr->GetPosture(), 40.f);

	float ClampedPosture = 50.f;
	Attr->InitMaxPosture(30.f);
	Attr->PreAttributeChange(UEscapeAttributeSet::GetPostureAttribute(), ClampedPosture);
	TestEqual(TEXT("Posture clamped to shrunk MaxPosture"), ClampedPosture, 30.f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeUIInventoryMergeAndTryUseTest,
	"EscapeGame.UI.InventoryMoveOrMergeAndTryUse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeUIInventoryMergeAndTryUseTest::RunTest(const FString& Parameters)
{
	UInventoryComponent* Inv = NewObject<UInventoryComponent>(GetTransientPackage());
	TestNotNull(TEXT("InventoryComponent created"), Inv);
	if (!Inv)
	{
		return false;
	}

	Inv->InventoryCapacity = 10;
	Inv->Items.SetNum(10);

	UItemDefinition* StackLogic = NewObject<UItemDefinition>(GetTransientPackage());
	StackLogic->bStackable = true;
	StackLogic->MaxStackCount = 5;
	StackLogic->bConsumeOnUse = true;

	FItemData PotionData;
	PotionData.ID = TEXT("TestPotion");
	PotionData.ItemType = EItemType::Tool;
	PotionData.ItemLogic = StackLogic;

	Inv->Items[0].ItemData = PotionData;
	Inv->Items[0].Count = 3;
	Inv->Items[0].bMarked = true;

	Inv->Items[1].ItemData = PotionData;
	Inv->Items[1].Count = 4;
	Inv->Items[1].bMarked = false;

	// 同类未满堆叠拖放应合并：槽位 1 填满到 5，槽位 0 剩余 2，标记保留
	TestTrue(TEXT("MoveOrMergeSlot merges matching partial stacks"), Inv->MoveOrMergeSlot(0, 1));
	TestEqual(TEXT("Target stack filled to MaxStackCount=5"), Inv->Items[1].Count, 5);
	TestEqual(TEXT("Source stack reduced to remainder 2"), Inv->Items[0].Count, 2);
	TestTrue(TEXT("Target preserves bMarked from source"), Inv->Items[1].bMarked);

	// 目标已满时退化为交换
	TestTrue(TEXT("MoveOrMergeSlot swaps when target is full"), Inv->MoveOrMergeSlot(0, 1));
	TestEqual(TEXT("Slot 0 now has 5 after swap"), Inv->Items[0].Count, 5);
	TestEqual(TEXT("Slot 1 now has 2 after swap"), Inv->Items[1].Count, 2);

	// 拖入空槽应移动（交换）
	TestTrue(TEXT("MoveOrMergeSlot moves into empty slot"), Inv->MoveOrMergeSlot(1, 3));
	TestTrue(TEXT("Slot 1 became empty"), Inv->Items[1].IsEmpty());
	TestEqual(TEXT("Slot 3 received count 2"), Inv->Items[3].Count, 2);

	// TryUseItem 空槽与无逻辑返回 false
	TestFalse(TEXT("TryUseItem rejects empty slot"), Inv->TryUseItem(1));
	TestFalse(TEXT("TryUseItem rejects out-of-range slot"), Inv->TryUseItem(99));

	FItemData NoLogicData;
	NoLogicData.ID = TEXT("PlainKey");
	NoLogicData.ItemType = EItemType::Key;
	NoLogicData.ItemLogic = nullptr;
	Inv->Items[4].ItemData = NoLogicData;
	Inv->Items[4].Count = 1;
	TestFalse(TEXT("TryUseItem rejects item without ItemLogic"), Inv->TryUseItem(4));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeUIDialogueTranscriptAndDisplayOptionsTest,
	"EscapeGame.UI.DialogueTranscriptDisplayOptionsAndSpeaker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeUIDialogueTranscriptAndDisplayOptionsTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GetTransientPackage());
	UDialogueQuestSubsystem* Sub = NewObject<UDialogueQuestSubsystem>(GI);
	TestNotNull(TEXT("DialogueQuestSubsystem created"), Sub);
	if (!Sub)
	{
		return false;
	}

	const FGameplayTag DialogueTag = EscapeGameplayTags::Dialogue_Gatekeeper_Intro;
	const FGameplayTag Node1Tag = EscapeGameplayTags::Dialogue_Node_Gatekeeper_Root;
	const FGameplayTag Node2Tag = EscapeGameplayTags::Dialogue_Node_Gatekeeper_KeyHint;
	const FGameplayTag OptPassTag = EscapeGameplayTags::Dialogue_Option_Gatekeeper_AskKey;
	const FGameplayTag OptLockedShowTag = EscapeGameplayTags::Dialogue_Option_Gatekeeper_TurnInKey;
	const FGameplayTag OptLockedHideTag = EscapeGameplayTags::Dialogue_Option_Gatekeeper_Leave;
	const FGameplayTag FlagTag = EscapeGameplayTags::Flag_World_MainGateUnlocked;
	const FGameplayTag SpeakerNPCTag = EscapeGameplayTags::NPC_Village_Gatekeeper;
	const FGameplayTag SpeakerPlayerTag = EscapeGameplayTags::Character_Focus_Player;

	UDialogueDefinition* Def = NewObject<UDialogueDefinition>(GetTransientPackage());
	Def->DialogueID = DialogueTag;
	Def->StartNodeID = Node1Tag;

	FDialogueNode Node1;
	Node1.NodeID = Node1Tag;
	Node1.SpeakerID = SpeakerNPCTag;
	Node1.SpeakerText = FText::FromString(TEXT("站住，你带钥匙了吗？"));

	FDialogueOption OptPass;
	OptPass.OptionID = OptPassTag;
	OptPass.OptionText = FText::FromString(TEXT("只是路过"));
	OptPass.NextNodeID = Node2Tag;
	OptPass.SortOrder = 1;
	Node1.Options.Add(OptPass);

	FDialogueCondition NeedFlag;
	NeedFlag.ConditionType = EDialogueConditionType::GlobalFlagIs;
	NeedFlag.FlagID = FlagTag;
	NeedFlag.ExpectedBoolValue = true;
	NeedFlag.FailureHint = FText::FromString(TEXT("需要地下室钥匙"));

	FDialogueOption OptLockedShow;
	OptLockedShow.OptionID = OptLockedShowTag;
	OptLockedShow.OptionText = FText::FromString(TEXT("出示钥匙"));
	OptLockedShow.Conditions.Add(NeedFlag);
	OptLockedShow.bHideWhenUnavailable = false;
	OptLockedShow.SortOrder = 2;
	Node1.Options.Add(OptLockedShow);

	FDialogueOption OptLockedHide;
	OptLockedHide.OptionID = OptLockedHideTag;
	OptLockedHide.OptionText = FText::FromString(TEXT("隐藏选项"));
	OptLockedHide.Conditions.Add(NeedFlag);
	OptLockedHide.bHideWhenUnavailable = true;
	OptLockedHide.SortOrder = 3;
	Node1.Options.Add(OptLockedHide);

	FDialogueNode Node2;
	Node2.NodeID = Node2Tag;
	Node2.SpeakerID = SpeakerPlayerTag;
	Node2.SpeakerText = FText::FromString(TEXT("那我先走了。"));

	Def->Nodes.Add(Node1);
	Def->Nodes.Add(Node2);

	Sub->LoadedDialogueDefinitions.Add(DialogueTag, Def);
	Sub->ActiveSession.DialogueID = DialogueTag;
	Sub->ActiveSession.CurrentNodeID = Node1Tag;
	Sub->ActiveSession.bIsActive = true;
	Sub->bConversationOpen = true;

	// GetAvailableOptions 仍只返回通过条件的 1 条；GetDisplayOptions 返回 2 条（保留 bHideWhenUnavailable=false）
	const TArray<FDialogueOption> Avail = Sub->GetAvailableOptions();
	const TArray<FDialogueOptionDisplayData> Display = Sub->GetDisplayOptions();
	TestEqual(TEXT("GetAvailableOptions returns only passing option"), Avail.Num(), 1);
	TestEqual(TEXT("GetDisplayOptions includes locked visible option and hides hidden one"), Display.Num(), 2);
	if (Display.Num() == 2)
	{
		TestTrue(TEXT("First option is available"), Display[0].bIsAvailable);
		TestFalse(TEXT("Second option is unavailable"), Display[1].bIsAvailable);
		TestEqual(TEXT("Unavailable hint propagated"), Display[1].UnavailableHint.ToString(), FString(TEXT("需要地下室钥匙")));
	}

	// 验证说话者名称解析
	TestEqual(TEXT("Player speaker tag resolves to 我"), Sub->ResolveSpeakerDisplayName(SpeakerPlayerTag).ToString(), FString(TEXT("我")));
	TestEqual(TEXT("NPC leaf tag resolves cleanly"), Sub->ResolveSpeakerDisplayName(SpeakerNPCTag).ToString(), FString(TEXT("Gatekeeper")));

	// 选择选项推进到 Node2 并检查会话历史记录
	TestTrue(TEXT("SelectOption succeeds"), Sub->SelectOption(OptPassTag));
	const TArray<FDialogueTranscriptEntry>& Transcript = Sub->GetActiveSessionTranscript();
	TestEqual(TEXT("Transcript recorded player choice and entered node"), Transcript.Num(), 2);
	if (Transcript.Num() == 2)
	{
		TestTrue(TEXT("Entry 0 is player choice"), Transcript[0].bIsPlayerChoice);
		TestEqual(TEXT("Entry 0 content matches option text"), Transcript[0].ContentText.ToString(), FString(TEXT("只是路过")));
		TestFalse(TEXT("Entry 1 is dialogue line"), Transcript[1].bIsPlayerChoice);
		TestEqual(TEXT("Entry 1 speaker resolved to 我"), Transcript[1].SpeakerName.ToString(), FString(TEXT("我")));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeUIQuestUntrackAndEnrichmentTest,
	"EscapeGame.UI.QuestUntrackAndDisplayDataEnrichment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeUIQuestUntrackAndEnrichmentTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GetTransientPackage());
	UDialogueQuestSubsystem* Sub = NewObject<UDialogueQuestSubsystem>(GI);
	TestNotNull(TEXT("DialogueQuestSubsystem created"), Sub);
	if (!Sub)
	{
		return false;
	}

	const FGameplayTag QuestTag = EscapeGameplayTags::Quest_Main_FindGateKey;
	const FGameplayTag ObjTag = EscapeGameplayTags::Quest_Objective_FindGateKey_CollectKey;

	UQuestDefinition* QuestDef = NewObject<UQuestDefinition>(GetTransientPackage());
	QuestDef->QuestID = QuestTag;
	QuestDef->QuestTitle = FText::FromString(TEXT("探索测试任务"));
	QuestDef->QuestDescription = FText::FromString(TEXT("测试奖励与可选目标透传"));

	FQuestObjectiveDefinition ObjDef;
	ObjDef.ObjectiveID = ObjTag;
	ObjDef.Description = FText::FromString(TEXT("寻找隐藏宝箱"));
	ObjDef.HintText = FText::FromString(TEXT("检查回廊尽头"));
	ObjDef.bOptional = true;
	ObjDef.RequiredCount = 1;
	QuestDef->Objectives.Add(ObjDef);

	FQuestRewardDefinition RewardDef;
	RewardDef.RewardType = ERewardType::Message;
	RewardDef.MessageText = FText::FromString(TEXT("生命药水 x2"));
	QuestDef->Rewards.Add(RewardDef);

	Sub->LoadedQuestDefinitions.Add(QuestTag, QuestDef);
	FQuestRuntimeState Runtime;
	Runtime.QuestID = QuestTag;
	Runtime.QuestState = EQuestState::Active;
	Sub->QuestRuntimeMap.Add(QuestTag, Runtime);

	TestFalse(TEXT("ClearTrackedQuest returns false when nothing tracked"), Sub->ClearTrackedQuest());
	TestTrue(TEXT("SetTrackedQuest succeeds"), Sub->SetTrackedQuest(QuestTag));

	FQuestDisplayData Data;
	TestTrue(TEXT("GetTrackedQuestDisplayData succeeds"), Sub->GetTrackedQuestDisplayData(Data));
	TestTrue(TEXT("bIsTracked is true"), Data.bIsTracked);
	TestEqual(TEXT("RewardSummaries propagated"), Data.RewardSummaries.Num(), 1);
	if (Data.RewardSummaries.Num() == 1)
	{
		TestEqual(TEXT("Reward text matches"), Data.RewardSummaries[0].ToString(), FString(TEXT("生命药水 x2")));
	}
	TestEqual(TEXT("Objective count matches"), Data.Objectives.Num(), 1);
	if (Data.Objectives.Num() == 1)
	{
		TestTrue(TEXT("Objective bOptional propagated"), Data.Objectives[0].bOptional);
		TestEqual(TEXT("Objective HintText propagated"), Data.Objectives[0].HintText.ToString(), FString(TEXT("检查回廊尽头")));
	}

	TestTrue(TEXT("ClearTrackedQuest succeeds when tracked"), Sub->ClearTrackedQuest());
	TestFalse(TEXT("TrackedGameplayTag cleared"), Sub->GetTrackedQuestID().IsValid());
	TestFalse(TEXT("Second ClearTrackedQuest is idempotent false"), Sub->ClearTrackedQuest());

	return true;
}

#endif

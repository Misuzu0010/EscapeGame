// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/AICharacter_1.h"
#include "Camera/CombatCameraFeedbackComponent.h"
#include "Camera/CombatCameraFeedbackProfile.h"
#include "Camera/EscapeSpringArmComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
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
#include "UI/RuntimePropertyTunerModel.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeUIRuntimePropertyTunerTest,
	"EscapeGame.UI.RuntimePropertyTunerReflection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeUIRuntimePropertyTunerTest::RunTest(const FString& Parameters)
{
	FRuntimePropertyTunerModel Model;

	// 1. 测试引擎组件 USpringArmComponent 反射扫描、Float/Bool/Vector 读写与还原
	USpringArmComponent* Boom = NewObject<USpringArmComponent>(GetTransientPackage());
	Boom->TargetArmLength = 400.f;
	Boom->SocketOffset = FVector(0.f, 0.f, 20.f);
	Boom->bEnableCameraLag = false;

	const FRuntimeTunerTargetEntry BoomTarget = Model.MakeSingleObjectTarget(Boom, TEXT("玩家与组件"), TEXT("组件"));
	const TArray<FRuntimeTunerPropertyEntry> BoomProps = Model.CollectProperties(BoomTarget, false);

	const FRuntimeTunerPropertyEntry* ArmProp = BoomProps.FindByPredicate([](const FRuntimeTunerPropertyEntry& E)
	{
		return E.PropertyPath == TEXT("TargetArmLength");
	});
	const FRuntimeTunerPropertyEntry* OffsetProp = BoomProps.FindByPredicate([](const FRuntimeTunerPropertyEntry& E)
	{
		return E.PropertyPath == TEXT("SocketOffset");
	});
	const FRuntimeTunerPropertyEntry* LagProp = BoomProps.FindByPredicate([](const FRuntimeTunerPropertyEntry& E)
	{
		return E.PropertyPath == TEXT("bEnableCameraLag");
	});

	TestNotNull(TEXT("SpringArm TargetArmLength discovered"), ArmProp);
	TestNotNull(TEXT("SpringArm SocketOffset discovered"), OffsetProp);
	TestNotNull(TEXT("SpringArm bEnableCameraLag discovered"), LagProp);
	if (!ArmProp || !OffsetProp || !LagProp)
	{
		return false;
	}

	TestTrue(TEXT("Write TargetArmLength=520"), Model.TryWriteFloat(*ArmProp, 520.0));
	TestEqual(TEXT("Boom->TargetArmLength updated"), Boom->TargetArmLength, 520.f);
	TestTrue(TEXT("TargetArmLength marked modified"), Model.IsModified(ArmProp->UniqueKey));

	TestTrue(TEXT("Write SocketOffset=(10,35,60)"), Model.TryWriteVector(*OffsetProp, FVector(10.0, 35.0, 60.0)));
	TestEqual(TEXT("Boom->SocketOffset updated"), Boom->SocketOffset, FVector(10.0, 35.0, 60.0));

	TestTrue(TEXT("Write bEnableCameraLag=true"), Model.TryWriteBool(*LagProp, true));
	TestTrue(TEXT("Boom->bEnableCameraLag updated"), Boom->bEnableCameraLag);
	TestEqual(TEXT("3 properties modified"), Model.GetModifiedCount(), 3);

	// 2. 测试嵌套 USTRUCT（DA_CombatCameraFeedback -> HeavyHit.Scale / HeavyHit.Priority）自动递归展开与 Clamp
	UCombatCameraFeedbackProfile* Profile = NewObject<UCombatCameraFeedbackProfile>(GetTransientPackage());
	Profile->HeavyHit.Scale = 1.0f;
	Profile->HeavyHit.Priority = 1;
	const FRuntimeTunerTargetEntry ProfileTarget = Model.MakeSingleObjectTarget(Profile, TEXT("关联配置资产"), TEXT("DA"));
	const TArray<FRuntimeTunerPropertyEntry> ProfileProps = Model.CollectProperties(ProfileTarget, false);

	const FRuntimeTunerPropertyEntry* HeavyScaleProp = ProfileProps.FindByPredicate([](const FRuntimeTunerPropertyEntry& E)
	{
		return E.PropertyPath == TEXT("HeavyHit.Scale");
	});
	const FRuntimeTunerPropertyEntry* HeavyPrioProp = ProfileProps.FindByPredicate([](const FRuntimeTunerPropertyEntry& E)
	{
		return E.PropertyPath == TEXT("HeavyHit.Priority");
	});
	TestNotNull(TEXT("Nested struct HeavyHit.Scale discovered"), HeavyScaleProp);
	TestNotNull(TEXT("Nested struct HeavyHit.Priority discovered"), HeavyPrioProp);
	if (!HeavyScaleProp || !HeavyPrioProp)
	{
		return false;
	}

	TestTrue(TEXT("Write negative HeavyHit.Scale clamps at 0"), Model.TryWriteFloat(*HeavyScaleProp, -3.5));
	TestEqual(TEXT("HeavyHit.Scale clamped to 0.0"), Profile->HeavyHit.Scale, 0.0f);
	TestTrue(TEXT("Write HeavyHit.Priority=5"), Model.TryWriteInt(*HeavyPrioProp, 5));
	TestEqual(TEXT("HeavyHit.Priority updated to 5"), Profile->HeavyHit.Priority, 5);

	// 3. 测试 Name 读写（敌人锁定挂点）与关键词过滤
	AAICharacter_1* DummyEnemy = NewObject<AAICharacter_1>(GetTransientPackage());
	DummyEnemy->CombatLockPointSocket = NAME_None;
	const FRuntimeTunerTargetEntry EnemyTarget = Model.MakeSingleObjectTarget(DummyEnemy, TEXT("敌人"), TEXT("敌"));
	const TArray<FRuntimeTunerPropertyEntry> EnemyProps = Model.CollectProperties(EnemyTarget, false);
	const FRuntimeTunerPropertyEntry* SocketProp = EnemyProps.FindByPredicate([](const FRuntimeTunerPropertyEntry& E)
	{
		return E.PropertyPath == TEXT("CombatLockPointSocket");
	});
	TestNotNull(TEXT("Enemy CombatLockPointSocket discovered"), SocketProp);
	if (SocketProp)
	{
		TestTrue(TEXT("Search matches property name"), FRuntimePropertyTunerModel::MatchesSearchFilter(*SocketProp, TEXT("LockPoint")));
		TestTrue(TEXT("Write CombatLockPointSocket"), Model.TryWriteTextValue(*SocketProp, TEXT("spine_03")));
		TestEqual(TEXT("Enemy socket updated"), DummyEnemy->CombatLockPointSocket, FName(TEXT("spine_03")));
	}

	// 4. 测试变更摘要、单项重置与全量恢复
	const FString Summary = Model.FormatModifiedSummary();
	TestTrue(TEXT("Summary contains TargetArmLength"), Summary.Contains(TEXT("TargetArmLength")));
	TestTrue(TEXT("Reset single property TargetArmLength"), Model.ResetProperty(*ArmProp));
	TestEqual(TEXT("Boom->TargetArmLength restored to 400"), Boom->TargetArmLength, 400.f);
	TestFalse(TEXT("TargetArmLength no longer modified"), Model.IsModified(ArmProp->UniqueKey));

	const int32 RestoredCount = Model.ResetAllModified();
	TestTrue(TEXT("ResetAllModified restored remaining items"), RestoredCount >= 4);
	TestEqual(TEXT("All changes cleared"), Model.GetModifiedCount(), 0);
	TestEqual(TEXT("SocketOffset restored"), Boom->SocketOffset, FVector(0.f, 0.f, 20.f));
	TestFalse(TEXT("bEnableCameraLag restored"), Boom->bEnableCameraLag);
	TestEqual(TEXT("HeavyHit.Scale restored"), Profile->HeavyHit.Scale, 1.0f);
	TestEqual(TEXT("HeavyHit.Priority restored"), Profile->HeavyHit.Priority, 1);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeCameraAntiClipAndCloseLockTest,
	"EscapeGame.UI.CameraAntiClipAndCloseLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeCameraAntiClipAndCloseLockTest::RunTest(const FString& Parameters)
{
	// 1. 校验玩家默认弹簧臂升级为 UEscapeSpringArmComponent，且玩家与敌人均忽略 ECC_Camera
	const AEscapeGameCharacter* PlayerCDO = GetDefault<AEscapeGameCharacter>();
	const UEscapeSpringArmComponent* EscapeBoom = PlayerCDO ? Cast<UEscapeSpringArmComponent>(PlayerCDO->GetCameraBoom()) : nullptr;
	TestNotNull(TEXT("Player CameraBoom uses UEscapeSpringArmComponent"), EscapeBoom);
	if (EscapeBoom)
	{
		TestTrue(TEXT("Default bOnlyCollideWithWorldStatic enabled"), EscapeBoom->bOnlyCollideWithWorldStatic);
		TestTrue(TEXT("Default bIgnorePawnsInCameraCollision enabled"), EscapeBoom->bIgnorePawnsInCameraCollision);
		TestTrue(TEXT("Default bSmoothCollisionRecovery enabled"), EscapeBoom->bSmoothCollisionRecovery);
	}
	if (PlayerCDO && PlayerCDO->GetCapsuleComponent())
	{
		TestEqual(TEXT("Player capsule ignores ECC_Camera"),
			PlayerCDO->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Camera), ECR_Ignore);
	}

	const AAICharacter_1* EnemyCDO = GetDefault<AAICharacter_1>();
	if (EnemyCDO && EnemyCDO->GetCapsuleComponent() && EnemyCDO->GetMesh())
	{
		TestEqual(TEXT("Enemy capsule ignores ECC_Camera"),
			EnemyCDO->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Camera), ECR_Ignore);
		TestEqual(TEXT("Enemy mesh ignores ECC_Camera"),
			EnemyCDO->GetMesh()->GetCollisionResponseToChannel(ECC_Camera), ECR_Ignore);
	}

	// 2. 校验弹簧臂撞墙拉近与离墙平滑恢复（不瞬间跳远）
	UEscapeSpringArmComponent* TestBoom = NewObject<UEscapeSpringArmComponent>(GetTransientPackage());
	TestBoom->CollisionPullInSpeed = 0.f; // 撞墙立即贴紧
	TestBoom->CollisionRecoverySpeed = 8.f;
	TestEqual(TEXT("Initial frame initializes to desired distance"),
		TestBoom->ComputeBlendedArmDistance(400.0, 400.0, false, 0.016f), 400.0);
	TestEqual(TEXT("Wall hit pulls in immediately when PullInSpeed=0"),
		TestBoom->ComputeBlendedArmDistance(400.0, 140.0, true, 0.016f), 140.0);
	const double RecoverStep = TestBoom->ComputeBlendedArmDistance(400.0, 400.0, false, 0.016f);
	TestTrue(TEXT("Recovery moves smoothly between 140 and 400"), RecoverStep > 140.0 && RecoverStep < 250.0);

	// 3. 校验近身锁定时不会因贴近敌人而异常上抬或压地，且贴身水平死区保持 Yaw
	const FRotator StartRot(-5.0, 120.0, 0.0);
	const FRotator CloseLowerEnemyRot = AEscapeGamePlayerController::ComputeCombatLockDesiredRotation(
		StartRot, FVector(60.0, 0.0, -55.0), -6.f, -22.f, 15.f, 260.f, 55.f);
	TestTrue(TEXT("Close enemy pitch stays within comfort floor (-22 deg) and prevents sky lift"),
		CloseLowerEnemyRot.Pitch >= -22.0 && CloseLowerEnemyRot.Pitch <= -10.0);

	const FRotator CloseTallBossRot = AEscapeGamePlayerController::ComputeCombatLockDesiredRotation(
		StartRot, FVector(80.0, 0.0, 160.0), 0.f, -22.f, 15.f, 260.f, 55.f);
	TestEqual(TEXT("Close tall Boss pitch clamped cleanly to +15 deg"), CloseTallBossRot.Pitch, 15.0);

	const FRotator NearPoleRot = AEscapeGamePlayerController::ComputeCombatLockDesiredRotation(
		StartRot, FVector(15.0, 10.0, -80.0), 0.f, -22.f, 15.f, 260.f, 55.f);
	TestEqual(TEXT("Yaw stays stable inside deadzone"), NearPoleRot.Yaw, 120.0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEscapeTunerGASAndTieringTest,
	"EscapeGame.UI.RuntimePropertyTunerGASAndTiering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FEscapeTunerGASAndTieringTest::RunTest(const FString& Parameters)
{
	FRuntimePropertyTunerModel Model;

	// 1. 校验“核心自研 vs 引擎基座核心”严格分离且置顶，冷门引擎字段默认隐藏
	UEscapeSpringArmComponent* EscapeBoom = NewObject<UEscapeSpringArmComponent>(GetTransientPackage());
	const FRuntimeTunerTargetEntry EscapeBoomTarget = Model.MakeSingleObjectTarget(EscapeBoom, TEXT("玩家与组件"), TEXT("自研"));
	const TArray<FRuntimeTunerPropertyEntry> CompactBoomProps = Model.CollectProperties(EscapeBoomTarget, false);

	int32 CustomIdx = INDEX_NONE;
	int32 EngineCoreIdx = INDEX_NONE;
	int32 DebugLagIdx = INDEX_NONE;
	for (int32 i = 0; i < CompactBoomProps.Num(); ++i)
	{
		if (CompactBoomProps[i].PropertyPath == TEXT("bOnlyCollideWithWorldStatic"))
		{
			CustomIdx = i;
		}
		else if (CompactBoomProps[i].PropertyPath == TEXT("TargetArmLength"))
		{
			EngineCoreIdx = i;
		}
		else if (CompactBoomProps[i].PropertyPath == TEXT("bDrawDebugLagMarkers"))
		{
			DebugLagIdx = i;
		}
	}
	TestTrue(TEXT("Custom anti-clip property discovered"), CustomIdx != INDEX_NONE);
	TestTrue(TEXT("Curated engine TargetArmLength discovered"), EngineCoreIdx != INDEX_NONE);
	TestTrue(TEXT("ProjectCustom sorted strictly before EngineCore"), CustomIdx != INDEX_NONE && EngineCoreIdx != INDEX_NONE && CustomIdx < EngineCoreIdx);
	if (CustomIdx != INDEX_NONE && EngineCoreIdx != INDEX_NONE)
	{
		TestEqual(TEXT("Custom property has ProjectCustom tier"), CompactBoomProps[CustomIdx].Tier, ERuntimeTunerPropertyTier::ProjectCustom);
		TestEqual(TEXT("TargetArmLength has EngineCore tier"), CompactBoomProps[EngineCoreIdx].Tier, ERuntimeTunerPropertyTier::EngineCore);
	}
	TestEqual(TEXT("Noisy bDrawDebugLagMarkers hidden in compact mode"), DebugLagIdx, INDEX_NONE);

	// 开启「完整引擎参数」后，冷门引擎字段以 EngineExtended 出现且排在末尾
	const TArray<FRuntimeTunerPropertyEntry> FullBoomProps = Model.CollectProperties(EscapeBoomTarget, true);
	const FRuntimeTunerPropertyEntry* ExtendedEntry = FullBoomProps.FindByPredicate([](const FRuntimeTunerPropertyEntry& E)
	{
		return E.PropertyPath == TEXT("bDrawDebugLagMarkers");
	});
	TestNotNull(TEXT("Noisy engine property visible in full engine mode"), ExtendedEntry);
	if (ExtendedEntry)
	{
		TestEqual(TEXT("Extended property classified as EngineExtended"), ExtendedEntry->Tier, ERuntimeTunerPropertyTier::EngineExtended);
	}

	// 2. 校验 UCharacterMovementComponent 精简白名单过滤冷门游泳/避障参数
	UCharacterMovementComponent* MoveComp = NewObject<UCharacterMovementComponent>(GetTransientPackage());
	const FRuntimeTunerTargetEntry MoveTarget = Model.MakeSingleObjectTarget(MoveComp, TEXT("玩家与组件"), TEXT("引擎"));
	const TArray<FRuntimeTunerPropertyEntry> CompactMoveProps = Model.CollectProperties(MoveTarget, false);
	TestTrue(TEXT("CharacterMovement compact view stays lean (<= 20 props)"), CompactMoveProps.Num() > 0 && CompactMoveProps.Num() <= 20);
	const bool bHasWalkSpeed = CompactMoveProps.ContainsByPredicate([](const FRuntimeTunerPropertyEntry& E) { return E.PropertyPath == TEXT("MaxWalkSpeed"); });
	const bool bHasSwimSpeed = CompactMoveProps.ContainsByPredicate([](const FRuntimeTunerPropertyEntry& E) { return E.PropertyPath == TEXT("MaxSwimSpeed"); });
	TestTrue(TEXT("CharacterMovement exposes core MaxWalkSpeed"), bHasWalkSpeed);
	TestFalse(TEXT("CharacterMovement hides MaxSwimSpeed by default"), bHasSwimSpeed);

	// 3. 校验玩家/敌人 GAS 战斗数值反射适配器、有序排序、读写、还原与一键快捷测试动作
	AAICharacter_1* TestEnemy = NewObject<AAICharacter_1>(GetTransientPackage());
	UAbilitySystemComponent* EnemyASC = nullptr;
	UObject* EnemyAttrObj = FRuntimePropertyTunerModel::FindAttributeSetForActor(TestEnemy, EnemyASC);
	UEscapeAttributeSet* EnemyAttr = Cast<UEscapeAttributeSet>(EnemyAttrObj);
	TestNotNull(TEXT("Enemy UEscapeAttributeSet discovered"), EnemyAttr);
	if (!EnemyAttr)
	{
		return false;
	}
	EnemyAttr->InitMaxHealth(400.f);
	EnemyAttr->InitHealth(400.f);
	EnemyAttr->InitMaxPosture(120.f);
	EnemyAttr->InitPosture(120.f);
	EnemyAttr->InitAttackPower(35.f);

	const FRuntimeTunerTargetEntry AttrTarget = Model.MakeSingleObjectTarget(EnemyAttr, TEXT("角色与战斗数值"), TEXT("GAS"));
	const TArray<FRuntimeTunerPropertyEntry> AttrProps = Model.CollectProperties(AttrTarget, false);
	TestTrue(TEXT("At least 10 GAS combat stats discovered"), AttrProps.Num() >= 10);

	int32 HealthIdx = INDEX_NONE;
	int32 AttackIdx = INDEX_NONE;
	int32 CritDmgIdx = INDEX_NONE;
	for (int32 i = 0; i < AttrProps.Num(); ++i)
	{
		if (AttrProps[i].PropertyPath == TEXT("Health")) HealthIdx = i;
		if (AttrProps[i].PropertyPath == TEXT("AttackPower")) AttackIdx = i;
		if (AttrProps[i].PropertyPath == TEXT("CriticalDamage")) CritDmgIdx = i;
	}
	TestTrue(TEXT("GAS stats ordered Health < AttackPower < CriticalDamage"),
		HealthIdx != INDEX_NONE && AttackIdx != INDEX_NONE && CritDmgIdx != INDEX_NONE &&
		HealthIdx < AttackIdx && AttackIdx < CritDmgIdx);

	if (AttackIdx != INDEX_NONE)
	{
		const FRuntimeTunerPropertyEntry& AttackEntry = AttrProps[AttackIdx];
		TestTrue(TEXT("AttackPower flagged as bIsGASAttribute"), AttackEntry.bIsGASAttribute);
		TestEqual(TEXT("AttackPower classified as CombatStats"), AttackEntry.Tier, ERuntimeTunerPropertyTier::CombatStats);

		double ReadAttack = 0.0;
		TestTrue(TEXT("TryReadFloat reads AttackPower=35"), Model.TryReadFloat(AttackEntry, ReadAttack));
		TestEqual(TEXT("Read AttackPower matches 35"), ReadAttack, 35.0);

		TestTrue(TEXT("TryWriteFloat updates AttackPower=99"), Model.TryWriteFloat(AttackEntry, 99.0));
		TestEqual(TEXT("EnemyAttr AttackPower updated to 99"), EnemyAttr->GetAttackPower(), 99.f);
		TestTrue(TEXT("AttackPower marked modified"), Model.IsModified(AttackEntry.UniqueKey));

		TestTrue(TEXT("ResetProperty restores AttackPower"), Model.ResetProperty(AttackEntry));
		TestEqual(TEXT("EnemyAttr AttackPower restored to 35"), EnemyAttr->GetAttackPower(), 35.f);
	}

	// 4. 校验战斗快捷测试按钮逻辑（一键破架势 / 半血转阶段 / 1HP 残血 / 回满血耐）
	FString ActionMsg;
	TestTrue(TEXT("BreakPosture succeeds"), Model.ExecuteCombatQuickAction(TestEnemy, ERuntimeTunerCombatQuickAction::BreakPosture, ActionMsg));
	TestEqual(TEXT("Enemy posture zeroed"), EnemyAttr->GetPosture(), 0.f);

	TestTrue(TEXT("SetHalfHealth succeeds"), Model.ExecuteCombatQuickAction(TestEnemy, ERuntimeTunerCombatQuickAction::SetHalfHealth, ActionMsg));
	TestEqual(TEXT("Enemy health halved to 200"), EnemyAttr->GetHealth(), 200.f);

	TestTrue(TEXT("SetOneHealth succeeds"), Model.ExecuteCombatQuickAction(TestEnemy, ERuntimeTunerCombatQuickAction::SetOneHealth, ActionMsg));
	TestEqual(TEXT("Enemy health set to 1"), EnemyAttr->GetHealth(), 1.f);

	TestTrue(TEXT("RestoreAllVitals succeeds"), Model.ExecuteCombatQuickAction(TestEnemy, ERuntimeTunerCombatQuickAction::RestoreAllVitals, ActionMsg));
	TestEqual(TEXT("Enemy health restored to 400"), EnemyAttr->GetHealth(), 400.f);
	TestEqual(TEXT("Enemy posture restored to 120"), EnemyAttr->GetPosture(), 120.f);

	return true;
}

#endif

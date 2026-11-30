// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "EscapeQuestTypes.generated.h"

// 任务生命周期状态枚举，供运行时状态机、条件求值与任务 UI 共用。
UENUM(BlueprintType)
enum class EQuestState : uint8
{
	NotStarted UMETA(DisplayName="未开始"),
	Active UMETA(DisplayName="进行中"),
	ReadyToTurnIn UMETA(DisplayName="可交付"),
	Completed UMETA(DisplayName="已完成"),
	RewardClaimed UMETA(DisplayName="奖励已领取"),
	Failed UMETA(DisplayName="已失败")
};

// 任务目标类型枚举，描述目标进度的业务来源。
UENUM(BlueprintType)
enum class EObjectiveType : uint8
{
	TalkToNPC UMETA(DisplayName="与非玩家角色对话"),
	CollectItem UMETA(DisplayName="收集物品"),
	UseItem UMETA(DisplayName="使用物品"),
	SolvePuzzle UMETA(DisplayName="解开谜题"),
	KillEnemy UMETA(DisplayName="击杀敌人"),
	ReachLocation UMETA(DisplayName="到达地点"),
	TriggerWorldEvent UMETA(DisplayName="触发世界事件")
};

// 任务奖励类型枚举，决定奖励发放时如何解释目标标识与数值。
UENUM(BlueprintType)
enum class ERewardType : uint8
{
	Message UMETA(DisplayName="提示消息"),
	Item UMETA(DisplayName="物品奖励"),
	Attribute UMETA(DisplayName="属性变化"),
	WorldEvent UMETA(DisplayName="世界事件"),
	Unlock UMETA(DisplayName="解锁内容")
};

// 通用条件类型枚举，同时服务于任务前置/目标附加条件与对话节点/选项条件。
UENUM(BlueprintType)
enum class EDialogueConditionType : uint8
{
	QuestStateIs UMETA(DisplayName="任务状态满足"),
	ObjectiveCompleted UMETA(DisplayName="任务目标已完成"),
	HasItem UMETA(DisplayName="持有指定物品"),
	GlobalFlagIs UMETA(DisplayName="全局旗标满足"),
	DialogueNodeSeen UMETA(DisplayName="已看过指定对白节点"),
	PuzzleSolved UMETA(DisplayName="谜题已解开"),
	BossStateIs UMETA(DisplayName="首领状态满足")
};

// 条件比较运算模式；新增 Greater / Less 置于枚举末尾以保持既有资产序列化索引兼容。
UENUM(BlueprintType)
enum class EConditionCompareMode : uint8
{
	Equal UMETA(DisplayName="等于"),
	NotEqual UMETA(DisplayName="不等于"),
	GreaterOrEqual UMETA(DisplayName="大于或等于"),
	LessOrEqual UMETA(DisplayName="小于或等于"),
	Contains UMETA(DisplayName="包含"),
	Exists UMETA(DisplayName="存在"),
	Greater UMETA(DisplayName="大于"),
	Less UMETA(DisplayName="小于")
};

// 一条“是否满足”的通用判断规则。
// 可挂在对话节点、对话选项、任务前置条件及任务目标附加条件上。
// 因 FQuestObjectiveDefinition 按值持有 TArray<FDialogueCondition>，故置于任务基础头以消除循环包含。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueCondition
{
	GENERATED_BODY()

	// 要检查哪一类数据。选了 HasItem 就看 ItemID，选了 QuestStateIs 就看 QuestID 和 ExpectedQuestState。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "条件类型"))
	EDialogueConditionType ConditionType = EDialogueConditionType::QuestStateIs;

	// 怎么比较。常用 Equal / NotEqual；检查数量时可用 Greater / GreaterOrEqual / Less / LessOrEqual；集合类可用 Contains / Exists。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "比较方式"))
	EConditionCompareMode ComparisonMode = EConditionCompareMode::Equal;

	// 要检查的任务。例：Quest.Main.FindKey。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "任务标识"))
	FGameplayTag QuestID;

	// 要检查的任务目标。例：Objective.FindKey.CollectKey。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "任务目标标识"))
	FGameplayTag ObjectiveID;

	// 要检查的物品。例：Item.Key.Basement。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "物品标识"))
	FGameplayTag ItemID;

	// 要检查的全局开关。例：Flag.Door.BasementOpened。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "全局旗标标识"))
	FGameplayTag FlagID;

	// 要检查的战斗、Boss 或遭遇事件。例：Encounter.Boss.Butcher。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "遭遇事件标识"))
	FGameplayTag EncounterID;

	// 当 ConditionType 是 QuestStateIs 时，任务需要处于这个状态才算满足。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "预期任务状态"))
	EQuestState ExpectedQuestState = EQuestState::NotStarted;

	// 当检查开关类条件时填这里。例：Flag.Door.Opened 必须是 true 才显示某个选项。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "预期布尔值"))
	bool ExpectedBoolValue = false;

	// 当检查数字类条件时填这里。例：警戒等级 >= 2、谜题阶段 == 3。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "预期整数值"))
	int32 ExpectedIntValue = 0;

	// 当某个状态本身也是 GameplayTag 时，用这个值做比较。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "预期标签值"))
	FGameplayTag ExpectedTagValue;

	// 需要达到的数量。例：至少收集 3 个碎片时填 3。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "所需数量"))
	int32 RequiredCount = 0;

	// true：把判断结果反过来。例：“没有钥匙”可以写成 HasItem + bInvert=true。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "反转判断结果"))
	bool bInvert = false;

	// 条件不满足时显示给玩家或写入日志的解释。例：“你还没有地下室钥匙”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|条件", meta = (DisplayName = "条件不满足时的提示"))
	FText FailureHint;
};

// 任务里的一个目标静态配置。
// 描述“玩家要做什么、做几次、做到哪个对象身上”。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FQuestObjectiveDefinition
{
	GENERATED_BODY()

	// 这个目标自己的名字。例：Objective.FindKey.TalkToOldMan；同一任务内不要重复。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "目标标识"))
	FGameplayTag ObjectiveID;

	// 目标类型。决定进度从哪里来：对话、收集、使用、解谜、击杀、到达地点等。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "目标类型"))
	EObjectiveType ObjectiveType = EObjectiveType::TalkToNPC;

	// 目标对象 ID。例：要杀的敌人类型、要收集的物品、要对话的 NPC。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "目标对象标识"))
	FGameplayTag TargetID;

	// 需要完成几次。例：击杀 3 个敌人填 3；和某个 NPC 对话一次填 1。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "所需完成次数"))
	int32 RequiredCount = 1;

	// 任务列表里显示的目标文字。例：“找到地下室钥匙”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "目标说明"))
	FText Description;

	// 玩家卡住时显示的提示。例：“钥匙可能在厨房附近”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "完成提示"))
	FText HintText;

	// 额外完成条件。例：收集钥匙后，还要求某个谜题已经解开。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "额外完成条件"))
	TArray<FDialogueCondition> Conditions;

	// true：这个目标不影响主任务完成，但可用于额外奖励或分支。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", meta = (DisplayName = "可选目标"))
	bool bOptional = false;
};

// 供任务 UI 只读消费的单个目标展示快照。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FQuestObjectiveDisplayData
{
	GENERATED_BODY()

	// 目标描述文本。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "目标显示文本"))
	FText ObjectiveDisplayText;

	// 当前已完成计数。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "当前数量"))
	int32 CurrentCount = 0;

	// 完成所需的目标总数。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "所需数量"))
	int32 RequiredCount = 0;

	// true：该目标已达成。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "已完成"))
	bool bCompleted = false;

	// true：该目标为可选目标，不影响主任务完成。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "可选目标"))
	bool bOptional = false;

	// 玩家卡住时显示的提示文案。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "完成提示"))
	FText HintText;
};

// 供 HUD 追踪器与任务日志只读消费的任务展示快照。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FQuestDisplayData
{
	GENERATED_BODY()

	// 任务显示标题。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务标题"))
	FText QuestTitle;

	// 任务详细说明文本。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务显示说明"))
	FText QuestDisplayDescription;

	// 任务当前所处的生命周期状态。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务状态"))
	EQuestState QuestState = EQuestState::NotStarted;

	// 该任务下所有目标的只读显示快照列表。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务目标列表"))
	TArray<FQuestObjectiveDisplayData> Objectives;

	// 任务唯一标识，供 UI 选择与追踪请求回传。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "任务标识"))
	FGameplayTag QuestID;

	// true：该任务是当前 HUD 正在追踪的全局任务。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "当前追踪中"))
	bool bIsTracked = false;

	// 任务奖励的只读展示摘要列表，供任务日志右栏详情呈现。
	UPROPERTY(BlueprintReadOnly, Category="Quest", meta = (DisplayName = "奖励摘要列表"))
	TArray<FText> RewardSummaries;
};

// 任务完成后能给玩家的奖励静态配置。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FQuestRewardDefinition
{
	GENERATED_BODY()

	// 奖励类型。决定 TargetID、Count、AttributeDelta 等字段怎么解释。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", meta = (DisplayName = "奖励类型"))
	ERewardType RewardType = ERewardType::Message;

	// 奖励作用到谁身上。给物品时填 Item.*；改属性时填 Attribute.*；触发事件时填 WorldEvent.*。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", meta = (DisplayName = "奖励目标标识"))
	FGameplayTag TargetID;

	// 奖励数量。例：给 3 个草药就填 3；不是数量型奖励时可以保持 0。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", meta = (DisplayName = "奖励数量"))
	int32 Count = 0;

	// 属性变化量。例：生命上限 +10，填 10。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", meta = (DisplayName = "属性变化量"))
	float AttributeDelta = 0.0f;

	// 要解锁的内容 ID。例：Unlock.Door.Basement、Unlock.Shop.Blacksmith。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", meta = (DisplayName = "解锁内容标识"))
	FGameplayTag UnlockID;

	// 发奖励时显示给玩家的文字。例：“获得地下室钥匙”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", meta = (DisplayName = "奖励提示文本"))
	FText MessageText;

	// true：任务完成时直接给；false：等交任务、结算界面或脚本手动发。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", meta = (DisplayName = "立即发放奖励"))
	bool bGrantImmediately = true;
};

// 任务文本本地化工具命名空间，为 QuestTrackerWidget 与 QuestListRowWidget 提供单一状态文本真源。
namespace EscapeQuestText
{
	// 将任务状态映射为统一本地化展示文案（NotStarted="未开始"、Active="进行中"、ReadyToTurnIn="可交付"、Completed="已完成"、RewardClaimed="奖励已领取"、Failed="已失败"）。
	ESCAPEGAME_API FText GetQuestStateDisplayText(EQuestState QuestState);
}

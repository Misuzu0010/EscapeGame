// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Dialogue/EscapeQuestTypes.h"
#include "Dialogue/EscapeDialogueRuntimeTypes.h"
#include "EscapeDialogueTypes.generated.h"

class UQuestDefinition;

// 对话节点用途分类。
UENUM(BlueprintType)
enum class EDialogueNodeType : uint8
{
	Line UMETA(DisplayName="普通对白节点"),
	Choice UMETA(DisplayName="玩家选项节点"),
	Reward UMETA(DisplayName="奖励发放节点"),
	Exit UMETA(DisplayName="结束对话节点"),
	Branch UMETA(DisplayName="条件分支节点"),
	BossIntro UMETA(DisplayName="首领开场对白节点")
};

// 对话触发模式分类，决定交互、重叠及战前强制拦截策略。
UENUM(BlueprintType)
enum class EDialogueTriggerMode : uint8
{
	ManualInteract UMETA(DisplayName="手动交互触发"),
	AutoOnOverlap UMETA(DisplayName="进入范围自动触发"),
	ForcedBeforeCombat UMETA(DisplayName="战斗前强制触发"),
	BossIntro UMETA(DisplayName="首领开场触发"),
	ScriptedOnly UMETA(DisplayName="仅脚本触发")
};

// 对话效果动作类型枚举。
UENUM(BlueprintType)
enum class EDialogueEffectType : uint8
{
	StartQuest UMETA(DisplayName="开始任务"),
	SetQuestState UMETA(DisplayName="设置任务状态"),
	AddObjectiveProgress UMETA(DisplayName="增加目标进度"),
	SetGlobalFlag UMETA(DisplayName="设置全局旗标"),
	GiveItem UMETA(DisplayName="给予物品"),
	RemoveItem UMETA(DisplayName="移除物品"),
	GrantReward UMETA(DisplayName="发放奖励"),
	StartBossEncounter UMETA(DisplayName="启动 首领遭遇战"),
	BroadcastWorldEvent UMETA(DisplayName="广播世界事件"),
	CloseDialogue UMETA(DisplayName="关闭对话"),
	SaveGame UMETA(DisplayName="保存游戏")
};

// 一条“要做什么”的对话效果规则。
// 可挂在进入节点时，或玩家点击选项后，例如开始任务、修改任务状态、给物品、设置旗标。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueEffect
{
	GENERATED_BODY()

	// 要执行的动作类型。选了 GiveItem 就主要看 ItemID 和 Count；选了 SetGlobalFlag 就看 FlagID 和 BoolValue。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "效果类型"))
	EDialogueEffectType EffectType = EDialogueEffectType::CloseDialogue;

	// 要开始、修改或完成的任务。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "任务标识"))
	FGameplayTag QuestID;

	// 当 EffectType 为 SetQuestState 时要切换到的目标任务状态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "目标任务状态"))
	EQuestState TargetQuestState = EQuestState::NotStarted;

	// 要推进的任务目标。例：给 Objective.FindKey.CollectKey 增加进度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "任务目标标识"))
	FGameplayTag ObjectiveID;

	// 要给予或移除的物品。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "物品标识"))
	FGameplayTag ItemID;

	// 要设置的全局开关。例：Flag.NPC.OldManTalked。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "全局旗标标识"))
	FGameplayTag FlagID;

	// 要启动或通知的战斗/Boss/遭遇事件。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "遭遇事件标识"))
	FGameplayTag EncounterID;

	// 数量。给物品时表示数量；推进目标时表示增加多少进度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "数量或进度"))
	int32 Count = 0;

	// true/false 参数。设置全局旗标时通常写入这里。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "布尔参数"))
	bool BoolValue = false;

	// 文本参数。可用作提示文案、任务变化原因或调试说明。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "文本参数"))
	FText TextValue;

	// 小数参数。用于属性增减、持续时间、倍率等需要 float 的效果。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "数值参数"))
	float FloatValue = 0.0f;

	// 延迟多少秒后执行。0 表示立刻执行。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "延迟时间（秒）"))
	float DelaySeconds = 0.0f;

	// true：执行完这个效果马上写存档。适合不可反悔的选择、发奖励、Boss 战前对白已播放等关键状态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "执行后立即保存"))
	bool bCommitSaveImmediately = false;

	// 任务静态定义软引用，用于 StartQuest 等效果按需加载并注册任务元数据。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|效果", meta = (DisplayName = "任务定义资产"))
	TSoftObjectPtr<UQuestDefinition> QuestDefinition;
};

// 玩家能点的一条对话选项。
// 它可以有显示条件、点击后效果，以及跳到哪个下一个节点。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueOption
{
	GENERATED_BODY()

	// 选项 ID。用于记录玩家是否点过这个选项，建议在同一段对话内唯一。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "选项标识"))
	FGameplayTag OptionID;

	// 显示在 UI 上的选项文字。例：“我接受这个任务”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "选项文本"))
	FText OptionText;

	// 选项出现或可点击前必须满足的条件。例：有钥匙才出现“交出钥匙”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "显示条件"))
	TArray<FDialogueCondition> Conditions;

	// 点击选项后执行的动作。例：开始任务、设置旗标、给奖励。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "选择后执行的效果"))
	TArray<FDialogueEffect> Effects;

	// 点击后进入的下一个节点。为空时通常表示不跳转，由效果或关闭逻辑决定。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "下一个节点标识"))
	FGameplayTag NextNodeID;

	// true：点完这个选项后关闭对话窗口。适合“再见”“离开”等选项。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "选择后关闭对话"))
	bool bCloseDialogueAfterSelected = false;

	// true：条件不满足就完全不显示；false：可显示为灰色或显示失败提示。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "条件不满足时隐藏"))
	bool bHideWhenUnavailable = false;

	// UI 排序。数值小的排在前面；相同值时按数组顺序处理。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|选项", meta = (DisplayName = "排序顺序"))
	int32 SortOrder = 0;
};

// 供对话 UI 展示的选项快照：支持将 bHideWhenUnavailable=false 的未达标选项以禁用态连同原因一起显示。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueOptionDisplayData
{
	GENERATED_BODY()

	// 原始选项配置副本。
	UPROPERTY(BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "选项配置"))
	FDialogueOption Option;

	// true：全部条件已满足，可点击执行；false：条件未满足，以禁用态展示。
	UPROPERTY(BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "是否可选"))
	bool bIsAvailable = true;

	// 条件未满足时的首条失败提示文案（来自 FDialogueCondition::FailureHint）。
	UPROPERTY(BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "不可选提示"))
	FText UnavailableHint;
};

// 对话树里的一个节点。
// 可以是一句台词、一个选项页、一个分支点、一个奖励点，或结束点。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueNode
{
	GENERATED_BODY()

	// 节点 ID。其他节点或选项会通过这个 ID 跳转到这里。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "节点标识"))
	FGameplayTag NodeID;

	// 谁在说这句话。填对应参与者的 ParticipantID；旁白也可以约定一个 Narrator.* 标签。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "说话者标识"))
	FGameplayTag SpeakerID;

	// 同节点内的多句连续对白（非空时优先于 SpeakerText，由左键/确认键逐句推进；播至末句才展示选项，再继续则沿 NextNodeID 跳转或结束）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "多句对白列表"))
	TArray<FText> Lines;

	// 当前节点单句正文台词（兼容旧资产与简单单句节点；当 Lines 非空时优先读取 Lines）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "对白正文（单句兜底）"))
	FText SpeakerText;

	// 返回本节点有效句数（优先使用 Lines；未填 Lines 时若 SpeakerText 非空则为 1 句，否则 0 句）。
	int32 GetLineCount() const
	{
		return !Lines.IsEmpty() ? Lines.Num() : (SpeakerText.IsEmpty() ? 0 : 1);
	}

	// 无状态按句下标解析当前应渲染的句子文本（严格只读，不修改静态资产）。
	FText GetLineText(const int32 LineIndex) const
	{
		if (!Lines.IsEmpty())
		{
			return Lines.IsValidIndex(LineIndex) ? Lines[LineIndex] : FText::GetEmpty();
		}
		return LineIndex == 0 ? SpeakerText : FText::GetEmpty();
	}

	// 判断给定句下标之后是否还有未播完的后续句子。
	bool HasNextLine(const int32 LineIndex) const
	{
		return LineIndex >= 0 && (LineIndex + 1) < GetLineCount();
	}

	// 节点用途。普通对白用 Line；只有选项可选时用 Choice；结束对话用 Exit。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "节点类型"))
	EDialogueNodeType NodeType = EDialogueNodeType::Line;

	// 线性台词节点（无可用选项且非 Exit）点击或按继续键后自动跳转的下一节点 ID；为空时直接结束对话。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "下一节点标识"))
	FGameplayTag NextNodeID;

	// 进入这个节点前要满足的条件。条件不满足时，Subsystem 应跳过、走备用分支或结束。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "进入条件"))
	TArray<FDialogueCondition> Conditions;

	// 这个节点上显示的玩家选项。普通台词节点可以为空。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "玩家选项"))
	TArray<FDialogueOption> Options;

	// 一进入这个节点就执行的效果。例：标记“已听过警告”、播放后开启 Boss 战。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "进入节点时执行的效果"))
	TArray<FDialogueEffect> OnEnterEffects;

	// 这个节点自己的中断规则。用于让关键台词不可被菜单/战斗打断。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "节点中断规则"))
	FInterruptPolicy InterruptPolicy;

	// true：玩家可以跳过这句台词；false：必须完整播放或等待脚本推进。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|节点", meta = (DisplayName = "允许跳过对白"))
	bool bAllowSkip = true;
};

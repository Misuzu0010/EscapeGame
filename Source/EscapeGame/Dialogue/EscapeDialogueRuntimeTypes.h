// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Dialogue/EscapeQuestTypes.h"
#include "EscapeDialogueRuntimeTypes.generated.h"

// 对话与任务子系统专属日志分类，替代散落的 LogTemp。
DECLARE_LOG_CATEGORY_EXTERN(LogEscapeDialogue, Log, All);

// 对话结束或被中断的原因枚举；新增 ForcedBySystem 置于末尾保持既有资产枚举值兼容。
UENUM(BlueprintType)
enum class EInterruptReason : uint8
{
	LeaveRange UMETA(DisplayName="离开对话范围"),
	OpenMenu UMETA(DisplayName="打开菜单"),
	Death UMETA(DisplayName="角色死亡"),
	MapChange UMETA(DisplayName="切换地图"),
	CombatStart UMETA(DisplayName="进入战斗"),
	HigherPriorityCutscene UMETA(DisplayName="更高优先级演出"),
	NormalEnd UMETA(DisplayName="正常结束对话"),
	ForcedBySystem UMETA(DisplayName="系统强制中断")
};

// 一段对话遇到外部事件时的中断与恢复策略。
// 所有 bool 成员均显式初始化，避免 UHT/CDO 校验报错及未定义行为。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FInterruptPolicy
{
	GENERATED_BODY()

	// true：玩家走出可交互范围后结束或暂停对话；false：即使走远也继续播放。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|中断规则", meta = (DisplayName = "离开范围时中断"))
	bool bAllowLeaveRangeInterrupt = true;

	// true：打开背包、暂停菜单等界面时中断对话；false：菜单打开后对话状态仍保留。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|中断规则", meta = (DisplayName = "打开菜单时中断"))
	bool bAllowMenuInterrupt = true;

	// true：玩家、NPC 或关键敌人死亡时中断对话；false：死亡事件不主动打断对话。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|中断规则", meta = (DisplayName = "角色死亡时中断"))
	bool bAllowDeathInterrupt = true;

	// true：切换地图、传送或卸载关卡时中断对话；通常建议保持 true。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|中断规则", meta = (DisplayName = "切换地图时中断"))
	bool bAllowMapChangeInterrupt = true;

	// true：进入战斗时中断普通对话；战斗前强制对白通常会在结束后再进入战斗。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|中断规则", meta = (DisplayName = "进入战斗时中断"))
	bool bAllowCombatInterrupt = true;

	// true：中断后下次可以从 CurrentNodeID 附近继续；false：下次重新从起点或默认节点开始。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|中断规则", meta = (DisplayName = "中断后允许继续"))
	bool bCanResume = false;

	// true：中断时记录当前节点；false：中断时不保留当前位置。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="对话|中断规则", meta = (DisplayName = "保留当前节点进度"))
	bool bPreserveNodeProgress = false;

	// 逐字段比较两条中断策略是否一致，供节点策略覆盖判定使用。
	bool operator==(const FInterruptPolicy& Other) const
	{
		return bAllowLeaveRangeInterrupt == Other.bAllowLeaveRangeInterrupt
			&& bAllowMenuInterrupt == Other.bAllowMenuInterrupt
			&& bAllowDeathInterrupt == Other.bAllowDeathInterrupt
			&& bAllowMapChangeInterrupt == Other.bAllowMapChangeInterrupt
			&& bAllowCombatInterrupt == Other.bAllowCombatInterrupt
			&& bCanResume == Other.bCanResume
			&& bPreserveNodeProgress == Other.bPreserveNodeProgress;
	}

	// 逐字段不等比较辅助运算符。
	bool operator!=(const FInterruptPolicy& Other) const
	{
		return !(*this == Other);
	}
};

// 当前正在进行的一次对话临时会话快照。
// 只存在于运行时，不进入 SaveGame 持久化。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FConversationSession
{
	GENERATED_BODY()

	// 本次对话的临时 ID。每次开始对话都可以生成一个新的，方便调试和区分多次会话。
	UPROPERTY(Transient)
	FGuid SessionId;

	// 当前交谈对象的 ID。普通 NPC、Boss、机关都可以作为对话对象。
	UPROPERTY(Transient)
	FGameplayTag NPC_ID;

	// 当前正在播放哪段对话。读它可以知道 UI 现在属于哪个 UDialogueDefinition。
	UPROPERTY(Transient)
	FGameplayTag DialogueID;

	// 当前显示到哪个节点。UI 刷新、跳转、恢复都看它。
	UPROPERTY(Transient)
	FGameplayTag CurrentNodeID;

	// 当前节点内播放到第几句（0 起算，仅存于瞬态会话，切节点/重开自动归零，不污染静态 UDialogueDefinition 资产）。
	UPROPERTY(Transient)
	int32 CurrentLineIndex = 0;

	// 玩家刚刚点过的选项 ID。可用于调试，也可用于后续分支判断。
	UPROPERTY(Transient)
	FGameplayTag LastSelectedOptionID;

	// true：现在有一段对话正在打开；false：没有正在进行的对话。
	UPROPERTY(Transient)
	bool bIsActive = false;

	// true：对话期间锁住玩家移动/输入；false：玩家可以边走边听。
	UPROPERTY(Transient)
	bool bLockPlayer = false;

	// true：当前这段对话允许玩家跳过文本或演出。
	UPROPERTY(Transient)
	bool bCanSkip = false;

	// 本次对话当前生效的中断规则，通常来自节点覆盖或对话/参与者默认配置。
	UPROPERTY(Transient)
	FInterruptPolicy InterruptPolicy;

	// 对话开始的世界时间，主要用于调试、统计时长或处理超时。
	UPROPERTY(Transient)
	float StartTimeSeconds = 0.0f;

	// 如果对话被中断或结束，这里记录原因，方便恢复、日志和 UI 提示。
	UPROPERTY(Transient)
	EInterruptReason InterruptReason = EInterruptReason::LeaveRange;
};

// 单次对话会话中的历史发言记录条目，供对话界面历史按钮回看。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueTranscriptEntry
{
	GENERATED_BODY()

	// 发言人显示名称（已解析为可读名字，如 NPC DisplayName 或“我”）。
	UPROPERTY(BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "说话者名称"))
	FText SpeakerName;

	// 发言正文或玩家所选选项文本。
	UPROPERTY(BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "对白内容"))
	FText ContentText;

	// true：该条记录为玩家点击的对话选项；false：为节点对白。
	UPROPERTY(BlueprintReadOnly, Category="Dialogue", meta = (DisplayName = "是否玩家选项"))
	bool bIsPlayerChoice = false;
};

// 某段对话的长期运行时进度。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueRuntimeState
{
	GENERATED_BODY()

	// 对话资产 ID，用来把这份进度对应回具体的 UDialogueDefinition。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "对话标识"))
	FGameplayTag DialogueID;

	// 最近到达的节点。需要恢复对话时可以从这里继续。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "当前节点标识"))
	FGameplayTag CurrentNodeID;

	// true：玩家至少进入过这段对话一次。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已看过对话"))
	bool bHasSeenDialogue = false;

	// 玩家已经看过的节点集合。可用于隐藏重复说明或解锁“你之前说过...”分支。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已看节点标识集合"))
	TSet<FGameplayTag> SeenNodeIDs;

	// 玩家已经点过的选项集合。例：点过“撒谎”后，之后 NPC 可以追问这次选择。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已选选项标识集合"))
	TSet<FGameplayTag> VisitedOptionIDs;

	// 只属于这段对话内部的小标记。全局影响更大的状态应放到 FGlobalFlagState。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "对话分支旗标"))
	TSet<FGameplayTag> BranchFlags;

	// 最近一次与这段对话关联的说话对象。多 NPC 共用同一段对话时有用。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "上次对话对象标识"))
	FGameplayTag LastTalkPartnerID;
};

// 某个任务目标的当前运行时进度。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FObjectiveRuntimeState
{
	GENERATED_BODY()

	// 对应任务定义里的 ObjectiveID，用它把运行时进度和静态目标配置对上。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务目标标识"))
	FGameplayTag ObjectiveID;

	// 当前完成了多少。击杀、收集、触发次数都会累加到这里。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "当前数量"))
	int32 CurrentCount = 0;

	// 完成目标需要多少。通常来自任务目标定义里的 RequiredCount。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "目标数量"))
	int32 TargetCount = 0;

	// true：该目标已经完成。通常 CurrentCount >= TargetCount 后设为 true。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已完成"))
	bool bCompleted = false;

	// 已经给这个目标加过进度的来源。可防止同一个物品、同一个机关重复刷进度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已计入进度的来源标识"))
	TSet<FGameplayTag> SourceIDs;

	// 单局运行期内已计入进度的唯一事件实例 GUID（区分同实体重复回调与多个不同实体累计击杀，不写入存档）。
	UPROPERTY(Transient)
	TSet<FGuid> ProcessedEventInstanceIds;

	// 最近一次进度变化的世界时间，主要用于调试和日志。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "上次进度变化时间（秒）"))
	float LastProgressTimeSeconds = 0.0f;
};

// 某个任务的当前运行时进度快照。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FQuestRuntimeState
{
	GENERATED_BODY()

	// 对应任务资产里的 QuestID，用它把这份进度归到哪一个任务。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务标识"))
	FGameplayTag QuestID;

	// 当前任务处于未开始、进行中、可交付、已完成等哪个阶段。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务状态"))
	EQuestState QuestState = EQuestState::NotStarted;

	// 这个任务下每个目标的进度表。Key 是 ObjectiveID，Value 是该目标当前做到多少。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务目标状态表"))
	TMap<FGameplayTag, FObjectiveRuntimeState> ObjectiveStates;

	// true：奖励已经发过，避免读档或重复交任务时再次发奖励。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已领取奖励"))
	bool bRewardClaimed = false;

	// 单局运行期内已完成发放的 Rewards 下标集合，供失败重试时跳过已发放项（不写入存档）。
	UPROPERTY(Transient)
	TSet<int32> GrantedRewardIndices;

	// 单局运行期内部分入包且溢出落地失败的物品奖励余量表（Key=Rewards 下标，Value=待补发数量），重试仅补发余量（不写入存档）。
	UPROPERTY(Transient)
	TMap<int32, int32> PartialRewardItemRemainingCounts;

	// 当时从哪个 NPC 接到任务。可用于日志、回访或任务 UI 显示。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务发放者标识"))
	FGameplayTag QuestGiverNPC_ID;

	// 任务应该交给哪个 NPC。为空时可由任务定义或脚本决定。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务交付对象标识"))
	FGameplayTag TurnInNPC_ID;

	// 任务开始的世界时间。主要用于统计、调试或限时任务扩展。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务开始时间（秒）"))
	float StartedTimeSeconds = 0.0f;

	// 最近一次改变任务状态/进度的原因。例：“选择了接受任务选项”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "上次更新原因"))
	FText LastUpdateReason;
};

// 跨对话与任务共享的全局世界旗标状态。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FGlobalFlagState
{
	GENERATED_BODY()

	// 旗标 ID。例：Flag.Door.BasementOpened。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "旗标标识"))
	FGameplayTag FlagID;

	// 最常用的开关值。例：门是否打开、是否见过某个 NPC。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "开关值"))
	bool bValue = false;

	// 数值状态。例：机关阶段、警戒等级、谜题进度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "数值状态"))
	int32 NumericValue = 0;

	// 文本状态。少用，适合记录玩家输入、调查结果名称等。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "文本状态"))
	FText TextValue;

	// 最近一次改动这个旗标的世界时间，主要用于调试和存档排查。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "上次变化时间（秒）"))
	float LastChangedTimeSeconds = 0.0f;
};

// 运行时待发放奖励载荷，用于延迟奖励或对白结束后结算队列。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FRewardEffect
{
	GENERATED_BODY()

	// 这份奖励要走哪条发放逻辑。Item 看 TargetID/Amount，Attribute 看 TargetID/AttributeDelta，Unlock 看 UnlockID。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "奖励类型"))
	ERewardType RewardType = ERewardType::Message;

	// 奖励作用对象。例：Item.Key.Basement、Attribute.MaxHealth、WorldEvent.OpenGate。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "奖励目标标识"))
	FGameplayTag TargetID;

	// 奖励数量。给物品时表示给几个；触发世界事件或消息奖励时通常保持 0。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "奖励数量"))
	int32 Amount = 0;

	// 属性变化量。例：生命上限 +10、理智值 -5。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "属性变化量"))
	float AttributeDelta = 0.0f;

	// 奖励发放后给玩家看的提示。例：“获得地下室钥匙 x1”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "提示文本"))
	FText MessageText;

	// 要解锁的内容。例：Unlock.Area.Basement、Unlock.Dialogue.OldMan.Secret。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "解锁内容标识"))
	FGameplayTag UnlockID;

	// true：进入奖励队列后自动发放；false：等待 UI、剧情或脚本确认后再发。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "自动发放奖励"))
	bool bAutoApply = true;

	// 延迟多少秒发放。适合等对白播完、动画结束后再给奖励。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "奖励发放延迟（秒）"))
	float DelaySeconds = 0.0f;
};

// 对话存档记录：与 FDialogueRuntimeState 构成无损序列化往返。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FDialogueSaveRecord
{
	GENERATED_BODY()

	// 这条记录属于哪一段对话。读档时用它找到对应的对话进度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "对话标识"))
	FGameplayTag DialogueID;

	// 保存时停在哪个节点。读档恢复时可以用它定位。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "当前节点标识"))
	FGameplayTag CurrentNodeID;

	// 已经看过的节点列表。读档后转回 SeenNodeIDs，避免重复播放“一次性说明”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已看节点标识集合"))
	TArray<FGameplayTag> SeenNodeIDs;

	// 已经点过的选项列表。读档后可继续隐藏一次性选项，或开启“你刚才选择了...”分支。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已选选项标识集合"))
	TArray<FGameplayTag> VisitedOptionIDs;

	// true：这段对话至少被打开过一次。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已看过对话"))
	bool bHasSeenDialogue = false;

	// 对话局部分支旗标快照，保证 FDialogueRuntimeState::BranchFlags 无损往返。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "对话分支旗标"))
	TMap<FGameplayTag, bool> BranchFlags;

	// 最近一次关联的对话参与者标识，保证 FDialogueRuntimeState::LastTalkPartnerID 无损往返。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "上次对话对象标识"))
	FGameplayTag LastTalkPartnerID;
};

// 单个任务目标的存档记录。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FObjectiveSaveRecord
{
	GENERATED_BODY()

	// 这条记录属于哪个目标。读档时用它匹配任务定义里的 ObjectiveID。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务目标标识"))
	FGameplayTag ObjectiveID;

	// 存档时已经完成的数量。例：杀了 2/3 个敌人，这里就是 2。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "当前数量"))
	int32 CurrentCount = 0;

	// 完成该目标需要的数量。保存它可以避免任务定义变动后旧存档完全丢失上下文。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "目标数量"))
	int32 TargetCount = 0;

	// true：目标已经完成。读档后不应再因为同一事件重复完成一次。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已完成"))
	bool bCompleted = false;

	// 已经计入过进度的来源列表。例：宝箱 A 已经算过一次，读档后再打开不应重复加进度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已计入进度的来源标识"))
	TArray<FGameplayTag> SourceIDs;
};

// 单个任务的存档记录。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FQuestSaveRecord
{
	GENERATED_BODY()

	// 这条记录属于哪个任务。读档时用它匹配 UQuestDefinition 的 QuestID。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务标识"))
	FGameplayTag QuestID;

	// 存档时任务处于哪个阶段。例：Active 表示进行中，ReadyToTurnIn 表示可以交任务。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务状态"))
	EQuestState QuestState = EQuestState::NotStarted;

	// 任务下每个目标的进度快照。读档后恢复到 ObjectiveStates。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务目标存档记录"))
	TArray<FObjectiveSaveRecord> ObjectiveRecords;

	// true：奖励已经领过，读档后不能重复发。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已领取奖励"))
	bool bRewardClaimed = false;

	// 当时从哪个 NPC 接到任务。任务 UI 或回访逻辑可以用它显示来源。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务发放者标识"))
	FGameplayTag QuestGiverNPC_ID;

	// 当前任务应该交给哪个 NPC。读档后交任务检测会用到它。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "任务交付对象标识"))
	FGameplayTag TurnInNPC_ID;
};

// 单个全局旗标的存档记录。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FGlobalFlagSaveRecord
{
	GENERATED_BODY()

	// 这条记录属于哪个旗标。例：Flag.Door.BasementOpened。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "旗标标识"))
	FGameplayTag FlagID;

	// 旗标的开关值。例：门是否已打开、Boss 是否已出现。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "开关值"))
	bool bValue = false;

	// 旗标的数值状态。例：机关当前阶段、警戒等级、谜题计数。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "数值状态"))
	int32 NumericValue = 0;

	// 旗标的文本状态。仅在确实需要保存文字结果时使用。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "文本状态"))
	FText TextValue;
};

// 世界事件存档记录。
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FWorldEventSaveRecord
{
	GENERATED_BODY()

	// 这条记录属于哪个世界事件。例：WorldEvent.BridgeCollapsed。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "世界事件标识"))
	FGameplayTag EventID;

	// true：这个事件至少触发过一次。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "已触发"))
	bool bTriggered = false;

	// 总共触发过几次。一次性事件通常是 0 或 1。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "触发次数"))
	int32 TriggerCount = 0;

	// 最近一次触发的世界时间，主要用于调试或限时逻辑。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta = (DisplayName = "上次触发时间（秒）"))
	float LastTriggerTimeSeconds = 0.0f;
};

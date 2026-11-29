# 对话与任务系统：当前职责与状态快照

最后核对：2026-11-13。

本文以当前 C++ 源码说明职责、已实现接口和边界。2026-07-01 的原型状态与学习切片已归入[技术迭代过程](../../History/project_technical_evolution.md#dialogue)，不能继续作为今天的实施顺序。
本轮仅核对文档和源码，没有编译、运行 UE 或检查蓝图资产；“已实现”表示存在对应代码，不代表本轮运行通过。

## 1. 数据与职责分开理解

| 层次 | 所有者 / 类型 | 当前职责 |
|---|---|---|
| 内容配置 | `UDialogueDefinition`、`UQuestDefinition` | 对话节点、选项、条件、效果、任务目标和奖励定义；不保存玩家进度 |
| 场景身份与入口 | `UDialogueParticipantComponent`、`ADialogueNPC` | 参与者身份、显示信息、对话资产和触发配置；NPC 转发交互请求 |
| 活动会话 | `FConversationSession`、`ActiveParticipantComponent` | 当前对话、节点、会话标识、锁定与跳过配置；结束后失活并清空活动参与者引用 |
| 长期进度的内存状态 | `DialogueRuntimeMap`、`QuestRuntimeMap`、`GlobalFlagMap` | 已读节点、已选选项、任务与目标进度、全局旗标；跨启动持久化仍需保存流程 |
| 全局追踪 | Subsystem 的 `TrackedGameplayTag` | HUD 正在追踪哪个任务；由 `GetTrackedQuestID()` 查询 |
| UI 本地选择 | Journal 的 `SelectedQuestID`、快照缓存 | 日志面板正在预览哪个任务；单击列表不改变全局追踪 |
| 持久化容器 | `UEscapeDialogueSaveGame` 与 SaveRecord | 存放可序列化记录，不等于保存、读取、恢复流程已经完成 |

`UDialogueQuestSubsystem : UGameInstanceSubsystem` 管理会话、状态、资产缓存和规则执行。Widget 负责显示与转交请求，Controller 负责 UI 生命周期与输入模式。
`LoadedDialogueDefinitions` / `LoadedQuestDefinitions` 是已加载资产缓存，不是玩家进度；当前入口使用同步加载，不能据此称为异步资源管理。

## 2. 当前对话链路

```text
交互 → ADialogueNPC → StartConversation
     → OnConversationStarted → Controller 创建/初始化 UDialogueWidget
     → GetCurrentNode / GetAvailableOptions → 显示文本和动态选项
     → OptionID 点击 → SelectOption → ApplyEffect
     → 跳转并刷新，或 EndConversation → Controller 关闭 UI
```

- `StartConversation` 检查发起者、参与者、可对话状态、已有会话和资产；参与者起始节点优先于资产默认节点。
- 创建新 `SessionId`、写入会话和对话进度，记录起始节点已读，然后广播开始事件。
- `GetCurrentNode` 从当前对话缓存资产中按 `NodeID` 查找；未找到时返回默认节点。
- `GetAvailableOptions` 遍历当前节点，要求一个选项的全部 `Conditions` 均通过。
- `SelectOption` 在当前节点中查找 `OptionID`，记录选择历史，然后按配置顺序执行选项 `Effects`。
- 某个效果关闭对话后，立即结束本次选择处理；否则处理关闭标记或 `NextNodeID`，同步记录节点已读。
- 无有效 `NextNodeID` 且未关闭时保留当前节点；当前没有通用节点类型调度或自动推进器。
- `EndConversation` 写回当前节点、记录中断原因、使会话失活并广播结束事件，随后清空活动参与者。

当前 `SelectOption` 不会重新检查选项条件；调用者应使用 `GetAvailableOptions` 返回的选项。不能把 UI 筛选描述为规则层已经具备二次校验。
节点进入效果、中断策略自动执行、Boss 战前强制对白仍不能从类型和配置字段的存在推导为已接通。

## 3. 条件与效果的真实支持范围

`EvaluateCondition` 当前实现以下三种条件：

| 条件 | 当前语义 |
|---|---|
| `GlobalFlagIs` | 查找 `FlagID`，比较旗标 `bValue` 与 `ExpectedBoolValue` |
| `DialogueNodeSeen` | 在**当前会话的 DialogueID** 对应进度中查询 `ExpectedTagValue` 是否已读，再比较期望布尔值 |
| `QuestStateIs` | 查询已有 `QuestID` 的运行状态，比较 `ExpectedQuestState` |

`ObjectiveCompleted`、`HasItem`、`PuzzleSolved`、`BossStateIs` 尚无执行分支。
缺失状态和不支持类型的基础结果均为 `false`，最后统一应用 `bInvert`；反转后可能得到 `true`，不能笼统写成“不支持条件都不通过”。`EConditionCompareMode` 的存在也不代表全部比较模式已实现。

`ApplyEffect` 已有四个执行分支，不再是日志占位：

| 效果 | 当前行为与限制 |
|---|---|
| `SetGlobalFlag` | 检查有效 `FlagID`，创建或更新旗标布尔值及修改时间 |
| `CloseDialogue` | 有活动会话时调用 `EndConversation(NormalEnd)` |
| `StartQuest` | 检查 `QuestID`；若配置软引用则同步加载并校验资产 ID，缓存定义；尚未开始的任务转为 `Active` |
| `AddObjectiveProgress` | 只处理已有 `Active` 任务、已加载定义与合法目标；正数增量封顶到目标数量，汇总必选目标完成状态 |

`SetQuestState`、`GiveItem`、`RemoveItem`、`GrantReward`、`StartBossEncounter`、`BroadcastWorldEvent`、`SaveGame` 尚无执行分支，只记录不支持日志。
`PendingRewardQueue`、奖励配置和遭遇战字段只是已有结构，不能写为奖励发放或 Boss 闭环完成。

## 4. 任务状态与追踪

- `StartQuest` 仅在原状态为 `NotStarted` 时写入 ID、转为 `Active`、设为全局追踪并广播 `OnQuestRuntimeChanged(QuestID)`。
- 当前允许不提供 `QuestDefinition` 就建立任务状态；但缺少已加载定义时，UI 无法组装完整快照。
- 开始任务不会批量创建全部目标运行状态；快照根据静态目标补出初始显示，进度写入时再创建对应记录。
- `AddObjectiveProgress` 校验有效任务 / 目标 ID、正增量、任务状态、定义和正目标数量；不凭空创建任务。
- 所有非可选目标都已完成后转为 `ReadyToTurnIn`；只有数量或任务状态变化时广播任务变化事件。
- 当前没有由此实现 `Completed` / `RewardClaimed`、交付奖励、重复任务重置、任务前置条件执行或自动存档。

`SetTrackedQuest(QuestID)` 已实现，并已被 Journal 的追踪按钮处理函数调用：

1. 要求有效 ID、已有任务，且状态为 `Active` 或 `ReadyToTurnIn`。
2. 要求能组装显示快照，因此必须有有效的已加载任务定义。
3. 相同任务返回成功但不重复广播；实际切换后广播 `OnTrackedQuestChanged(QuestID)`。

追踪切换不会创建任务，也不会推进任务状态；当前未提供清空追踪的专门接口。
现有入口存在差异：`StartQuest` 直接赋值 `TrackedGameplayTag`，只广播任务变化事件；没有复用 `SetTrackedQuest`，也没有广播追踪变化事件。HUD 同时监听两类事件，这条路径依赖任务变化事件触发重查。

## 5. UI 快照与稳定 ID 契约

`BuildQuestDisplayData` 将静态定义与内存进度合成为 `FQuestDisplayData`：`QuestID`、标题、说明、状态和目标显示数组。
目标快照 `FQuestObjectiveDisplayData` 只含文本、当前数、所需数和完成标记；当前没有目标 ID，不能据此承诺目标级增量更新。
任务状态或定义缺失时构造失败；不存在的目标运行记录按零进度、未完成显示。

- `GetQuestDisplayDataList()` 遍历运行时任务，跳过构造失败项；返回值不是稳定排序列表。
- `GetTrackedQuestDisplayData()` 只查询全局追踪任务；无有效追踪或缺少依赖时失败。
- HUD `UQuestTrackerWidget` 监听 `OnQuestRuntimeChanged` 和 `OnTrackedQuestChanged`，随后重新查询快照。
- Journal 读取列表快照，只展示 `Active` / `ReadyToTurnIn`；按可交付优先、标题、`QuestID` 排序。
- Journal 关闭使用 `Collapsed` 保留实例和缓存；关闭期间变化只标脏，下次打开重建，不在 Tick 中全量刷新。
- 列表重建按“旧本地选择 → 全局追踪 → 第一项”恢复选择；右栏 Tracker 使用手动预览模式，只接受传入快照。
- 右栏按钮先通知 Journal，再由 `HandleTrackQuestRequested` 调用 `SetTrackedQuest(SelectedQuestID)`；实际路径不等待将来实现。

任务事件携带稳定 `QuestID`，选项点击携带 `OptionID`，UI 随后重新查询；避免用 Widget 或运行时状态指针作为跨层协议。
`OnConversationStarted` 携带会话，结束事件携带原因；它们不是任务快照事件。
部分头文件注释仍把 `SetTrackedQuest` 写成未来工作，且 Journal 保留公开请求委托；判断当前行为应以 `.cpp` 实际调用链为准。

## 6. 存档与尚未覆盖的边界

`UEscapeDialogueSaveGame` 已定义 `SaveVersion`、`LastMapName`、任务 / 对话 / 旗标 / 世界事件记录数组和 `SaveTimestamp`。
Subsystem 有 `CurrentSaveGame`、槽名、用户索引与自动保存开关，但当前所核对实现没有完成 Map ↔ SaveRecord 转换、Save/Load API 调用和读档恢复链路。
因此运行时 Map 是“长期进度的内存状态”，不是已经写盘的进度；活动会话与 UI 本地选择也不应直接视为存档数据。

尚需独立设计和实现：任务交付与奖励、完整条件 / 效果、中断来源接入、自动触发 / Boss 遭遇战以及保存恢复。
蓝图控件类、`BindWidget` 名称、DataAsset、GameplayTag 注册和实际输入行为需要资产或运行证据；本轮未核对，不能仅凭 C++ 接线认定全部可用。

## 7. 源码与阅读入口

- [类型定义](../../../Source/EscapeGame/Dialogue/EscapeDialogueTypes.h)、[对话定义](../../../Source/EscapeGame/Dialogue/DialogueDefinition.h)、[任务定义](../../../Source/EscapeGame/Dialogue/QuestDefinition.h)
- [Subsystem 接口](../../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.h)、[Subsystem 实现](../../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.cpp)、[存档容器](../../../Source/EscapeGame/Dialogue/EscapeDialogueSaveGame.h)
- [对话 Widget](../../../Source/EscapeGame/UI/DialogueWidget.cpp)、[任务 Journal](../../../Source/EscapeGame/UI/QuestJournalWidget.cpp)、[Tracker](../../../Source/EscapeGame/UI/QuestTrackerWidget.cpp)、[Controller](../../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp)
- [原始目标与路线](../../Archive/Plans/Dialogue/mission_and_dialogue.md)、[统一历史记录](../../History/project_technical_evolution.md#dialogue)

稳定 Tag 命名沿用 `Dialogue.*`、`Dialogue.Node.*`、`Dialogue.Option.*`、`NPC.*`、`Quest.*`、`Quest.Objective.*`、`Flag.*`、`Encounter.*`、`Puzzle.*`、`Reward.*`。各类 ID 应保持唯一，跨资产引用与存档键使用稳定 Tag，不以列表序号或显示文本代替。
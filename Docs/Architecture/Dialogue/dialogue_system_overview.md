# 对话与任务系统：当前职责与状态快照

最后核对：2026-12-11。

本文以当前 C++ 源码、`-NullRHI` 自动化测试及 `L_AltusPlateau` 阶段 B 实机验收为依据，说明对话与任务系统的职责划分、已实现条件/效果、多句线性播放与世界事件桥接边界。早期原型与学习切片沿革归入[项目技术迭代过程](../../History/project_technical_evolution.md#dialogue)。

[返回架构索引](../README.md) · [返回文档导航](../../README.md) · [12 月 11 日亚坛阶段 B 日志](../../DevelopmentLogs/2026-12-11-altus-plateau-phase-b-gameplay-loop.md) · [11 月 29 日 Wave 2 重构日志](../../DevelopmentLogs/2026-11-29.md)

## 1. 数据与职责分层

类型定义已按依赖粒度拆分为三份头文件：轻量任务与条件头 [EscapeQuestTypes.h](../../../Source/EscapeGame/Dialogue/EscapeQuestTypes.h)（含统一本地化真源 `EscapeQuestText::GetQuestStateDisplayText`）、运行时/存档类型头 [EscapeDialogueRuntimeTypes.h](../../../Source/EscapeGame/Dialogue/EscapeDialogueRuntimeTypes.h)（含 `LogEscapeDialogue` 与全显式初始化的 `FInterruptPolicy`），以及伞形兼容头 [EscapeDialogueTypes.h](../../../Source/EscapeGame/Dialogue/EscapeDialogueTypes.h)。

| 层次 | 所有者 / 类型 | 当前职责 |
|---|---|---|
| 静态内容配置（只读共享） | `UDialogueDefinition`、`UQuestDefinition`、`FDialogueNode` | 对话节点、节点内多句台词 `TArray<FText> Lines`（兼容单句 `SpeakerText`）、选项、条件、效果、任务目标与奖励定义；运行时全局不可变，严禁写回进度 |
| 场景身份与入口 | `UDialogueParticipantComponent`、`ADialogueNPC` | 参与者身份、显示名、`MaxTalkDistance`、对话资产与触发配置；已移除空 `Tick`，`CanInteract` 校验 `bCanInteract && bCanTalk && !IsConversationActive()` |
| 瞬态活动会话 | `FConversationSession`、`ActiveParticipantComponent`（弱引用）、`ActiveInstigatorActor`（弱引用）、`ActiveSessionTranscript` | 当前对话、节点、会话标识、生效 `InterruptPolicy`、**节点内唯一可变游标 `CurrentLineIndex`** 与本次会话有序对白记录；结束后失活并对称解绑全部委托与定时器 |
| 单局内存状态 | `DialogueRuntimeMap`、`QuestRuntimeMap`、`GlobalFlagMap` 及单局探索历史集（`SessionCollectedItemCounts` 等） | 已读节点、已选选项、分支旗标、任务/目标进度、全局旗标与倒序探索回溯历史；对蓝图统一为 `Transient, BlueprintReadOnly`，必须经 Subsystem 受控入口写入 |
| 全局追踪 vs UI 本地预览 | Subsystem `TrackedGameplayTag` vs Journal `SelectedQuestID` | 全局追踪驱动 HUD `UQuestTrackerWidget`，任务进入终态自动置空并广播；Journal 单击列表仅切换右栏预览，不修改全局追踪 |
| 持久化容器与 API | `UEscapeDialogueSaveGame` 与 `Write/Read/Save/LoadState*` | C++ 内存序列化与磁盘槽位读写闭环已实现并经单元测试通过；跨会话自动存读档串联留待阶段 C |

`UDialogueQuestSubsystem : UGameInstanceSubsystem` 统一管理会话、规则求值、世界事件桥接、资产缓存与状态流转；Widget 负责只读快照展示与对象池复用；`AEscapeGamePlayerController` 负责 UI 生命周期、输入模式与对话/战斗互斥。

## 2. 当前对话链路与多句线性播放

```text
玩家交互 (E) → ADialogueNPC → StartConversation
  ├─ 安全区检查：位于安全区且无外部遭遇威胁时清除残留挥刀 InCombat
  ├─ 校验 Arbiter 战斗门禁与参与方状态，绑定跨世界/OnEndPlay/OnDestroyed/OnDeathRequested
  ├─ 启动 MaxTalkDistance (0.2s) 周期三维距离检测
  └─ EnterDialogueNode(StartNodeID)
       ├─ ResolveDisplayNodeFromBranchChain（纯解析 Branch 链，含环路与最大跳数保护，零副作用）
       └─ CommitDisplayNode（重置 CurrentLineIndex=0、写已读/对白历史、执行 OnEnterEffects、广播 OnDialogueNodeChanged）
            ↓
      Controller 折叠主 HUD 并显示 UDialogueWidget（按 ActiveSession.bLockPlayer 决定锁移动/光标）
            ↓
      节点内逐句线性播放：
      ├─ HasMoreLinesInCurrentNode() == true → 隐藏选项，点击对白/确认键调用 AdvanceOrCloseConversation() 递增 CurrentLineIndex 并追加历史
      └─ 抵达末句 → GetDisplayOptions() 展示按 SortOrder 稳定排序的选项（支持灰显不可选选项与 FailureHint）
            ├─ 有选项：点击 OptionID → SelectOption → 按序执行 Effects → 跳转或 EndConversation
            └─ 无选项：点击推进 → 沿 NextNodeID 跳转下一节点，或以 NormalEnd 关闭会话
```

- **跨世界安全与自动收尾**：`Initialize`/`Deinitialize` 对称绑定 `FWorldDelegates::OnWorldBeginTearDown` 与 `OnWorldCleanup`；所有参与方均以 `TWeakObjectPtr` 持有，任一方退出世界、销毁（PendingKill 安全解绑）或生命归零（`OnDeathRequested`）均自动收尾对话；受击/入战通过 `RequestInterruptConversation(Reason)` 遵循 `ResolveEffectiveInterruptPolicy()` 策略裁决。
- **零垃圾子节点 Tag 的多句设计**：长段叙事台词直接配置在单节点的 `FDialogueNode::Lines` 中（通过纯只读方法 `GetLineCount()` / `GetLineText(Index)` / `HasNextLine(Index)` 读取），无需为每句话拆出独立 `NodeID`；切节点、打断重开自动将 `FConversationSession::CurrentLineIndex` 归零，杜绝污染只读 `UDataAsset`。
- **跳过与防卡死**：支持 `SkipConversation()`（校验参与方与节点允许跳过）与 `AdvanceOrCloseConversation()`，彻底消除无选项节点卡死。

## 3. 条件与效果的真实支持范围

### 3.1 `EvaluateCondition`（6/7 已实现，统一支持 `EConditionCompareMode` 与 `bInvert`）

| 条件枚举 (`EDialogueConditionType`) | 当前实现语义 |
|---|---|
| `GlobalFlagIs` | 查询 `GlobalFlagMap[FlagID]`（缺键按 `false`），支持 `Exists` 及比较模式 |
| `DialogueNodeSeen` | 优先查当前会话 `DialogueID`，未命中时跨 `DialogueRuntimeMap` 扫描 `SeenNodeIDs`（支持跨对话条件） |
| `QuestStateIs` | 查询 `QuestRuntimeMap[QuestID]`（缺键按 `EQuestState::NotStarted`），支持 `Exists` 及比较模式 |
| `ObjectiveCompleted` | 查询指定任务目标 `ObjectiveStates[ObjectiveID].bCompleted` |
| `HasItem` | 解析当前玩家 `UInventoryComponent::GetTotalCountOfItem(ItemID)`，与 `RequiredCount`/`ExpectedIntValue` 比较 |
| `BossStateIs` | 查询 `EncounterID`（回退 `FlagID`）在 `GlobalFlagMap` 中的 `NumericValue`（约定 `0=未开战 / 1=战斗中 / 2=已击败`） |
| `PuzzleSolved` | **预留（尚未接入世界解谜运行时系统）**：输出警告日志，基础结果 `false` 后仍统一应用 `bInvert` |

### 3.2 `ApplyEffect`（11/11 全部实现执行分支）

| 效果枚举 (`EDialogueEffectType`) | 当前实现行为与不变量 |
|---|---|
| `SetGlobalFlag` | 校验 `FlagID` 并创建或更新布尔/数值与时间戳 |
| `CloseDialogue` | 有活动会话时调用 `EndConversation(NormalEnd)` 并立即终止后续选项跳转 |
| `StartQuest` | 仅当原状态为 `NotStarted` 时转 `Active`；加载并校验定义资产（不裸写无定义追踪标签）；随后调用 `SyncQuestObjectivesFromWorldState` 按背包与单局探索历史回溯同步已完成目标（支持先清怪/拿钥/开门/杀 Boss 后接任务直接进入 `ReadyToTurnIn`） |
| `SetQuestState` | 受控更新任务状态；进入终态（`Completed`/`RewardClaimed`/`Failed`）时自动调用 `ClearTrackedQuestIfTerminal` 清空全局追踪 |
| `AddObjectiveProgress` | 校验 `Active` 状态、已加载定义与合法目标；正数增量封顶至需求量，全部必选目标完成时转 `ReadyToTurnIn`（配置 `UQuestDefinition::bAutoComplete` 时自动进入 `Completed`） |
| `GiveItem` | 查 `DT_ItemData` 经 `GrantItemWithOverflowFallback` 发放物品；背包满时在玩家前方贴地生成永久 `APickupData` |
| `RemoveItem` | 从玩家背包安全移除指定数量物品 |
| `SaveGame` | 调用 `SaveStateToSlot(SaveSlotName, UserIndex)`（受 `bAutoSaveEnabled` 约束） |
| `GrantReward` | 执行事务化发奖 `ExecuteGrantQuestRewards`：零副作用预检 → 物品发奖支持溢出贴地与未交付余量持久化（防止重复领奖或吞奖）→ 永久最大生命奖励经 `UEscapeQuestAttributeRewardEffect` 独立叠加（与装备槽互不干扰），生命同步恢复失败时原子回滚 |
| `StartBossEncounter` | 广播 `OnBossEncounterStartRequested(EncounterID)`，由场景中的 `ABossArenaController` 解耦响应 |
| `BroadcastWorldEvent` | 调用 `NotifyWorldEventTriggered`：记录单局事件历史、广播 `OnWorldEventTriggered` 并推进 `TriggerWorldEvent` 任务目标 |

## 4. 任务状态流转、世界事件桥接与追踪

- **世界事件驱动目标推进**：提供 5 个解耦入口——`NotifyNPCTalked`、`NotifyItemCollected`（由 `AEscapeGameGameMode` 桥接玩家背包入包事件）、`NotifyEnemyKilled`、`NotifyLocationReached`（由 `AQuestLocationTrigger` / `ASafeZoneVolume` 上报）、`NotifyWorldEventTriggered`（由宝箱/Boss 门/Boss 控制器上报），统一汇聚至 `AdvanceObjectivesByWorldEvent(...)`。
- **双层防重契约**：一次性目标通过 `SourceID` 去重；可累加目标（如击杀多名小怪）通过每只敌人独立的 `InstanceEventId`（`FGuid`）防止同怪重复计数、确保不同怪准确累加。
- **倒序探索回溯**：Subsystem 在单局内存中记录 `SessionTriggeredWorldEvents`、`SessionReachedLocations`、`SessionTalkedNPCs`、`SessionCollectedItemCounts`（防止钥匙消耗开门后背包数为 0 无法回溯）与 `SessionEnemyKillCounts`（配 `SessionCountedKillGuids`），保证先探索再接取任务也能无缝推进。
- **全局追踪管理**：`SetTrackedQuest(QuestID)` 要求任务已存在、非终态且已加载定义，实际切换后广播 `OnTrackedQuestChanged(QuestID)`；`ClearTrackedQuest()` 允许主动取消追踪并广播空标签；任务进入终态时自动清锁。

## 5. UI 快照、对象池与叙事排版契约

- `BuildQuestDisplayData` 将静态定义与内存进度合成为只读 `FQuestDisplayData`（含目标文本、当前/所需数、完成标记及奖励摘要）；UI 全部消费稳定 `QuestID`/`OptionID` 重查快照，不跨层持有运行时状态指针。
- **`UDialogueWidget` & `UDialogueOptionWidget`**：弱引用持有 Subsystem；使用 `OptionWidgetPool` 复用选项行；支持 `GetDisplayOptions()` 灰显不可选选项与 `FailureHint`、`ResolveSpeakerDisplayName()`、`Button_History` 可滚动历史浮层与 `NativeOnPreviewKeyDown` 键盘焦点恢复；2026-12-11 重建 `WBP_Dialogue` 补齐无有效立绘时自动折叠 `Overlay_Portrait` 并对称左扩铭牌/正文、正文包入 `ClipToBounds` 的 `ScrollBox_SpeakerContext` 防溢出、底层铺设全屏透明左键承接层防点对白误挥刀，并在退出非锁定对话时刷新控制器按键状态。
- **`UQuestJournalWidget` & `UQuestTrackerWidget`**：Journal 使用 `Collapsed` 关闭保留实例与快照缓存，采用 Dirty 标记与 `QuestRows` 对象池（按可交付优先、标题、`QuestID` 排序），右栏 Tracker 以手动预览模式工作；HUD 自动追踪模式按 `ChangedQuestID` 过滤无关更新并池化复用 `ObjectiveRowPool`。详见 [UI v2 与实时调优台架构](../UI/ui_v2_and_tuner_overview.md)。

## 6. 存档闭环与验证边界

- **已验证闭环**：
  - `DialogueQuestSubsystemTest.cpp`（34 项）+ `AltusGameplayLoopTest.cpp`（含 Branch 链、多句对话零资产污染、倒序回溯、SourceID/InstanceGuid 去重、发奖溢出与属性原子回滚）全量纳入 `-NullRHI` **`109/109` 通过**；
  - `L_AltusPlateau` 资产装配完成主线任务 `DA_Quest_Altus_ClearArena`（4 目标 + 传说腰带 + 永久最大生命 +20）、向导艾尔文 `DA_Dialogue_Altus_Guide`（6 态分支）、流浪商人马洛 `DA_Dialogue_Altus_Merchant`（2 态分支 + 4 句藏宝线索），经 `EditorValidatorSubsystem` 校验全员 `VALID` 并经用户多轮 PIE 实机验证逐句对话、安全区交谈与完整任务通关。
- **阶段 C 延后边界**：
  - `WriteStateToSaveGame` / `ReadStateFromSaveGame` / `SaveStateToSlot` / `LoadStateFromSlot` 的 C++ 闭环与单元测试已通过，但**跨会话整局存档串联**（含宝箱/Boss 门/背包/装备联动自动读写）、**商人马洛商店买卖界面**及 **Excel/Graph 通用剧情编辑工具链**留待阶段 C。

## 7. 源码与资产入口

- **类型与定义**：[EscapeQuestTypes.h](../../../Source/EscapeGame/Dialogue/EscapeQuestTypes.h)、[EscapeDialogueRuntimeTypes.h](../../../Source/EscapeGame/Dialogue/EscapeDialogueRuntimeTypes.h)、[EscapeDialogueTypes.h](../../../Source/EscapeGame/Dialogue/EscapeDialogueTypes.h)、[DialogueDefinition.h](../../../Source/EscapeGame/Dialogue/DialogueDefinition.h)、[QuestDefinition.h](../../../Source/EscapeGame/Dialogue/QuestDefinition.h)
- **运行时与存档**：[DialogueQuestSubsystem.h](../../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.h)、[DialogueQuestSubsystem.cpp](../../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.cpp)、[DialogueParticipantComponent.h](../../../Source/EscapeGame/Dialogue/DialogueParticipantComponent.h)、[DialogueNPC.cpp](../../../Source/EscapeGame/Dialogue/DialogueNPC.cpp)、[EscapeDialogueSaveGame.h](../../../Source/EscapeGame/Dialogue/EscapeDialogueSaveGame.h)
- **UI 与控制器**：[DialogueWidget.cpp](../../../Source/EscapeGame/UI/DialogueWidget.cpp)、[DialogueOptionWidget.cpp](../../../Source/EscapeGame/UI/DialogueOptionWidget.cpp)、[QuestJournalWidget.cpp](../../../Source/EscapeGame/UI/QuestJournalWidget.cpp)、[QuestTrackerWidget.cpp](../../../Source/EscapeGame/UI/QuestTrackerWidget.cpp)、[EscapeGamePlayerController.cpp](../../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp)
- **测试**：[DialogueQuestSubsystemTest.cpp](../../../Source/EscapeGame/Tests/DialogueQuestSubsystemTest.cpp)、[AltusGameplayLoopTest.cpp](../../../Source/EscapeGame/Tests/AltusGameplayLoopTest.cpp)
- **稳定 Tag 约定**：`Dialogue.*`、`Dialogue.Node.*`、`Dialogue.Option.*`、`NPC.*`、`Quest.*`、`Quest.Objective.*`、`Flag.*`、`WorldEvent.*`、`Encounter.*`、`Location.*`、`Reward.*`。跨资产引用与存档键一律使用稳定 Tag，不以数组下标或显示文本代替。

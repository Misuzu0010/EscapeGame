# Quest Journal Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让玩家按 `J` 打开任务日志，在左侧查看进行中/可交付任务、选择任务查看详情，并将其设为右上角 HUD 的当前追踪任务。

**Architecture:** `UDialogueQuestSubsystem` 仍是任务状态、追踪状态、筛选和排序的唯一来源；Journal 与 HUD 只读 `FQuestDisplayData` 快照并调用 `SetTrackedQuest`。`UQuestJournalWidget` 保存本地 `SelectedQuestID`，负责动态创建任务行和目标行；PlayerController 负责全屏菜单的创建、输入模式与背包互斥。

**Tech Stack:** Unreal Engine 5.7、C++、Enhanced Input、UMG、GameInstance Subsystem、动态多播委托、UE Automation Test。

---

> 本项目协作规则覆盖上方通用提示：核心任务系统由开发者实现；Agent 仅提供计划、review 和获得明确授权后的局部实现。不要委派子 Agent，不自动提交，不由 Agent 编译、运行 Automation Test 或启动 PIE。

## 文件与职责映射

| 文件 | 变更职责 |
| --- | --- |
| `Dialogue/EscapeDialogueTypes.h` | 任务日志查询结构、排序枚举与 `FQuestDisplayData::bIsTracked`。 |
| `Dialogue/DialogueQuestSubsystem.h/.cpp` | 查询、稳定排序、设置追踪、追踪事件与首次接取时间。 |
| `Tests/DialogueQuestSubsystemTest.cpp` | 任务列表筛选/排序与追踪合法性的 Automation Test。 |
| `UI/QuestTrackerWidget.h/.cpp` | 订阅独立的追踪变化事件，刷新右上角 Tracker。 |
| `UI/QuestListRowWidget.h/.cpp` | 新建动态任务行，显示并上报点击 QuestID。 |
| `UI/QuestJournalWidget.h/.cpp` | 新建 Journal 根 Widget，管理本地选择、详情、目标行和追踪按钮。 |
| `UI/GameHUDWidget.h/.cpp` | 在既有 HUD 中初始化右上角 `UQuestTrackerWidget`。 |
| `Character/EscapeGameCharacter.h/.cpp` | 声明 `QuestLogAction` 并把 J 输入转交 Controller。 |
| `Character/EscapeGamePlayerController.h/.cpp` | 创建/开关 Journal，管理输入和与背包的互斥。 |
| `Content/Input/Actions/IA_QuestLog.uasset` | 新建 J 键 Input Action。 |
| `Content/Input/IMC_Default.uasset` | 映射 `IA_QuestLog` 到键盘 J。 |
| `Content/UI/Quest/WBP_QuestObjectiveRow.uasset` | 现有目标行 C++ 类的 Designer 资产。 |
| `Content/UI/Quest/WBP_QuestTracker.uasset` | 右上角 HUD 追踪任务 Widget。 |
| `Content/UI/Quest/WBP_QuestListRow.uasset` | 左侧可点击动态任务行 Widget。 |
| `Content/UI/Quest/WBP_QuestJournal.uasset` | 左列表 + 中央详情的全屏 Journal。 |
| `Content/UI/Inventory/WBP_HUD.uasset` | 仅添加右上角 Tracker 子控件；不改左上生命/体力布局。 |
| 实际玩家 Character / PlayerController Blueprint | 指派 `QuestLogAction`、`QuestJournalClass` 与各 Widget Class。 |
| `Docs/DevelopmentLogs/2026-07-26.md` | 仅在开发者完成验证后回填真实结果。 |

## 固定接口契约

```text
EQuestListSortMode
  TrackedFirstThenStartedTime
  StartedTimeNewest
  StartedTimeOldest
  TitleAscending

FQuestListQuery
  IncludedStates : TArray<EQuestState>   // 空数组表示不按状态过滤
  SortMode : EQuestListSortMode

UDialogueQuestSubsystem
  TArray<FQuestDisplayData> GetQuestDisplayDataListByQuery(const FQuestListQuery& Query) const
  bool SetTrackedQuest(FGameplayTag QuestID)
  OnTrackedQuestChanged(FGameplayTag NewTrackedQuestID)

UQuestListRowWidget
  SetQuestData(const FQuestDisplayData& Data, bool bSelected)
  SetSelected(bool bSelected)
  OnQuestRowSelected(FGameplayTag QuestID)

UQuestJournalWidget
  InitializeQuestJournal(UDialogueQuestSubsystem* Subsystem)
  RefreshQuestJournal()
```

`SetTrackedQuest` 只接受拥有有效显示定义且状态为 `Active` 或 `ReadyToTurnIn` 的任务。`FQuestDisplayData::bIsTracked` 仅由 Subsystem 填写，UI 不得写入。Journal 当前查询固定使用 `Active + ReadyToTurnIn` 与 `TrackedFirstThenStartedTime`；枚举与查询结构仅预留未来扩展，不创建历史 Tab。

## Task 1：先补任务日志核心 RED 测试

**Files:**

- Modify: `Tests/DialogueQuestSubsystemTest.cpp`
- Read: `Dialogue/EscapeDialogueTypes.h:417-436`
- Read: `Dialogue/DialogueQuestSubsystem.h:1-150`

- [ ] **Step 1：写状态筛选与稳定排序测试**

新建 `EscapeGame.QuestJournal.ListQuery.FiltersAndSorts`。用 `NewObject<UDialogueQuestSubsystem>` 创建 Subsystem，并手工填入三条有效的 `UQuestDefinition`/`FQuestRuntimeState`：

```text
Quest A: Active, StartedTimeSeconds=10, 未追踪
Quest B: ReadyToTurnIn, StartedTimeSeconds=20, 已追踪
Quest C: Completed, StartedTimeSeconds=30
```

查询 `IncludedStates={Active, ReadyToTurnIn}`、`SortMode=TrackedFirstThenStartedTime`。断言结果数量为 2、顺序为 B 后 A、两条 `bIsTracked` 分别为 true/false，且 C 不在结果中。

- [ ] **Step 2：写追踪合法性测试**

新建 `EscapeGame.QuestJournal.SetTrackedQuest.ValidatesState`。先把有效 Active 任务设为追踪，断言返回 true 与 `GetTrackedQuestDisplayData` 的 QuestID 一致；再请求追踪 Completed 任务，断言返回 false 且原追踪 QuestID 未变；再次请求当前追踪任务，断言返回 true 且状态未变。

- [ ] **Step 3：由开发者运行新增测试，确认 RED**

在 Automation 面板运行 `EscapeGame.QuestJournal`。预期：缺少查询类型、查询函数和 `SetTrackedQuest` 时无法编译或测试失败；记录第一个完整错误。Agent 不运行。

## Task 2：实现查询、排序与追踪的核心边界

**Files:**

- Modify: `Dialogue/EscapeDialogueTypes.h:417-436` 及 `FQuestRuntimeState` 定义附近
- Modify: `Dialogue/DialogueQuestSubsystem.h:18-150`
- Modify: `Dialogue/DialogueQuestSubsystem.cpp:376-416,552-630`
- Test: `Tests/DialogueQuestSubsystemTest.cpp`

- [ ] **Step 1：声明显示与查询类型**

在 `EscapeDialogueTypes.h` 增加 `EQuestListSortMode`、`FQuestListQuery`，并给 `FQuestDisplayData` 增加默认 false 的 `bIsTracked`。查询结构必须是 `USTRUCT(BlueprintType)`，字段为 `UPROPERTY(BlueprintReadWrite)`；显示标记使用 `BlueprintReadOnly`。

- [ ] **Step 2：在显示快照中填充追踪标记**

在 `BuildQuestDisplayData` 已填充 `QuestID` 后，以 `QuestID == TrackedGameplayTag` 写入 `bIsTracked`。它不改变任何 Map 或 Tag。

- [ ] **Step 3：实现可扩展列表查询**

新增 `GetQuestDisplayDataListByQuery`：遍历 `QuestRuntimeMap`，先检查 `IncludedStates`（空数组时不筛选），再调用 `BuildQuestDisplayData`；定义缺失时沿用现有 Warning 并跳过。完成后按契约排序：

```text
TrackedFirstThenStartedTime：bIsTracked 降序，StartedTimeSeconds 降序，QuestID 字符串升序
StartedTimeNewest：StartedTimeSeconds 降序，QuestID 字符串升序
StartedTimeOldest：StartedTimeSeconds 升序，QuestID 字符串升序
TitleAscending：QuestTitle 文本比较；相同标题以 QuestID 字符串升序
```

`GetQuestDisplayDataList()` 保留为无状态筛选的兼容入口；它可内部创建空 `IncludedStates` 的 Query，而不得让 Widget 读取 Map。

- [ ] **Step 4：实现追踪接口与独立事件**

声明 `FOnTrackedQuestChanged` 与 `OnTrackedQuestChanged`。`SetTrackedQuest` 依次验证 QuestID、运行时状态、状态是否为 Active/ReadyToTurnIn、`BuildQuestDisplayData` 是否成功；失败输出包含 QuestID 与原因的 Warning 并返回 false。通过验证后：若与当前 Tag 相同则返回 true 且不广播；否则更新 `TrackedGameplayTag`，广播新 Tag 并返回 true。

- [ ] **Step 5：修正 StartQuest 的初始化路径**

在 `ApplyEffect(StartQuest)` 的 `NotStarted -> Active` 分支写入 `StartedTimeSeconds`：优先 `GetWorld()->GetTimeSeconds()`，World 不可用时写 `0`。不要覆盖重复接取的开始时间。该任务加载了有效定义时调用 `SetTrackedQuest`，取代直接写 `TrackedGameplayTag`；随后仍只广播一次 `OnQuestRuntimeChanged`。没有有效定义的规则任务可进入 Active，但不自动追踪。

- [ ] **Step 6：由开发者运行 Task 1 测试**

预期两个 `EscapeGame.QuestJournal.*` 测试通过。先处理失败的一个断言，不继续 UI 任务。Agent 不运行。

## Task 3：让既有 HUD Tracker 响应追踪切换

**Files:**

- Modify: `UI/QuestTrackerWidget.h:21-55`
- Modify: `UI/QuestTrackerWidget.cpp:37-157`

- [ ] **Step 1：增加追踪变化回调**

为 `UQuestTrackerWidget` 增加 `HandleTrackedQuestChanged(FGameplayTag)` 并在 `InitializeQuestTracker` 同时绑定 `OnQuestRuntimeChanged` 与 `OnTrackedQuestChanged`。两个回调都调用 `RefreshTrackedQuest`。

- [ ] **Step 2：统一解绑逻辑**

将 `UnbindQuestRuntimeChanged` 改为能解除两个委托的明确函数名；在重新初始化和 `NativeDestruct` 中调用它。解绑后 Reset 弱引用，避免重复初始化累积绑定。

- [ ] **Step 3：保持无追踪任务的 HUD 行为**

保留 `GetTrackedQuestDisplayData` 失败时的清空和 `Collapsed` 行为；不在 Tracker 内改任务状态、排序或追踪选择。

## Task 4：实现 Journal 与任务行 UI 胶水类

**Files:**

- Create: `UI/QuestListRowWidget.h`
- Create: `UI/QuestListRowWidget.cpp`
- Create: `UI/QuestJournalWidget.h`
- Create: `UI/QuestJournalWidget.cpp`
- Read: `UI/QuestObjectiveRowWidget.h/.cpp`

- [ ] **Step 1：创建 `UQuestListRowWidget`**

声明必需 BindWidget：`Button_QuestRow`、`Text_QuestTitle`、`Text_QuestState`、`Image_TrackedMarker`、`Border_Selected`。`NativeOnInitialized` 只绑定 Button 点击一次；点击时从缓存的 `QuestID` 广播 `OnQuestRowSelected`。`SetQuestData` 设置标题、状态文本、追踪图标可见性，并调用 `SetSelected`；它不持有 Subsystem 指针。

- [ ] **Step 2：创建 `UQuestJournalWidget` 数据绑定**

声明 BindWidget：`VerticalBox_QuestList`、`Text_SelectedQuestTitle`、`Text_SelectedQuestDescription`、`Text_SelectedQuestState`、`VerticalBox_SelectedQuestObjectives`、`Button_TrackQuest`、`Text_EmptyState`。声明 `QuestListRowClass`、`QuestObjectiveRowClass`、弱 Subsystem 引用和本地 `SelectedQuestID`。

`InitializeQuestJournal` 先解绑旧 Subsystem，再绑定两个事件并调用 `RefreshQuestJournal`。`NativeDestruct` 必须解绑。

- [ ] **Step 3：实现列表刷新与默认选择**

Journal 每次用固定 Query 获取 Active/Ready 列表，清空 `VerticalBox_QuestList` 后动态创建行。若原 `SelectedQuestID` 仍在结果中，保留选择；否则选 `bIsTracked=true` 的第一项；仍不存在则选数组首项；空数组则清空详情、隐藏追踪按钮、显示空状态。每个行的动态委托绑定到 Journal 的选择回调。

- [ ] **Step 4：实现详情与追踪按钮**

详情刷新时按 `SelectedQuestID` 在最新列表快照中查找，设置标题、描述、状态，并清空/动态创建 `UQuestObjectiveRowWidget`。按钮点击只调用 `Subsystem->SetTrackedQuest(SelectedQuestID)`；返回 false 时不清空选择。成功后的事件触发统一刷新，不能手工修改 `bIsTracked`。

- [ ] **Step 5：实现缺失依赖的安全早退**

Subsystem、列表容器、目标容器、Button、Row Class 或 ObjectiveRowClass 为空时输出具体控件/类名 Warning 后 return。无任务时不能访问 `List[0]`；选择到已从查询中消失的 QuestID 必须回退到默认选择规则。

## Task 5：接入 HUD、J 输入和 PlayerController

**Files:**

- Modify: `UI/GameHUDWidget.h/.cpp`
- Modify: `Character/EscapeGameCharacter.h:47-112`
- Modify: `Character/EscapeGameCharacter.cpp:100-141`
- Modify: `Character/EscapeGamePlayerController.h/.cpp`
- Create: `Content/Input/Actions/IA_QuestLog.uasset`
- Modify: `Content/Input/IMC_Default.uasset`

- [ ] **Step 1：在 HUD 初始化 Tracker**

给 `UGameHUDWidget` 增加 `BindWidgetOptional` 的 `UQuestTrackerWidget* QuestTrackerWidget`。在 `InitializeWidget` 中从 `GetGameInstance()` 获取 `UDialogueQuestSubsystem`，两者有效时调用 `QuestTrackerWidget->InitializeQuestTracker`。缺任一对象时输出 Warning；不改左上生命、体力、Hotbar 的布局或初始化行为。

- [ ] **Step 2：添加 J 输入资产与 Character 转发**

创建 Value Type 为 Boolean 的 `IA_QuestLog`，在 `IMC_Default` 映射键盘 J。给 Character 增加 `QuestLogAction` 属性和一个私有输入回调；在 `SetupPlayerInputComponent` 的 Enhanced Input 分支绑定 `Started`。回调只 Cast 当前 Controller 为 `AEscapeGamePlayerController` 并调用 `ToggleQuestJournalUI`；Cast 失败输出 Warning。

- [ ] **Step 3：在 Controller 管理 Journal 实例**

增加 `QuestJournalClass`（`TSubclassOf<UQuestJournalWidget>`）、`QuestJournalInstance` 与公开 `ToggleQuestJournalUI`。首次打开：验证 Class 与 `DialogueSubsystem`，CreateWidget，调用 `InitializeQuestJournal`；每次打开调用 `RefreshQuestJournal`。实例可见时再次按 J 关闭。

- [ ] **Step 4：实现与背包的互斥输入模式**

新增 `SetQuestJournalVisibility(bool)`。打开 Journal 前若 `InventoryMenuInstance` 在视口中，调用现有 `SetInventoryVisibility(false)`；打开 Journal 时使用 `FInputModeGameAndUI`、焦点设为 Journal、显示鼠标、忽略移动/视角。打开背包前若 Journal 在视口中，先关闭 Journal。关闭最后一个全屏菜单时恢复 `GameOnly`、隐藏鼠标、恢复移动/视角。不要改变 Dialogue UI 的生命周期。

## Task 6：按已完成美术装配 Widget Blueprint

**Files:**

- Create: `Content/UI/Quest/WBP_QuestObjectiveRow.uasset`
- Create: `Content/UI/Quest/WBP_QuestTracker.uasset`
- Create: `Content/UI/Quest/WBP_QuestListRow.uasset`
- Create: `Content/UI/Quest/WBP_QuestJournal.uasset`
- Modify: `Content/UI/Inventory/WBP_HUD.uasset`
- Modify: 当前玩家 Character 与 PlayerController Blueprint

- [ ] **Step 1：装配可复用目标行与列表行**

`WBP_QuestObjectiveRow` 继承 `UQuestObjectiveRowWidget`，包含名为 `Text_ObjectiveDescription`、`Text_ObjectiveProgress`、`Text_ObjectiveCompletion` 的 TextBlock；用 `T_objective_row_normal` 作为默认背景，完成视觉由 Completion 文本/颜色表现。

`WBP_QuestListRow` 继承 `UQuestListRowWidget`，包含契约规定的五个控件名；使用 `T_side_quest_fold_row` 为默认底图，`T_focus_pin` 作为 `Image_TrackedMarker`，用 `Border_Selected` 表达当前选择。

- [ ] **Step 2：装配右上角 Tracker**

`WBP_QuestTracker` 继承 `UQuestTrackerWidget`，使用 `T_tracker_root_frame`、`T_quest_header_plate`、`T_celestial_divider`，并创建 `Text_QuestTitle`、`Text_QuestDescription`、`Text_QuestState`、`VerticalBox_ObjectiveList`。在 Class Defaults 将 `QuestObjectiveRowClass` 指向 `WBP_QuestObjectiveRow`。

- [ ] **Step 3：装配全屏 Journal**

`WBP_QuestJournal` 继承 `UQuestJournalWidget`：左列使用长框与 `VerticalBox_QuestList`；中列使用 `T_quest_header_plate`、`T_main_quest_card`、`Text_SelectedQuestTitle`、`Text_SelectedQuestDescription`、`Text_SelectedQuestState`、`VerticalBox_SelectedQuestObjectives` 与 `Button_TrackQuest`；追踪按钮用 `T_fold_chevron` / `T_focus_pin`；创建 `Text_EmptyState`。在 Class Defaults 指向 `WBP_QuestListRow` 与 `WBP_QuestObjectiveRow`。

- [ ] **Step 4：挂接到运行时蓝图**

在 `WBP_HUD` 右上角加入 `WBP_QuestTracker`，变量名设为 `QuestTrackerWidget`；不改左上血条/体力条。玩家 Character Blueprint 将 `QuestLogAction` 指向 `IA_QuestLog`；PlayerController Blueprint 将 `QuestJournalClass` 指向 `WBP_QuestJournal`。

## Task 7：开发者验证与日志回填

**Files:**

- Update after verification: `Docs/DevelopmentLogs/2026-07-26.md`

- [ ] **Step 1：编译与 Automation Test**

开发者编译工程；若报错，只按第一个完整错误处理。随后运行 `EscapeGame.QuestJournal.*` 与已有 Quest 测试，预期新增筛选/排序/追踪测试通过，既有对话任务测试不回归。Agent 不执行。

- [ ] **Step 2：Editor 配置检查**

检查 `IA_QuestLog` 的 J 映射、四个 Widget Blueprint 的父类、所有 BindWidget 名称、两个动态 RowClass 配置，以及 HUD/Character/PlayerController 的类引用。预期无 “未绑定”“Class=None” 警告。

- [ ] **Step 3：PIE 闭环**

接取至少两项带有效 `UQuestDefinition` 的任务。按 J：Journal 打开、鼠标可用、背包关闭；确认追踪任务优先并默认选中。单击另一行：仅详情和选择框变化。点击追踪：列表标记与右上 Tracker 同步更新。推进一项任务到 `ReadyToTurnIn`：仍在列表；将选择项变为非允许状态时：Journal 按默认规则回退。再次按 J：关闭并恢复游戏输入。Agent 不启动 PIE。

- [ ] **Step 4：如实更新开发日志**

只有步骤 1-3 完成后，记录实际修改文件、验证结果和第一个完整错误及修复结果。未执行的验证必须写“待开发者验证”，不得写“已通过”。

## 完成定义

- J 能可靠打开/关闭 Journal，并与背包菜单互斥。
- Journal 只列出 Active / ReadyToTurnIn，有稳定排序，默认选择追踪任务或第一项。
- 单击任务只改变 UI 本地选择；追踪按钮只通过 `SetTrackedQuest` 改变全局追踪。
- 右上 Tracker 同时响应任务进度和追踪切换。
- 所有任务/目标行均动态生成；Designer 不摆固定数量。
- 左上生命/体力 HUD 保持不变。
- 历史任务、分类 Tab、奖励/存档和新任务规则均未实现。

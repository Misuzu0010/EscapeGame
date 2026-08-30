# Quest Journal 设计文档

日期：2026-07-26
状态：设计已确认，尚未实现。

## 1. 目标与范围

新增一个由 `J` 键打开的全屏任务日志（Quest Journal）。它让玩家查看当前已接取且尚未结算的任务，并把其中一项设为当前追踪任务。

打开后的界面结构：

```text
左侧：任务列表
  - 仅显示 Active 与 ReadyToTurnIn 任务
  - 显示任务标题、状态、当前追踪标记与选中状态

中央：当前选中任务的详情
  - 标题
  - 描述
  - 任务状态
  - 动态目标行（文字、当前 / 目标、完成状态）
  - “追踪此任务”按钮

右上角 HUD：独立的紧凑 UQuestTrackerWidget
  - 始终显示全局当前追踪任务
  - 不在 Journal 内复制一份
```

本阶段不显示 `Completed`、`RewardClaimed`、`Failed` 的历史任务；也不做任务分类标签、搜索、分页、任务放弃、奖励领取、失败规则、存档映射或伤害/背包联动。

## 2. 现有架构事实

`UDialogueQuestSubsystem` 已是任务运行时状态的唯一拥有者：

- `QuestRuntimeMap` 保存每项任务的 `FQuestRuntimeState`。
- `LoadedQuestDefinitions` 保存对应 `UQuestDefinition`，用于取得标题、描述和目标静态文本。
- `BuildQuestDisplayData` 已能合并静态定义和运行时进度，生成 `FQuestDisplayData`。
- `GetTrackedQuestDisplayData` 已能读取 `TrackedGameplayTag` 指向的追踪任务。
- `GetQuestDisplayDataList` 已能枚举显示快照，但当前直接遍历 `TMap`，包含所有运行时状态且没有稳定排序或筛选。
- `OnQuestRuntimeChanged(QuestID)` 只表示任务状态/进度变化。
- `FQuestRuntimeState` 已声明 `StartedTimeSeconds`，但当前 `StartQuest` 尚未在首次接取时写入它，因此不能直接依赖其现有值排序。

已有 `UQuestTrackerWidget` 与 `UQuestObjectiveRowWidget`：前者显示一条追踪任务，后者动态显示单个目标。当前这两个 C++ Widget 尚未完成 Editor Widget Blueprint、HUD 组合与 PIE 验证。

## 3. 职责边界

### 3.1 核心任务逻辑（开发者设计/实现）

以下属于任务核心系统，不由 UI 自行决定：

- 哪些任务状态可进入日志列表。
- 列表的稳定排序规则。
- 哪些任务允许被设为追踪任务。
- `TrackedGameplayTag` 的写入与追踪变化事件。
- 任务快照的只读查询与显示字段。

### 3.2 UI 装配胶水（后续可由 Agent 实现）

以下只读取既有快照和调用公开接口：

- `UQuestJournalWidget` 的动态任务列表、当前选中项与详情刷新。
- `UQuestListRowWidget` 的标题、状态、追踪/选中视觉及点击回调。
- 对现有 `UQuestObjectiveRowWidget` 的复用。
- `J` 键请求到 PlayerController 的 UI 打开/关闭路由。
- Journal 与背包菜单的互斥显示、输入模式和鼠标状态。
- 基于现有 PNG 的 `WBP_QuestJournal` / `WBP_QuestListRow` Designer 装配。

UI 绝不直接读写 `QuestRuntimeMap`、`LoadedQuestDefinitions` 或 `TrackedGameplayTag`。

## 4. 核心数据与查询设计

### 4.1 保持原有显示快照为唯一 UI 数据入口

`FQuestDisplayData` 继续承载一项任务的标题、描述、状态、目标数组与 `QuestID`。为支持列表视觉，扩展一个只读显示字段：

```text
bIsTracked
```

它由 `BuildQuestDisplayData` 根据 `QuestID == TrackedGameplayTag` 填充；它不是第二份追踪状态，UI 不可写。

### 4.2 可扩展日志列表查询

保留现有的全量 `GetQuestDisplayDataList()` 作为低层快照接口，新增日志使用的查询入口。查询参数采用一个独立的 `FQuestListQuery`，避免未来每增加一个筛选条件就增加一套函数。

第一版查询字段和行为：

| 字段 | 当前值 | 预留用途 |
| --- | --- | --- |
| `IncludedStates` | `Active`, `ReadyToTurnIn` | 未来可加入 Completed、Failed 等历史页状态。 |
| `SortMode` | `TrackedFirstThenStartedTime` | 未来可改为最新、最早、标题、任务类型。 |

查询函数只返回拥有有效显示定义的任务；缺少 `UQuestDefinition` 的运行时任务不伪造标题，输出 Warning 后跳过。

稳定排序规则：

1. `bIsTracked=true` 的任务在最前。
2. 同一追踪优先级下，按 `FQuestRuntimeState::StartedTimeSeconds` 从新到旧。
3. 若时间相同，按 `QuestID.ToString()` 字典序升序。

因此 UI 不依赖 `TMap` 的非确定遍历顺序。

当任务首次从 `NotStarted` 转为 `Active` 时，Subsystem 写入当前世界时间到 `StartedTimeSeconds`；重复 StartQuest 不覆盖这个值。该写入属于任务运行时状态初始化，而不是 UI 行为。对旧存档或测试中时间仍为 `0` 的多项任务，继续使用 QuestID 作为稳定回退顺序。

### 4.3 设置追踪任务

新增公开核心接口：

```text
bool SetTrackedQuest(FGameplayTag QuestID)
```

成功条件：

1. `QuestID` 有效。
2. `QuestRuntimeMap` 中存在该任务。
3. 任务状态是 `Active` 或 `ReadyToTurnIn`。
4. 该任务拥有有效显示定义（避免将不可显示任务设为 HUD 追踪项）。

失败时不修改 `TrackedGameplayTag`，输出包含 QuestID 和原因的 Warning，并返回 `false`。请求追踪当前已追踪任务时返回 `true`，但不重复广播。

追踪变化不是任务进度变化，因此新增独立事件：

```text
OnTrackedQuestChanged(FGameplayTag NewTrackedQuestID)
```

它只在 `TrackedGameplayTag` 实际变化后广播。`OnQuestRuntimeChanged` 保持只用于进度和状态写入，避免事件语义混淆。

`StartQuest` 第一次成功激活一项且具有有效显示定义的任务时，调用 `SetTrackedQuest` 作为自动追踪策略；这样初次接取也会发出 `OnTrackedQuestChanged`。无显示定义的任务仍可按现有规则进入运行时状态，但不自动成为可见 HUD 追踪项。

## 5. UI 组件设计

### 5.1 `UQuestJournalWidget`

它是全屏 Journal 根 Widget，持有：

- 对 `UDialogueQuestSubsystem` 的弱引用。
- UI 本地的 `SelectedQuestID`。
- `QuestListRowClass` 与 `QuestObjectiveRowClass`。
- 左侧动态任务列表容器。
- 中央标题、描述、状态、目标容器和追踪按钮。
- 可选空状态文本。

初始化流程：

```text
InitializeQuestJournal(Subsystem)
  -> 解绑旧事件
  -> 绑定 OnQuestRuntimeChanged 和 OnTrackedQuestChanged
  -> 查询 Active + ReadyToTurnIn 列表
  -> 默认选择当前追踪任务；否则选择排序后第一项
  -> 生成列表行，并显示选中项详情
```

无可显示任务时，清空列表与详情，隐藏追踪按钮，显示空状态；Journal 本身不强制关闭，玩家可正常按 J 返回游戏。

点击任务行时，只写 `SelectedQuestID` 并刷新详情与选中视觉；不会改变 `TrackedGameplayTag`。

点击追踪按钮时调用 `SetTrackedQuest(SelectedQuestID)`。调用成功后的事件会统一刷新列表、详情和 HUD；调用失败时保留当前选中详情，并由 C++ 输出失败日志。

`NativeDestruct` 必须解绑两个委托。

### 5.2 `UQuestListRowWidget`

每一行由 `FQuestDisplayData` 装配，包含：

- 任务标题。
- 文本化状态（Active / ReadyToTurnIn）。
- 当前追踪图标/标记。
- 选中状态视觉。
- 可点击的 `Button`。

行 Widget 不保存任务进度真相，不直接调用 Subsystem。它在点击后通过动态委托把 `QuestID` 通知 `UQuestJournalWidget`，由父 Widget 管理 `SelectedQuestID`。

### 5.3 复用目标行

中央详情区复用 `UQuestObjectiveRowWidget`。当选中任务改变、进度变化或追踪变化导致整页刷新时，先清空 `VerticalBox_ObjectiveList`，再按 `FQuestDisplayData.Objectives` 动态创建行。不会在 Designer 中摆固定目标格。

## 6. 输入与菜单生命周期

### 6.1 输入路由

新增 `IA_QuestLog`，在当前玩家输入 Mapping Context 中绑定 `J`。`AEscapeGameCharacter` 只负责把输入请求转发给 `AEscapeGamePlayerController`；它不创建 Widget、不保存任务选择，也不访问 Subsystem Map。

`AEscapeGamePlayerController` 负责：

- 保存 `QuestJournalClass` 和 `QuestJournalInstance`。
- 第一次打开时创建实例，从 GameInstance 获取 `UDialogueQuestSubsystem`，调用 `InitializeQuestJournal`。
- 再次打开时刷新并显示现有实例。
- 关闭时隐藏实例。

### 6.2 与背包的互斥规则

Journal 与 InventoryMenu 都是全屏、可交互菜单：

- 打开 Journal 前，若背包已打开，先关闭背包。
- 打开背包前，若 Journal 已打开，先关闭 Journal。
- 打开任何一个菜单时：`FInputModeGameAndUI`、显示鼠标、忽略移动和视角输入。
- 关闭最后一个菜单时：`FInputModeGameOnly`、隐藏鼠标、恢复移动和视角输入。

这不会影响右上角的追踪 HUD；HUD 始终读取当前 `TrackedGameplayTag`。

## 7. 美术装配边界

不生成新的 PNG。现有任务美术应按用途装配：

| 用途 | 现有资产 |
| --- | --- |
| Journal 左侧长列表框 | `T_tracker_root_frame` |
| 左侧任务行 | `T_side_quest_fold_row` |
| 中央详情标题 | `T_quest_header_plate` |
| 中央详情主体 | `T_main_quest_card` |
| 目标行 | `T_objective_row_normal`、`T_objective_row_active` |
| 追踪按钮/箭头 | `T_fold_chevron`、`T_focus_pin` |
| 分隔与装饰 | `T_celestial_divider`、`T_corner_top_left`、`T_corner_bottom_right` |

`WBP_QuestJournal` 只摆放容器和 BindWidget 命名的运行时插槽；任务行与目标行都由 C++ 动态创建。

## 8. 事件流

```text
J 键
  -> Character 请求 PlayerController 打开 Journal
  -> PlayerController 创建/显示 UQuestJournalWidget
  -> Journal 查询 Active + Ready 列表
  -> 默认选中追踪任务或第一项
  -> 动态生成列表行和目标行
```

```text
玩家点击任务行
  -> UQuestListRowWidget 发出 QuestID
  -> UQuestJournalWidget 更新本地 SelectedQuestID
  -> 刷新中央详情与选中视觉
```

```text
玩家点击“追踪”
  -> UQuestJournalWidget 调用 SetTrackedQuest(SelectedQuestID)
  -> Subsystem 更新 TrackedGameplayTag
  -> 广播 OnTrackedQuestChanged
  -> Journal 与 HUD Tracker 重新读取快照并刷新
```

```text
任务进度/状态变化
  -> Subsystem 广播 OnQuestRuntimeChanged(QuestID)
  -> Journal 重新查询并保持 SelectedQuestID（若仍在列表）
  -> 若当前选择已不在允许状态，回退为追踪任务或第一项
  -> HUD Tracker 重新读取追踪快照
```

## 9. 错误处理、验证与停止线

### 9.1 错误处理

- Subsystem、Widget Class、任务定义、动态容器、按钮或行 Class 缺失时，输出明确 Warning 并安全返回。
- 无可显示任务时，不访问数组首项。
- `SetTrackedQuest` 对无效、缺失、不可追踪或不可显示任务不得修改现有追踪任务。
- 事件刷新后，已选任务消失时必须按默认选择规则回退，不能保留悬空 `SelectedQuestID`。
- 不在 Tick 中轮询任务状态；只在初始化和两个委托事件中刷新。

### 9.2 验证责任

开发者执行验证；Agent 不编译、不运行 Automation Test 或 PIE：

1. Automation Test：筛选、排序、追踪合法性、重复追踪不重复广播、缺失定义跳过。
2. 编译：只根据第一个完整错误定位修复。
3. Editor：确认 `IA_QuestLog` 绑定 J，Widget Blueprint 的 BindWidget 名称、行 Class 和贴图正确。
4. PIE：接取两项任务，按 J 打开日志，确认排序和默认选中规则。
5. PIE：单击另一任务，确认只切换详情；点击追踪，确认 HUD Tracker 与列表标记同步。
6. PIE：推进或完成任务，确认目标、状态、列表过滤和选中回退正确。

### 9.3 本阶段停止线

当“J 打开 → 列表选择 → 查看详情 → 设置追踪 → HUD 同步刷新”闭环通过后停止。历史任务、筛选页签、任务分类、奖励/存档和新的任务规则另行设计。

# Quest HUD 原型设计文档

**状态：** 2026-07-13 已确认设计，后续由开发者按小切片自行尝试实现。

## 1. 本阶段目标

在 Editor 中做出可见的 Quest 任务栏原型。它只显示当前追踪任务的：

- 任务标题。
- 任务描述。
- 任务状态。
- 每个目标的描述、当前进度、目标数量与完成状态。

未来会有一个详细任务面板：左边任务列表，右边任务描述与目标。本阶段只为它预留可复用的数据读取接口，**不**创建详细面板、不绑定打开面板的按键。

本阶段也不实现奖励、背包联动、存档、失败条件、限时任务或新的可选目标组功能。

## 2. 当前架构事实

### 2.1 静态配置与运行时状态

`UQuestDefinition` 是静态任务配置，负责描述“任务是什么”：

- `QuestTitle`、`QuestDescription`。
- `Objectives` 中每个目标的 `Description`、`RequiredCount`、`bOptional` 等配置。

`UDialogueQuestSubsystem` 是任务运行时状态的唯一拥有者。它的
`QuestRuntimeMap` 保存“玩家目前做到哪里”：

- `FQuestRuntimeState::QuestState`。
- `FQuestRuntimeState::ObjectiveStates`。
- 每个 `FObjectiveRuntimeState` 的当前数量、目标数量和完成标记。

Widget 不能直接修改这些 Map，也不应该为了显示而自行推导或保存一份任务进度。

### 2.2 当前 HUD 与 Quest 的缺口

`AEscapeGameCharacter` 在本地玩家的 `BeginPlay` 创建 `UGameHUDWidget`。
`UGameHUDWidget` 目前只初始化生命、体力和快捷栏，没有 Quest 子控件。

`LoadedQuestDefinitions` 目前只在 Automation Test 中手工填充，正式游戏路径尚未把
`UQuestDefinition` 加入缓存。因此，即使运行时任务状态存在，UI 也无法可靠读取标题、描述和目标文本。这是 Quest HUD 必须补上的数据来源。

### 2.3 规则层的当前前置问题

`AddObjectiveProgress` 已经会拒绝非 `Active` 任务，但还缺少输入边界验证。
最优先的是 `RequiredCount <= 0`：当前实现可能把非法目标错误地当作已完成，从而把任务推进到 `ReadyToTurnIn`。

在任何 UI 工作开始前，规则层边界必须稳定。

## 3. 职责边界

### 3.1 `UQuestDefinition`

只提供静态任务内容。不保存玩家进度，不广播 UI 事件，不直接创建 Widget。

### 3.2 `UDialogueQuestSubsystem`

它是唯一可以修改 Quest 运行时状态的地方。它负责：

- 校验 `StartQuest` 与 `AddObjectiveProgress` 的输入。
- 写入 `QuestRuntimeMap`。
- 缓存已验证的 `UQuestDefinition`。
- 把静态定义与运行时状态组合成只读显示数据。
- 在真正发生状态或进度变化后广播刷新事件。

它不负责排版、创建 UMG 控件、设置文字颜色或决定 Widget 是否显示。

### 3.3 Quest 显示数据

新增两个不依赖 UMG 的只读结构体：

- `FQuestObjectiveDisplayData`：`ObjectiveID`、目标描述、当前数、目标数、完成标记。
- `FQuestDisplayData`：`QuestID`、标题、描述、`EQuestState`、目标显示数据数组。

这两个结构体是“给 UI 看的任务快照”，不是新的真相来源。HUD 和未来详细任务面板都只读取它们，因此两套 UI 不会各自复制任务规则。

### 3.4 `UGameHUDWidget`

仍然是 HUD 根控件，只负责组合已有的生命、体力、快捷栏和新的 Quest 任务栏。

它从 GameInstance 取得 `UDialogueQuestSubsystem`，再把 Subsystem 传给 Quest 子控件。角色类不应直接持有 Quest Map，也不应绑定 Quest 刷新事件。

### 3.5 `UQuestTrackerWidget` 与目标行 Widget

`UQuestTrackerWidget` 只负责显示一条当前追踪任务：

- 初始化时主动读取一次显示快照。
- 收到刷新事件后重新读取快照并刷新。
- 没有可显示任务时隐藏自身。
- 根据目标显示数据创建目标行。

每个目标行 Widget 只显示目标文字、`当前 / 目标` 和完成视觉状态。

这两个 Widget 不使用 Tick，不修改任务状态；重新绑定或销毁时需要解绑委托，避免重复刷新和悬挂回调。

## 4. 数据读取与刷新设计

### 4.1 任务定义从哪里来

在 `StartQuest` 类型的 `FDialogueEffect` 上增加一个可选的 `UQuestDefinition` 软引用。

对要显示在 HUD 中的任务，必须在 Effect 中配置该引用。`StartQuest` 成功执行时：

1. 加载该软引用。
2. 检查定义中的 `QuestID` 是否等于 `Effect.QuestID`。
3. 一致时写入 `LoadedQuestDefinitions` 缓存。

已有只测试规则状态的 `StartQuest` 测试可以不填该引用，仍然只验证任务是否进入 `Active`。但没有缓存到匹配定义的任务无法显示在 HUD 中；查询函数应输出配置警告，任务栏隐藏，不能凭空造出标题或目标文字。

### 4.2 只读查询函数

Subsystem 需要提供两类查询：

- 查询当前追踪任务的 `FQuestDisplayData`。
- 查询任务列表的 `FQuestDisplayData` 数组，供未来详细面板左侧列表使用。

显示数据的构造规则：任务定义中存在、但运行时尚未创建状态的目标，显示为
`0 / RequiredCount` 且未完成。这样玩家刚接到任务时就能看到全部目标，而不是只能看到已经推进过的目标。

### 4.3 刷新事件

Subsystem 发布 `OnQuestRuntimeChanged(QuestID)`。

事件只在任务状态或目标进度实际写入成功后广播：

- `StartQuest` 成功从 `NotStarted` 变为 `Active` 后广播。
- `AddObjectiveProgress` 成功写入进度后广播；若同时变成 `ReadyToTurnIn`，仍只广播一次。

输入非法、状态不允许、定义不存在、计数非法或其他没有写入的路径不广播。没有显示定义、但规则状态确实变了的 `StartQuest` 仍要广播；任务栏刷新后会因为缺少显示数据而隐藏。

事件只传 `QuestID`，不直接传整份 UI 数据。Widget 收到事件后重新调用只读查询函数，避免事件载荷成为第二份状态真相。

### 4.4 当前追踪任务规则

新增 `TrackedQuestID` 作为 Subsystem 的临时运行时状态。

一条任务成功从 `NotStarted` 变为 `Active` 时，它自动成为当前追踪任务。因此多任务同时进行时，任务栏显示最后成功接取的任务。任务变为 `ReadyToTurnIn` 后继续显示，直到未来的完成流程改变它。

未来详细面板可通过“任务列表查询”显示所有任务，并在单独设计后支持切换焦点；本阶段不实现该交互。

## 5. 事件流

```text
对话选项执行 Effect
  -> UDialogueQuestSubsystem 校验输入并写 QuestRuntimeMap
  -> 广播 OnQuestRuntimeChanged(QuestID)
  -> UQuestTrackerWidget 收到事件
  -> 调用只读查询函数取得 FQuestDisplayData
  -> 刷新任务标题、描述、状态和目标行
```

## 6. 小切片与自测顺序

每个切片都按“先写 RED -> 确认失败 -> 只写最小生产代码 -> 确认 PASS -> 跑相关旧测试”的顺序完成。完成一个切片就停下，不顺手扩展下一项。

### 切片 1：规则层输入边界

先写 `RequiredCount <= 0` 的 RED 测试：准备一个 `Active` 任务与已加载定义，定义中目标的 `RequiredCount` 分别为 `0` 和负数，再施加正数进度。

预期：

- 对应 `ObjectiveStates` 条目不存在。
- Quest 保持 `Active`。
- 不会变为 `ReadyToTurnIn`。

该测试在当前实现必然失败，因为当前代码在 `ObjectiveStates.FindOrAdd` 前没有验证
`RequiredCount`。

随后分别补以下尚未覆盖的 RED 测试：

- Quest 为 `NotStarted` 时不推进。
- Quest 为 `ReadyToTurnIn` 时不推进。
- 缺少 QuestDefinition 时不创建目标状态。
- QuestDefinition 中找不到 ObjectiveID 时不创建目标状态。
- `Effect.Count <= 0` 时不推进。

### 切片 2：任务定义缓存与显示快照

只处理正式运行时能找到 `UQuestDefinition` 的问题：为 StartQuest 配置定义软引用、验证
`QuestID`、写入缓存，然后提供显示快照查询。

Automation Test 应验证：标题和描述来自定义；未推进的目标显示 `0 / RequiredCount`；已推进目标显示运行时数量；任务状态来自运行时状态。

### 切片 3：Quest 任务栏 Widget

创建任务栏 C++ Widget 与目标行 C++ Widget，将任务栏作为 `UGameHUDWidget` 的子控件。

重点检查：首次初始化刷新、事件刷新、无可显示任务时隐藏、动态目标行数量正确、解绑委托正确。不要在本切片创建详细任务面板或输入映射。

### 切片 4：Editor 与 PIE 验证

在 Editor 中：

1. 创建任务栏及目标行的 Widget Blueprint，控件名与 `BindWidget` 字段一致。
2. 将任务栏嵌入 HUD 根 Widget。
3. 在测试对话的 StartQuest Effect 中配置同一条任务定义软引用。
4. PIE 接任务，检查标题、描述、初始 `0 / N` 目标。
5. 推进目标，检查 `当前 / 目标` 和完成状态刷新。
6. 完成所有必需目标，检查状态显示为 `ReadyToTurnIn`。

Automation Test 只能验证规则和显示快照；UMG 绑定名、控件可见性、布局、动态行是否真的显示，必须在 PIE 中人工验证。

## 7. 本阶段停止线

完成任务栏的可见与刷新闭环后停止。详细任务面板、快捷键、奖励、背包、存档、失败、限时和新的可选目标功能都留到后续独立设计。

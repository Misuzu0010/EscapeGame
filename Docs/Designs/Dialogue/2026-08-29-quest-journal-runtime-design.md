# Quest Journal 运行时设计

日期：2026-08-29
状态：设计已确认，等待按切片实现与 UE 验收。

## 1. 目标

为已经完成视觉设计的 `WBP_QuestJournal`、`WBP_QuestRow` 和 `WBP_QuestTracker` 接入最小运行时闭环：

```text
按 J 打开 Journal
-> 左栏显示已接取且未提交的任务
-> 单击任务行只预览右栏详情
-> 单击右栏“追踪任务”按钮才修改全局追踪任务
-> 任务没有变化时再次打开直接复用缓存
-> 任务变化时通过 Dirty 标记延迟或立即重建
```

本轮不实现任务交付、已完成任务页、任务距离计算、地图导航、奖励发放或存档映射。

## 2. 当前事实

- 任务运行时状态位于 `UDialogueQuestSubsystem::QuestRuntimeMap`，不在 Character 上。
- `UDialogueQuestSubsystem::GetQuestDisplayDataList()` 已返回 `FQuestDisplayData` 快照。
- `UQuestTrackerWidget` 已能显示全局 `TrackedGameplayTag` 对应任务，并监听 `OnQuestRuntimeChanged`。
- `UQuestJournalWidget` 与 `UQuestListRowWidget` 当前只有原生占位类。
- `AEscapeGameCharacter` 已声明 `QuestAction`，但 J 键绑定尚未完成。
- `AEscapeGamePlayerController` 已管理背包和对话 UI，可沿用其输入模式切换方式。
- WBP 视觉层已由开发者完成，本轮不重建 WidgetTree，不运行 Editor Builder 覆盖手工布局。

## 3. WBP 绑定契约

实现前由开发者在 Designer 中确认以下变量名和父类。

```text
WBP_QuestJournal -> UQuestJournalWidget
  VerticalBox_QuestList
  QuestTrackWidget

WBP_QuestRow -> UQuestListRowWidget
  Button_SelectQuest
  Text_QuestTitle
  Text_QuestDistance
  Text_QuestStatus

WBP_QuestTracker -> UQuestTrackerWidget
  现有标题、描述、状态、目标列表保持不变
  Image_FoldRow
  Button_TrackQuest（透明按钮，覆盖在 FoldRow 上）
```

`Button_TrackQuest` 在 HUD 模式中隐藏，在 Journal 预览模式中显示。`Image_FoldRow` 始终保留，避免改变已有视觉。

## 4. 职责划分

### 4.1 UDialogueQuestSubsystem

它是任务状态和全局追踪状态的唯一真相来源。

负责：

- 返回任务显示快照；
- 校验并修改 `TrackedGameplayTag`；
- 任务运行时变化时广播 `OnQuestRuntimeChanged`；
- 全局追踪任务改变时广播 `OnTrackedQuestChanged`。

不负责：

- 创建 Widget；
- 保存 Journal 当前选中行；
- 计算 UI 布局；
- 计算任务距离。

### 4.2 UQuestJournalWidget

它是 Journal 的 UI 协调者，保存：

```cpp
TWeakObjectPtr<UDialogueQuestSubsystem> QuestSubsystem;
TArray<FQuestDisplayData> CachedQuestList;
FGameplayTag SelectedQuestID;
bool bQuestListDirty = true;
bool bIsJournalVisible = false;
```

负责：

- 过滤、排序和缓存任务显示快照；
- 动态创建 `WBP_QuestRow`；
- 维护当前预览选择；
- 把选中快照传给右栏 Tracker；
- 响应右栏追踪请求；
- Journal 关闭时只标脏，不重建隐藏 UI。

它不直接读取 `QuestRuntimeMap`。

### 4.3 UQuestListRowWidget

只负责显示一条任务：

- 缓存自身 `QuestID`；
- 显示标题、状态和距离占位；
- 更新选中视觉；
- 点击后广播 `QuestID`。

Row 不持有 Subsystem，不修改任务状态。

### 4.4 UQuestTrackerWidget

支持两种驱动方式：

```text
HUD 模式
  InitializeQuestTracker(Subsystem)
  自动查询全局追踪任务并监听任务变化
  隐藏 Button_TrackQuest

Journal 预览模式
  InitializeJournalPreview()
  DisplayQuestData(DisplayData)
  不绑定 Subsystem，不修改全局追踪
  显示 Button_TrackQuest
```

Tracker 的追踪按钮只广播 `OnTrackQuestRequested`；由 Journal 使用 `SelectedQuestID` 处理实际请求。

### 4.5 AEscapeGamePlayerController

负责：

- 缓存唯一的 `QuestJournalWidgetInstance`；
- 首次创建、加入 Viewport 和初始化；
- 打开/关闭 Journal；
- 切换输入模式、鼠标、移动和视角锁定。

不负责查询任务或创建 QuestRow。

### 4.6 AEscapeGameCharacter

只负责把 `QuestAction` 输入转发给 PlayerController，不查询任务、不传递 Character 指针给 Journal。

## 5. 列表查询、过滤与排序

Journal 调用 `GetQuestDisplayDataList()`，只保留：

```text
EQuestState::Active
EQuestState::ReadyToTurnIn
```

排序规则：

```text
ReadyToTurnIn 优先
Active 其次
同状态按 QuestTitle 升序
```

以下状态不在本轮 Journal 中显示：

```text
NotStarted
Completed
RewardClaimed
Failed
```

已提交任务只保留未来查询/分页扩展边界，本轮不创建空接口或假数据。

## 6. 缓存与 Dirty 刷新

首次打开：

```text
CreateWidget
-> AddToViewport
-> InitializeQuestJournal
-> ShowQuestJournal
-> RefreshQuestJournal
-> bQuestListDirty = false
```

关闭期间任务变化：

```text
OnQuestRuntimeChanged
-> bQuestListDirty = true
-> 不重建隐藏 UI
```

打开期间任务变化：

```text
OnQuestRuntimeChanged
-> bQuestListDirty = true
-> RefreshQuestJournal
-> bQuestListDirty = false
```

再次打开：

```text
bQuestListDirty == false
-> 直接显示已缓存控件

bQuestListDirty == true
-> 完整重建一次
```

不通过比较两个数组判断变化；Subsystem 事件就是脏标记来源。

## 7. Widget 生命周期

Journal 第一次创建后始终保留在 Viewport：

```text
打开：SetVisibility(Visible)
关闭：SetVisibility(Collapsed)
```

正常关闭不调用 `RemoveFromParent()`，原因是：

- 保留动态 QuestRow 和缓存；
- 保留 Subsystem 委托绑定；
- 关闭期间仍能收到任务变化并设置 Dirty；
- 避免反复触发 Slate 构建/拆除生命周期。

只有 Widget 真正销毁时才在 `NativeDestruct()` 中解绑 Subsystem 和 Tracker 委托。

PlayerController 必须使用 `UPROPERTY()` / `TObjectPtr` 保存实例，确保 GC 能识别引用。

## 8. 选择与右栏预览

点击 Row：

```text
OnQuestSelected(QuestID)
-> Journal 验证 QuestID 存在于 CachedQuestList
-> 更新 SelectedQuestID
-> 更新旧行/新行选中视觉
-> QuestTrackWidget.DisplayQuestData(DisplayData)
```

重建列表后的选择恢复规则：

```text
旧 SelectedQuestID 仍存在 -> 保留
否则全局追踪任务仍在列表 -> 选择全局追踪任务
否则列表非空 -> 选择第一项
否则 -> 清空选择和右栏
```

单击 Row 只预览，不改变 `TrackedGameplayTag`。

## 9. 全局追踪任务

点击 Journal 右栏的 `Button_TrackQuest`：

```text
Tracker.OnTrackQuestRequested
-> Journal.HandleTrackQuestRequested
-> Subsystem.SetTrackedQuest(SelectedQuestID)
```

`SetTrackedQuest` 必须验证：

- QuestID 有效；
- 运行时任务存在；
- 状态为 Active 或 ReadyToTurnIn；
- 对应显示快照能够成功组装。

成功时更新 `TrackedGameplayTag` 并广播 `OnTrackedQuestChanged(QuestID)`。重复追踪同一任务返回成功，但不重复广播。

该函数属于任务规则层，必须由开发者亲自实现；Agent 只实现调用它的 UI 胶水。

## 10. QuestRow 显示

`SetQuestData` 使用 `FQuestDisplayData`，不得退化为 `TArray<TPair<FText, float>>`，因为 Pair 会丢失 QuestID、状态、描述和目标数据。

状态文本：

```text
Active -> 进行中
ReadyToTurnIn -> 可提交
```

距离功能只预留：

```text
Text_QuestDistance = “--”
```

本轮不增加距离字段、不查找目标 Actor、不使用 Tick。

## 11. 空状态与错误处理

以下依赖缺失时输出包含控件/类名的 Warning，并中止本轮刷新：

- QuestSubsystem；
- VerticalBox_QuestList；
- QuestRowClass；
- QuestTrackWidget；
- QuestRow 创建失败；
- 选择的 QuestID 不在缓存中。

任务列表为空时：

- 清空 `VerticalBox_QuestList`；
- 清空 `SelectedQuestID`；
- 清空右栏显示；
- 禁用 Journal 的追踪请求。

初始化前先解绑旧 Subsystem，避免重复初始化造成多次回调。

## 12. 验收标准

1. 首次按 J 创建 Journal，左栏显示 Active/ReadyToTurnIn 任务。
2. ReadyToTurnIn 排在 Active 前，同状态标题排序稳定。
3. 单击 Row 只改变右栏预览，不改变 HUD Tracker。
4. 点击右栏追踪按钮后，HUD Tracker 切换到所选任务。
5. 关闭后无任务变化，再打开不重建列表。
6. 关闭期间任务变化只设 Dirty，再打开时重建一次。
7. 打开期间任务变化立即刷新一次。
8. 空任务列表不会访问数组首项，不产生空指针错误。
9. 距离显示为 `--`，没有 Tick 距离计算。
10. 关闭 Journal 恢复游戏输入，Widget 实例和缓存仍保留。

## 13. 分工边界

开发者必须亲自实现的非胶水代码：

- `UDialogueQuestSubsystem::SetTrackedQuest` 的校验、状态提交与广播；
- 对应的最小规则测试；
- 未来任务提交、已完成任务查询、距离目标解析等业务规则。

Agent 可以实现的胶水代码：

- Journal/Row/Tracker 的 BindWidget、委托、缓存、Dirty、过滤、排序和动态创建；
- PlayerController 的 Widget 生命周期与输入模式；
- Character 的 J 键转发；
- 诊断日志和 UI 合约测试；
- 中文设计意图注释。

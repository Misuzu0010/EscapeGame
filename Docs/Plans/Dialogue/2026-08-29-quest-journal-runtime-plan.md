# Quest Journal Runtime Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 为现有 Quest Journal WBP 接入缓存、Dirty 刷新、任务行选择、右栏预览和 J 键菜单生命周期，并由开发者补齐全局追踪任务规则。

**Architecture:** `UDialogueQuestSubsystem` 保持任务真相；`UQuestJournalWidget` 协调 UI 快照、动态行和选择；`UQuestListRowWidget` 只显示并广播 QuestID；`UQuestTrackerWidget` 分为 HUD 自动模式与 Journal 手动预览模式；PlayerController 缓存并以 Visible/Collapsed 管理 Journal。

**Tech Stack:** Unreal Engine 5.7、C++、UMG、Enhanced Input、Gameplay Tags、动态多播委托。

---

## 文件职责

```text
Dialogue/DialogueQuestSubsystem.h/.cpp
  开发者实现 SetTrackedQuest 与 OnTrackedQuestChanged。

UI/QuestListRowWidget.h/.cpp
  Agent 实现单行显示、选择状态和点击广播。

UI/QuestTrackerWidget.h/.cpp
  Agent 增加 Journal 预览入口和追踪按钮请求委托。

UI/QuestJournalWidget.h/.cpp
  Agent 实现缓存、Dirty、过滤、排序、动态列表与右栏协调。

Character/EscapeGamePlayerController.h/.cpp
  Agent 实现 Journal 实例缓存、Visible/Collapsed 和输入模式。

Character/EscapeGameCharacter.h/.cpp
  Agent 接入 QuestAction 到 PlayerController。

Content/UI/Quest/QuestJournal/WBP_QuestJournal.uasset
Content/UI/Quest/QuestJournal/WBP_QuestRow.uasset
Content/UI/Quest/QuestTrack/WBP_QuestTracker.uasset
  开发者按 spec 确认父类、BindWidget 名称和透明追踪按钮。
```

### Task 1：开发者实现全局追踪任务规则

**Files:**
- Modify: `Dialogue/DialogueQuestSubsystem.h`
- Modify: `Dialogue/DialogueQuestSubsystem.cpp`
- Modify: `Tests/DialogueQuestSubsystemTest.cpp`

- [ ] **Step 1：确认独立追踪变化委托并声明规则 API**

Agent 已完成 `FOnTrackedQuestChanged` 与 `OnTrackedQuestChanged` 的事件结构。开发者在头文件补充规则 API：

```cpp
UFUNCTION(BlueprintCallable, Category="Quest")
bool SetTrackedQuest(FGameplayTag QuestID);
```

- [ ] **Step 2：写最小规则测试**

覆盖：Active 成功、ReadyToTurnIn 成功、无效 ID 失败、任务不存在失败、Completed 失败、重复设置不重复广播。

- [ ] **Step 3：实现规则**

按顺序验证 QuestID、`QuestRuntimeMap.Find`、允许状态、`BuildQuestDisplayData`；验证全部通过后再提交 `TrackedGameplayTag`，改变时广播一次。

- [ ] **Step 4：由开发者运行 Quest Automation Test**

预期：新增 `SetTrackedQuest` 测试和既有 Dialogue/Quest 测试全部通过。

### Task 2：Agent 实现 QuestRow UI 胶水

**Files:**
- Modify: `UI/QuestListRowWidget.h`
- Modify: `UI/QuestListRowWidget.cpp`

- [ ] **Step 1：声明 BindWidget 和选择委托**

绑定 `Button_SelectQuest`、`Text_QuestTitle`、`Text_QuestDistance`、`Text_QuestStatus`，缓存 QuestID，暴露 `SetQuestData`、`SetSelected` 与 `OnQuestSelected`。

- [ ] **Step 2：在 NativeOnInitialized 绑定按钮一次**

按钮缺失时输出明确 Warning；点击时验证缓存 QuestID 后广播。

- [ ] **Step 3：实现显示映射**

Active 显示“进行中”，ReadyToTurnIn 显示“可提交”，距离显示 `--`；选中状态通过 BlueprintImplementableEvent 通知 WBP 更新视觉，避免 C++ 猜测美术 Brush。

### Task 3：Agent 扩展 Tracker 为 Journal 预览模式

**Files:**
- Modify: `UI/QuestTrackerWidget.h`
- Modify: `UI/QuestTrackerWidget.cpp`

- [ ] **Step 1：绑定 Button_TrackQuest 并声明请求委托**

Tracker 只广播无参数请求，不直接操作 Subsystem。

- [ ] **Step 2：增加 InitializeJournalPreview、DisplayQuestData、ClearDisplayedQuest**

Journal 模式不绑定 Subsystem；HUD 模式保持现有行为。按钮在 HUD 模式隐藏，在 Journal 模式显示。

- [ ] **Step 3：复用现有 ApplyQuestDisplayData**

不复制标题、描述、状态或目标行逻辑。

### Task 4：Agent 实现 Journal 缓存与动态列表

**Files:**
- Modify: `UI/QuestJournalWidget.h`
- Modify: `UI/QuestJournalWidget.cpp`

- [ ] **Step 1：声明依赖、缓存和生命周期 API**

绑定 `VerticalBox_QuestList` 和 `QuestTrackWidget`；暴露 `InitializeQuestJournal`、`ShowQuestJournal`、`HideQuestJournal`；配置 `QuestRowClass`。

- [ ] **Step 2：实现 RefreshQuestJournal**

从 Subsystem 查询快照，过滤 Active/ReadyToTurnIn，按状态与标题排序，清空并动态创建 Row，保存缓存并清除 Dirty。

- [ ] **Step 3：实现选择恢复和右栏预览**

优先保留旧选择，其次选全局追踪任务，最后选第一项；空列表清空右栏。

- [ ] **Step 4：实现任务事件与 Dirty**

打开时事件立即刷新；关闭时事件只设置 Dirty；`NativeDestruct` 解绑所有外部委托。

- [ ] **Step 5：预留开发者 SetTrackedQuest 接入点**

在 Task 1 尚未完成时，`HandleTrackQuestRequested` 只通过 `OnTrackQuestRequested(SelectedQuestID)` 发出类型明确的 UI 请求，禁止直接写 `TrackedGameplayTag`。开发者完成 `SetTrackedQuest` 后，把该请求接到公开规则入口；最终可以收口为 Journal 直接调用该 API。

### Task 5：Agent 实现 PlayerController 菜单生命周期

**Files:**
- Modify: `Character/EscapeGamePlayerController.h`
- Modify: `Character/EscapeGamePlayerController.cpp`

- [ ] **Step 1：声明 QuestJournalClass 和缓存实例**

使用 `TSubclassOf<UQuestJournalWidget>` 与 `UPROPERTY() TObjectPtr<UQuestJournalWidget>`。

- [ ] **Step 2：实现 ToggleQuestJournalUI**

首次创建后立即 AddToViewport 并初始化；后续只在 Visible/Collapsed 之间切换。

- [ ] **Step 3：切换输入模式**

打开时 GameAndUI、显示鼠标、禁止移动/视角；关闭时恢复 GameOnly、隐藏鼠标、恢复输入。

### Task 6：Agent 接入 J 键转发

**Files:**
- Modify: `Character/EscapeGameCharacter.h`
- Modify: `Character/EscapeGameCharacter.cpp`

- [ ] **Step 1：增加输入处理函数**

处理函数只取得 `AEscapeGamePlayerController` 并调用 `ToggleQuestJournalUI`。

- [ ] **Step 2：绑定 QuestAction Started**

只有 QuestAction、EnhancedInputComponent 和 Controller 有效时执行；失败路径输出清晰日志。

### Task 7：开发者完成 WBP 契约配置

**Files:**
- Modify in Unreal Editor: `Content/UI/Quest/QuestJournal/WBP_QuestJournal.uasset`
- Modify in Unreal Editor: `Content/UI/Quest/QuestJournal/WBP_QuestRow.uasset`
- Modify in Unreal Editor: `Content/UI/Quest/QuestTrack/WBP_QuestTracker.uasset`

- [ ] **Step 1：设置原生父类与变量名**

严格使用 spec 第 3 节的父类和控件名，并确保全部 BindWidget 控件勾选 Is Variable。

- [ ] **Step 2：配置 Class Defaults**

`WBP_QuestJournal.QuestRowClass = WBP_QuestRow`。

- [ ] **Step 3：配置 PlayerController 和 Character 蓝图**

`QuestJournalClass = WBP_QuestJournal`，`QuestAction = IA_Quest`，并确认 IMC 中 J 键映射存在。

### Task 8：联合验收

- [ ] **Step 1：开发者关闭 UE 后冷编译 Editor Target**

预期：无 UHT、链接或 Widget BindWidget 类型错误。

- [ ] **Step 2：运行 Quest 规则测试**

预期：Task 1 新测试与既有 Quest 测试通过。

- [ ] **Step 3：执行 PIE 验收**

逐项验证 spec 第 12 节十条验收标准，并记录第一条完整错误；不得把未执行项写成已通过。

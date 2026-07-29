# UE Automation Test 速查表（Dialogue / Quest）

最后更新：2026-07-10

本表服务当前 EscapeGame 的 Dialogue / Quest 逻辑切片。目标是让你在写
`StartQuest`、`QuestStateIs`、`AddObjectiveProgress` 等规则时，能先写出一个真正会失败的
Automation Test，再写最小实现。

它不替代地图、蓝图和 UMG 的手动验证；最后一节专门说明两者边界。

事实来源：

- 当前测试：`Tests/DialogueQuestSubsystemTest.cpp`
- 被测逻辑：`Dialogue/DialogueQuestSubsystem.cpp`
- 已注册 Native Tag：`Core/EscapeGameplayTags.h/.cpp`
- 经验记录：`Docs/DevelopmentLogs/2026-06-29.md`、`2026-07-02.md`

## 1. 先判断：这个逻辑适合 Automation Test 吗？

| 要验证的结果 | 优先方式 | 原因 |
|---|---|---|
| `TMap` / `TSet` / 状态枚举是否正确变化 | Automation Test | 不依赖地图和资产布局，失败定位直接 |
| `SelectOption` 是否跳到下一个 NodeID | Automation Test | 纯 Subsystem 规则 |
| 条件不满足时选项是否被过滤 | Automation Test | 可用最小数据构造反例 |
| Widget 是否被创建、按钮是否看得见 | 地图 / PIE 手动验证 | 依赖 WBP 父类、绑定、布局、可见性 |
| NPC Sweep 是否命中、E 键是否触发 | 地图 / PIE 手动验证 | 依赖输入、碰撞和场景对象 |
| 动态选项在 VerticalBox 中尺寸是否正确 | 地图 / PIE 手动验证 | 逻辑测试无法检查 UMG 布局 |

简化判断：**如果预期结果可以只读 Subsystem 的字段或函数返回值，就先写 Automation Test。**

## 2. 一个有效 RED 测试的标准

RED 不只是“当前测试失败”，而是“旧实现不可能靠巧合通过”。

| 检查项 | 有效写法 | 常见假绿 |
|---|---|---|
| 测到当前缺口 | 断言新功能唯一会改变的状态 | 只断言旧逻辑本来就保证的结果 |
| 有明确输入 | 构造 `FDialogueEffect` / 节点 / 选项 | 依赖已有不透明资产状态 |
| 有可观察输出 | 查 Map、状态、返回值或会话字段 | 只检查没有崩溃 |
| 能定位失败原因 | 断言文字写明哪个状态应变化 | 一个模糊的 `TestTrue` 覆盖全部流程 |

已发生过的假绿例子：只测试“`GlobalFlagIs` 满足时选项显示”。旧的“无条件返回所有选项”
也会通过。正确 RED 应测试“条件不满足时选项隐藏”，这样旧实现必然失败。

## 3. 当前测试文件与命名

文件：`Tests/DialogueQuestSubsystemTest.cpp`

测试宏：

```cpp
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FDialogueQuestSubsystemExampleTest,
    "EscapeGame.Dialogue.Example",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)
```

实现签名：

```cpp
bool FDialogueQuestSubsystemExampleTest::RunTest(const FString& Parameters)
{
    // Arrange
    // Act
    // Assert
    return true;
}
```

命名规则建议：

```text
EscapeGame.Dialogue.<被测函数>.<可观察行为>
```

例如：

```text
EscapeGame.Dialogue.ApplyEffect.StartQuest.CreatesActiveRuntimeState
EscapeGame.Dialogue.SelectOption.AppliesStartQuestEffect
```

名称描述行为，不描述实现细节。`CreatesActiveRuntimeState` 比 `FindOrAddWorks` 更稳定，
因为以后内部可以从 `FindOrAdd` 换成其他实现，而功能要求不变。

## 4. Arrange / Act / Assert（AAA）

### Arrange：只准备最小前置条件

```cpp
UGameInstance* GameInstance = NewObject<UGameInstance>();
TestNotNull(TEXT("GameInstance can be created"), GameInstance);

UDialogueQuestSubsystem* Subsystem =
    NewObject<UDialogueQuestSubsystem>(GameInstance);
TestNotNull(TEXT("Subsystem can be created"), Subsystem);

FDialogueEffect Effect;
Effect.EffectType = EDialogueEffectType::StartQuest;
Effect.QuestID = EscapeGameplayTags::Quest_NPC01_FindTestKey;
```

不要为了测试 `ApplyEffect(StartQuest)` 而构造 NPC、Widget、DialogueDefinition 或地图。
它们不影响该函数写入 `QuestRuntimeMap`，增加它们只会使失败原因变多。

### Act：每个测试只做一个核心动作

```cpp
Subsystem->ApplyEffect(Effect);
```

若测试的目标是“选项执行 Effect 的接线”，Act 才应改为：

```cpp
const bool bSelected = Subsystem->SelectOption(OptionID);
```

不要在同一个测试中同时测 `ApplyEffect`、条件筛选、关闭对话和节点跳转；失败时会无法判断
是哪一层出了问题。

### Assert：断言对外可观察的状态

```cpp
const FQuestRuntimeState* QuestState =
    Subsystem->QuestRuntimeMap.Find(Effect.QuestID);
TestNotNull(TEXT("StartQuest creates a quest runtime state"), QuestState);

if (QuestState)
{
    TestEqual(
        TEXT("StartQuest sets quest state to Active"),
        QuestState->QuestState,
        EQuestState::Active);
    TestEqual(
        TEXT("Runtime state records its QuestID"),
        QuestState->QuestID,
        Effect.QuestID);
}
```

先 `TestNotNull`，再用 `if (QuestState)` 保护指针解引用；测试失败后继续执行不应造成崩溃。

## 5. `UGameInstanceSubsystem` 的最小测试环境

`UDialogueQuestSubsystem` 继承 `UGameInstanceSubsystem`，因此不能无 Outer 创建：

```cpp
NewObject<UDialogueQuestSubsystem>(); // 错误
```

正确方式：

```cpp
UGameInstance* GameInstance = NewObject<UGameInstance>();
UDialogueQuestSubsystem* Subsystem =
    NewObject<UDialogueQuestSubsystem>(GameInstance);
```

否则会出现类似错误：

```text
Object None of class /Script/EscapeGame.DialogueQuestSubsystem
with ClassWithin of /Script/Engine.GameInstance was created in invalid Outer
```

原因不是测试宏，而是 UE 对 `UGameInstanceSubsystem` 的 Outer 要求。Outer 表示对象归属和
生命周期关系；这里 Subsystem 的合法归属就是 `UGameInstance`。

## 6. Native GameplayTag：测试中不要临时请求未注册 Tag

当前测试应包含：

```cpp
#include "Core/EscapeGameplayTags.h"
```

并使用已经在 `EscapeGameplayTags` 中声明、定义的 Tag：

```cpp
EscapeGameplayTags::Quest_NPC01_FindTestKey
EscapeGameplayTags::Dialogue_NPC01_QuestTest
EscapeGameplayTags::Dialogue_Node_NPC01_QuestOffer
EscapeGameplayTags::Dialogue_Node_NPC01_QuestAccepted
EscapeGameplayTags::Dialogue_Option_NPC01_AcceptQuest
```

不要写：

```cpp
FGameplayTag::RequestGameplayTag(TEXT("Quest.Test.Temp"));
```

除非这个 Tag 已在项目中注册。未注册 Tag 会导致测试依赖编辑器 Tag 配置或直接失败，
从而把“业务逻辑失败”和“测试数据无效”混在一起。

## 7. 当前常用断言

| API | 用来验证 | 注意 |
|---|---|---|
| `TestTrue(Message, Value)` | true 结果，例如 `SelectOption` 成功 | 不要用它代替精确状态断言 |
| `TestFalse(Message, Value)` | false 结果，例如会话已关闭 | 适合开关或否定条件 |
| `TestEqual(Message, Actual, Expected)` | Tag、枚举、数值等精确相等 | 信息文字应说明期望状态 |
| `TestNotNull(Message, Pointer)` | Map 查到的结构体指针、NewObject 结果 | 后续仍用 `if (Pointer)` 保护 |

常用模式：

```cpp
const FDialogueRuntimeState* State =
    Subsystem->DialogueRuntimeMap.Find(DialogueID);
TestNotNull(TEXT("Dialogue state exists"), State);

if (State)
{
    TestTrue(TEXT("Selected option is recorded"), State->VisitedOptionIDs.Contains(OptionID));
}
```

## 8. `StartQuest` 的测试拆分

下一切片至少拆成以下三条测试，而不是写成一个大测试。

### 8.1 直接效果：创建 Active 状态

测试名：

```text
EscapeGame.Dialogue.ApplyEffect.StartQuest.CreatesActiveRuntimeState
```

验证：`ApplyEffect(StartQuest)` 后，`QuestRuntimeMap` 中存在 QuestID，且：

```cpp
QuestState->QuestID == Effect.QuestID
QuestState->QuestState == EQuestState::Active
```

它是最关键的 RED：当前 `ApplyEffect` 只支持 `SetGlobalFlag` 和 `CloseDialogue`，
StartQuest 会走“不支持的效果类型”分支，因此 Map 不会出现对应记录。

### 8.2 更新已有 NotStarted 记录

测试名：

```text
EscapeGame.Dialogue.ApplyEffect.StartQuest.ActivatesExistingNotStartedState
```

Arrange 时先写：

```cpp
FQuestRuntimeState& ExistingState =
    Subsystem->QuestRuntimeMap.FindOrAdd(QuestID);
ExistingState.QuestID = QuestID;
ExistingState.QuestState = EQuestState::NotStarted;
```

验证 `ApplyEffect` 后同一条记录为 `Active`。若本轮决定保留已存在的
`ObjectiveStates`，还应放一个目标状态并断言它仍存在。这能防止实现用“整体替换默认结构体”
意外清空未来进度。

### 8.3 选项到效果的接线

测试名：

```text
EscapeGame.Dialogue.SelectOption.AppliesStartQuestEffect
```

Arrange：构造一个带 `StartQuest` Effect 的 `AcceptQuest` 选项，设置
`NextNodeID = Dialogue_Node_NPC01_QuestAccepted`，并像当前 SelectOption 测试一样写入：

```cpp
Subsystem->LoadedDialogueDefinitions.Add(DialogueID, Dialogue);
Subsystem->bConversationOpen = true;
Subsystem->ActiveSession.bIsActive = true;
Subsystem->ActiveSession.DialogueID = DialogueID;
Subsystem->ActiveSession.CurrentNodeID = RootNodeID;
```

验证三件事：

```text
SelectOption 返回 true
QuestRuntimeMap 中的任务状态为 Active
ActiveSession.CurrentNodeID 跳到 QuestAccepted
```

这条测试不代替 8.1；它只证明 `SelectOption -> Option.Effects -> ApplyEffect` 这条接线没有断。

## 9. 常见失败与假结果

| 现象 | 优先检查 | 根因 |
|---|---|---|
| 测试逻辑正确却仍显示旧日志 | 是否已重新编译 C++ | Editor 仍在运行旧二进制 |
| Subsystem 创建就失败 | `NewObject` 的 Outer | 没有传 `UGameInstance` |
| Tag 不合法或断言不稳定 | Tag 来源 | 使用了未注册 `RequestGameplayTag` |
| 只写正向路径仍然通过 | RED 设计 | 旧实现本来就能返回该结果 |
| 断言后测试崩溃 | 指针保护 | `TestNotNull` 后直接解引用空指针 |
| 一个测试失败难定位 | 测试范围 | 同时测多个独立职责 |

## 10. Automation Test 之后仍要做的地图验证

Automation Test 通过，证明的是规则层；它不能证明编辑器资产和 UI 表现正确。

`StartQuest` 规则测试通过后，最小地图验证为：

```text
DA_Dialogue_NPC01_QuestTest 的 AcceptQuest 选项配置 StartQuest
  -> Effect.QuestID = Quest.NPC01.FindTestKey
  -> NextNodeID = Dialogue.Node.NPC01.QuestAccepted

PIE 中与 BP_NPC01 交互
  -> 打开 WBP_Dialogue
  -> 点击“接受任务”选项
  -> 文本跳到 QuestAccepted 节点
```

本轮不要求任务 UI、奖励、背包、存档或目标进度。若需要确认任务状态，可使用临时
`UE_LOG` 或在下一切片通过 `QuestStateIs` 条件反向验证，不要为了“看见任务”提前实现完整 UI。

## 11. 每次测试切片的清单

```text
1. 用一句话写出唯一的可观察状态变化。
2. 列出最小 Arrange 数据，去掉地图、NPC、Widget 等无关对象。
3. 写 RED 断言，并确认旧实现无法通过。
4. 编译后运行该单条测试，确认先 FAIL。
5. 只改被测职责的最小代码。
6. 重新编译并运行该单条测试，确认 PASS。
7. 运行相关旧测试，检查回归。
8. 若涉及 DataAsset、输入、碰撞或 UMG，再做地图 / PIE 验证。
9. 把失败原因、修正和结果写入当天开发日志。
```

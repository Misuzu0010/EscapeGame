# Dialogue / Quest API 速查表

最后更新：2026-07-10

这是一份为当前 Dialogue / Quest 系统准备的“写功能时查什么 API”手册，
不是泛用 C++ 或 UE API 全集。先在“任务索引”中找正在做的事情，再查看对应
API 的调用形式、返回值和边界条件。

事实来源：

- 项目接口声明：`Dialogue/DialogueQuestSubsystem.h`
- 当前使用方式：`Dialogue/DialogueQuestSubsystem.cpp`
- 运行时数据结构：`Dialogue/EscapeDialogueTypes.h`
- 自动化测试范式：`Tests/DialogueQuestSubsystemTest.cpp`

## 1. 任务索引

| 我想做什么 | 先看哪节 | 主要 API |
|---|---|---|
| 按 GameplayTag 创建或更新运行时记录 | 2.1 | `TMap::FindOrAdd`、`FGameplayTag::IsValid` |
| 只读取已有运行时记录 | 2.2 | `TMap::Find` |
| 添加或查找对话选项 | 3 | `TArray::Add`、`TArray::FindByPredicate` |
| 记录节点或选项是否出现过 | 4 | `TSet::Add`、`TSet::Contains` |
| 判断 Actor、Component、DataAsset 能否使用 | 5 | `IsValid`、`TSoftObjectPtr::LoadSynchronous` |
| 从场景对象取得对话子系统 | 6 | `GetGameInstance`、`GetSubsystem` |
| 通知 UI 对话状态已变化 | 7 | 动态多播委托 `Broadcast` |
| 为子系统逻辑写 Automation Test | 8 | `NewObject`、`TestTrue`、`TestEqual` |
| 选择选项、跳转节点或执行效果 | 9 | `GetCurrentNode`、`SelectOption`、`ApplyEffect` |
| 实现下一步 `StartQuest` | 10 | `FDialogueEffect`、`QuestRuntimeMap` |

## 2. `TMap`：按 ID 管理运行时状态

Dialogue 系统用 `FGameplayTag` 作为稳定 Key，用结构体作为会变化的 Value：

```cpp
TMap<FGameplayTag, FQuestRuntimeState> QuestRuntimeMap;
TMap<FGameplayTag, FDialogueRuntimeState> DialogueRuntimeMap;
TMap<FGameplayTag, FGlobalFlagState> GlobalFlagMap;
```

### 2.1 创建或更新：`FindOrAdd`

当记录不存在时允许创建，随后立刻要写入时使用：

```cpp
FQuestRuntimeState& QuestState = QuestRuntimeMap.FindOrAdd(QuestID);
QuestState.QuestID = QuestID;
QuestState.QuestState = EQuestState::Active;
```

常用签名形式：

```cpp
ValueType& TMap<KeyType, ValueType>::FindOrAdd(const KeyType& Key);
```

- 返回已有 Value 的引用；Key 不存在时，先默认构造 Value 再返回引用。
- Key 缺失时会修改 Map。
- 调用前先验证 `QuestID.IsValid()`，不要让无效 Tag 成为运行时记录。
- 项目例子：`StartConversation` 用它写入 `DialogueRuntimeMap[DialogueID]`。

### 2.2 只读查询：`Find`

条件判断和查询已有状态时使用。它不会插入缺失 Key：

```cpp
const FQuestRuntimeState* QuestState = QuestRuntimeMap.Find(QuestID);
if (!QuestState)
{
    return false;
}

return QuestState->QuestState == EQuestState::Active;
```

常用签名形式：

```cpp
ValueType* TMap<KeyType, ValueType>::Find(const KeyType& Key);
const ValueType* TMap<KeyType, ValueType>::Find(const KeyType& Key) const;
```

- Key 不存在时返回 `nullptr`，访问 `->` 前必须检查。
- `EvaluateCondition` 应优先使用它；缺少任务记录通常代表条件不满足，不能因为查询而创建记录。
- 不要跨 Map 的 `Add` / `Remove` 等可能重分配操作长期保存返回的指针或引用；变更后重新 `Find`。

### 2.3 `operator[]`：可用但不优先

```cpp
QuestRuntimeMap[QuestID].QuestState = EQuestState::Active;
```

它同样会在 Key 不存在时创建记录。虽然更短，但 `FindOrAdd` 更清楚地表达了
“可能创建”，也方便保留一个具名引用；本系统的运行时写入优先使用 `FindOrAdd`。

## 3. `TArray`：有顺序的节点、选项和效果

当顺序重要时使用 `TArray`：节点的资产顺序、UI 选项顺序，以及一个选项中
Effects 的执行顺序。

### 追加元素：`Add`

```cpp
CurrentNode.Options.Add(NewOption);
AvailableOptions.Add(Option);
```

常用调用形式：

```cpp
int32 Index = Array.Add(Value);
```

- 在数组尾部追加元素，并返回新元素的 Index。
- `GetAvailableOptions` 遍历 `CurrentNode.Options`，只把所有条件通过的 `Option` 加入新数组。

### 按规则查找：`FindByPredicate`

```cpp
const FDialogueOption* SelectedOption = CurrentNode.Options.FindByPredicate(
    [OptionID](const FDialogueOption& Option)
    {
        return Option.OptionID == OptionID;
    });
```

常用签名形式：

```cpp
ElementType* TArray<ElementType>::FindByPredicate(Predicate Pred);
const ElementType* TArray<ElementType>::FindByPredicate(Predicate Pred) const;
```

- 返回第一个匹配元素的指针；没有匹配项时返回 `nullptr`。
- 上例的 Lambda 含义是“找 OptionID 等于玩家点击 ID 的选项”。
- 保留返回指针时不要修改同一个数组；`Add`、`Remove` 等可能使该指针失效。
- 项目例子：`SelectOption` 用它在当前节点查找玩家选中的选项。

## 4. `TSet`：无重复的历史记录

当数据只关心“是否出现过”而不关心顺序时使用 `TSet<FGameplayTag>`：

```cpp
RuntimeState.SeenNodeIDs.Add(NodeID);
RuntimeState.VisitedOptionIDs.Add(OptionID);

const bool bHasSeen = RuntimeState.SeenNodeIDs.Contains(NodeID);
```

常用调用形式：

```cpp
Set.Add(Value);
bool bExists = Set.Contains(Value);
```

- 重复 `Add` 同一个 Tag 不会生成重复元素。
- `DialogueNodeSeen` 应使用 `Contains`，不要把它改成遍历 `TArray` 的手写循环。
- 当前用途：`SeenNodeIDs`、`VisitedOptionIDs`、`BranchFlags` 和任务目标的 `SourceIDs`。

## 5. Tag 与 UObject 有效性

### `FGameplayTag::IsValid`

```cpp
if (!Effect.QuestID.IsValid())
{
    UE_LOG(LogTemp, Error, TEXT("StartQuest failed: QuestID is invalid."));
    return;
}
```

```cpp
bool FGameplayTag::IsValid() const;
```

在 Tag 成为 Map Key、节点 ID、选项 ID 或资产 ID 前调用。Tag 只负责“定位哪条记录”，
不等于进度本身。

### `IsValid(UObject*)`

```cpp
if (!IsValid(Participant))
{
    return false;
}
```

用于 `AActor*`、`UActorComponent*`、`UDataAsset*` 等 UObject 引用。相比只检查
`nullptr`，它还能识别已进入 Unreal 销毁流程的对象。

### `TSoftObjectPtr::LoadSynchronous`

```cpp
UDialogueDefinition* DialogueAsset = Participant->DialogueDefinition.LoadSynchronous();
if (!IsValid(DialogueAsset))
{
    return false;
}
```

```cpp
TObjectType* TSoftObjectPtr<TObjectType>::LoadSynchronous() const;
```

- 同步加载软引用资产并返回指针，随后仍需 `IsValid` 检查。
- 当前原型路径可以使用。若未来加载对话资产会造成卡顿，应单独设计预加载或异步加载，不要在无关系统中到处复制同步加载。

## 6. 获取 `UGameInstanceSubsystem`

`UDialogueQuestSubsystem` 属于 `UGameInstanceSubsystem`，因此状态归属于 GameInstance，
不归 NPC、Widget 或 PlayerController 所有。

```cpp
UGameInstance* GameInstance = GetGameInstance();
if (!IsValid(GameInstance))
{
    return;
}

UDialogueQuestSubsystem* DialogueSubsystem =
    GameInstance->GetSubsystem<UDialogueQuestSubsystem>();
if (!IsValid(DialogueSubsystem))
{
    return;
}
```

常用调用形式：

```cpp
TSubsystem* UGameInstance::GetSubsystem<TSubsystem>() const;
```

- `ADialogueNPC::Interact_Implementation` 走这条链路。
- NPC 只转发交互请求，不持有全局 Dialogue / Quest Map。
- Automation Test 中，Subsystem 必须有合法 GameInstance Outer：

```cpp
UGameInstance* GameInstance = NewObject<UGameInstance>();
UDialogueQuestSubsystem* Subsystem =
    NewObject<UDialogueQuestSubsystem>(GameInstance);
```

## 7. 用动态多播委托通知 UI

Subsystem 发布状态变化，PlayerController 和 Widget 负责响应。规则层不直接绘制 UI：

```cpp
OnConversationStarted.Broadcast(ActiveSession);
OnConversationEnded.Broadcast(Reason);
```

- `Broadcast(...)` 会调用当前所有已绑定监听者。
- 当前两个委托都在 `UDialogueQuestSubsystem` 中以 `BlueprintAssignable` 暴露。
- 已有事件代表状态转换时，不要在 `Tick` 中反复轮询 UI 状态。

## 8. Automation Test 常用 API

当前 Dialogue / Quest 自动化测试位于 `Tests/DialogueQuestSubsystemTest.cpp`。

### 注册测试

```cpp
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FExampleTest,
    "EscapeGame.Dialogue.Example",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)
```

### 常用断言

```cpp
TestTrue(TEXT("Selection succeeds"), bSelected);
TestFalse(TEXT("Conversation is closed"), Subsystem->IsConversationActive());
TestEqual(TEXT("Quest becomes active"), State->QuestState, EQuestState::Active);
TestNotNull(TEXT("Quest state exists"), State);
```

- `TestTrue` / `TestFalse`：断言布尔结果。
- `TestEqual`：比较实际值和期望值。
- `TestNotNull`：检查指针；随后仍用 `if (State)` 保护解引用。
- RED 测试必须能在旧实现上失败。例如 StartQuest 测试必须断言
  `QuestRuntimeMap[QuestID]` 已存在且状态为 `Active`；当前“不支持该 Effect”的实现无法满足它。

## 9. 项目专用 Dialogue API

以下函数签名来自 `DialogueQuestSubsystem.h`：

```cpp
bool StartConversation(AActor* Instigator, UDialogueParticipantComponent* Participant);
bool SelectOption(FGameplayTag OptionID);
bool EndConversation(EInterruptReason Reason);
bool IsConversationActive() const;
FDialogueNode GetCurrentNode() const;
TArray<FDialogueOption> GetAvailableOptions() const;
bool EvaluateCondition(const FDialogueCondition& Condition) const;
void ApplyEffect(const FDialogueEffect& Effect);
```

| 函数 | 输入 | 输出或副作用 | 不负责什么 |
|---|---|---|---|
| `StartConversation` | 发起者和参与者组件 | 创建 `ActiveSession`、记录对话进度、广播开始 | 绘制 Widget |
| `GetCurrentNode` | 无显式输入 | 返回当前节点的值拷贝；失败时返回默认节点 | 修改运行时状态 |
| `GetAvailableOptions` | 无显式输入 | 返回所有当前条件通过的选项 | 记录选择历史 |
| `SelectOption` | 来自可用选项的 OptionID | 记录历史、执行 Effects、跳转或关闭 | 判断任意外部系统规则 |
| `EvaluateCondition` | 一条条件 | 返回一个布尔结果；当前仅支持 `GlobalFlagIs`、`DialogueNodeSeen` | 修改任何 Map |
| `ApplyEffect` | 一条 Effect | 修改相应运行时状态或会话 | 绘制 UI |
| `EndConversation` | 中断原因 | 同步对话进度、结束会话、广播结束 | 删除长期对话记录 |

## 10. 下一切片：`StartQuest` 查找路径

目标事件流：

```text
玩家点击 AcceptQuest
  -> SelectOption 记录选项历史
  -> SelectOption 调用 ApplyEffect(StartQuest)
  -> QuestRuntimeMap[QuestID] 存在
  -> FQuestRuntimeState.QuestState == Active
  -> SelectOption 可继续处理 NextNodeID
```

本轮 `StartQuest` 只需要读取或写入：

```cpp
Effect.EffectType
Effect.QuestID
QuestRuntimeMap
FQuestRuntimeState::QuestID
FQuestRuntimeState::QuestState
```

本轮不要初始化 `ObjectiveStates`、发奖励、访问背包、写 SaveGame，也不要求加载
`UQuestDefinition`。这些属于后续 `QuestStateIs`、`AddObjectiveProgress`、奖励和存档切片。

## 11. 后续如何追加

未来系统出现值得反复查询的 API 时，新增一个独立章节，不要把无关示例混入
Dialogue / Quest 章节。每条新增 API 都应补齐：

1. 触发查询的具体任务。
2. 可直接模仿的调用形式或项目函数签名。
3. 返回值和是否修改状态。
4. 一个项目源码中的真实使用位置。
5. 相关的生命周期、空指针或所有权陷阱。

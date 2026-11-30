# UE 委托与多播 API 速查表

最后更新：2026-07-10

本表用于在 EscapeGame 中选择、声明、绑定、触发和解除 Unreal C++ 委托。它覆盖四种基础类型：

- 原生单播委托
- 原生多播委托
- 动态单播委托
- 动态多播委托

不覆盖稀疏委托、线程安全委托和返回值委托的高级变体。遇到这些需求时，应先确认
基础类型是否已足够。

项目事实来源：

- 对话：`Dialogue/DialogueQuestSubsystem.h/.cpp`
- 对话 UI：`UI/DialogueWidget.cpp`、`UI/DialogueOptionWidget.h/.cpp`
- 背包 UI：`Inventory/InventoryComponent.h`、`Inventory/UI/InventoryMenuWidget.cpp`
- 属性与体力：`Character/Components/AttributeComponent.*`、`SprintComponent.*`
- 原生单播示例：`Variant_Combat/AI/CombatEnemy.h/.cpp`

## 1. 先选类型

委托有两条独立维度：

```text
单播 / 多播：一个监听者，还是多个监听者
原生 / 动态：只在 C++ 使用，还是需要 UFUNCTION、反射或蓝图绑定
```

| 需求 | 选择 | 原因 |
|---|---|---|
| 只有一个 C++ 接收者，例如 StateTree 等待攻击动画结束 | 原生单播 | 绑定关系一对一，使用 `Bind...` 和 `ExecuteIfBound` |
| 多个 C++ 系统订阅同一事件，不需要蓝图 | 原生多播 | 多个监听者，使用 `AddUObject` 和 `Broadcast` |
| 一个蓝图/反射回调入口 | 动态单播 | 回调目标必须是 `UFUNCTION` |
| UI、蓝图和多个 C++ 对象都可能监听 | 动态多播 | 可 `BlueprintAssignable`，是本项目主线最常用类型 |

项目中的对话开始/结束、背包刷新、血量/体力刷新、选项点击，都属于“多个潜在监听者 +
蓝图可订阅”的动态多播场景。

## 2. 所有类型都要遵守的规则

### 2.1 发布者和订阅者的职责

```text
发布者：拥有委托成员；在自己的状态已经修改后 Broadcast / Execute
订阅者：在生命周期合适的位置绑定；回调只消费事件或刷新自身
```

例如 `UDialogueQuestSubsystem` 修改 `ActiveSession` 后广播 `OnConversationStarted`；
PlayerController 收到后显示 UI。Subsystem 不直接绘制 Widget。

### 2.2 参数签名必须完全匹配

下面这条委托：

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FOnDialogueConversationStarted,
    const FConversationSession&,
    Session);
```

对应回调必须是：

```cpp
UFUNCTION()
void HandleDialogueConversationStarted(const FConversationSession& Session);
```

参数个数、顺序、类型、`const` 和引用形式都不能擅自改变。动态绑定失败或编译报错时，
先逐项比较委托宏与回调函数，而不是先怀疑 `AddDynamic`。

### 2.3 先改状态，再通知

```cpp
CurrentHealth = NewHealth;
OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
```

监听者应该看到已经完成的状态。不要先 Broadcast、再写状态，否则 UI 或其他监听者
可能读到旧值。

## 3. 原生单播：`DECLARE_DELEGATE`

适用：只有一个 C++ 监听者，不需要蓝图或反射。例如
`ACombatEnemy::OnAttackCompleted` 和 `OnEnemyLanded`。

### 3.1 声明、绑定、触发

```cpp
DECLARE_DELEGATE(FOnAttackCompleted);

FOnAttackCompleted OnAttackCompleted;

OnAttackCompleted.BindUObject(this, &ThisClass::HandleAttackCompleted);
OnAttackCompleted.ExecuteIfBound();
```

常用宏：

```cpp
DECLARE_DELEGATE(FName);
DECLARE_DELEGATE_OneParam(FName, ParamType);
DECLARE_DELEGATE_TwoParams(FName, FirstType, SecondType);
```

常用 API：

```cpp
Delegate.BindUObject(Object, &Class::Function);
Delegate.ExecuteIfBound(Arguments...);
Delegate.Unbind();
bool bBound = Delegate.IsBound();
```

- `BindUObject` 是“设置唯一监听者”；后一次绑定会替换前一次。
- `Execute()` 要求已经绑定，否则可能触发断言。无法保证时优先 `ExecuteIfBound()`。
- `ExecuteIfBound()` 适合没有返回值的普通通知。需要返回值时不能静默跳过，必须先设计无监听者时应返回什么。
- 原生单播不能用 `BlueprintAssignable`，绑定目标不需要 `UFUNCTION`。

## 4. 原生多播：`DECLARE_MULTICAST_DELEGATE`

适用：多个 C++ 监听者订阅同一事件，不需要蓝图。

```cpp
DECLARE_MULTICAST_DELEGATE_OneParam(FOnQuestStateChanged, FGameplayTag);

FOnQuestStateChanged OnQuestStateChanged;

FDelegateHandle Handle = OnQuestStateChanged.AddUObject(
    this,
    &ThisClass::HandleQuestStateChanged);

OnQuestStateChanged.Broadcast(QuestID);
OnQuestStateChanged.Remove(Handle);
```

常用宏：

```cpp
DECLARE_MULTICAST_DELEGATE(FName);
DECLARE_MULTICAST_DELEGATE_OneParam(FName, ParamType);
DECLARE_MULTICAST_DELEGATE_TwoParams(FName, FirstType, SecondType);
```

常用 API：

```cpp
FDelegateHandle Handle = Delegate.AddUObject(Object, &Class::Function);
Delegate.Broadcast(Arguments...);
Delegate.Remove(Handle);
Delegate.RemoveAll(Object);
bool bBound = Delegate.IsBound();
```

- 多播委托不能有返回值，因为多个监听者无法合并为一个返回结果。
- `AddUObject` 会新增一个监听者，不会替换旧监听者；需要精确解绑时保存 `FDelegateHandle`。
- 不需要蓝图时，原生多播比动态多播更轻量。
- 若订阅者会反复初始化，解绑后再绑定，或使用保存的 `FDelegateHandle`，避免同一个对象重复收到通知。

## 5. 动态单播：`DECLARE_DYNAMIC_DELEGATE`

适用：只有一个监听者，但该监听关系需要反射/蓝图兼容。当前主线没有自定义使用点，
本节用于在“单播但要 UFUNCTION”时选择正确类型。

```cpp
DECLARE_DYNAMIC_DELEGATE_OneParam(FOnQuestAccepted, FGameplayTag, QuestID);

UPROPERTY()
FOnQuestAccepted OnQuestAccepted;

OnQuestAccepted.BindDynamic(this, &ThisClass::HandleQuestAccepted);
OnQuestAccepted.ExecuteIfBound(QuestID);
```

回调要求：

```cpp
UFUNCTION()
void HandleQuestAccepted(FGameplayTag QuestID);
```

- `BindDynamic` 的目标必须是 UObject 成员函数，并标记 `UFUNCTION()`。
- 它仍是单播：重新 `BindDynamic` 会替换旧监听者。
- 它不是多播，不使用 `AddDynamic` 或 `BlueprintAssignable`。

## 6. 动态多播：`DECLARE_DYNAMIC_MULTICAST_DELEGATE`

适用：需要多个监听者、UMG / 蓝图可绑定，或需要和 UE 自带动态事件保持同一种模式。
这是 EscapeGame 主线的默认事件类型。

### 6.1 声明与暴露

无参数背包刷新事件：

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryUpdated);

UPROPERTY(BlueprintAssignable, Category = "Inventory")
FOnInventoryUpdated OnInventoryUpdated;
```

带一个参数的对话选项点击事件：

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FOnDialogueOptionClicked,
    FGameplayTag,
    OptionID);

UPROPERTY(BlueprintAssignable, Category = "Dialogue")
FOnDialogueOptionClicked OnOptionClicked;
```

常用宏：

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FName, ParamType, ParamName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FName, FirstType, FirstName, SecondType, SecondName);
```

`UPROPERTY(BlueprintAssignable)` 的含义是让蓝图可以在 Details / Event Graph 中订阅该事件；
它不是“允许 C++ 广播”的必要条件。

### 6.2 C++ 绑定与广播

```cpp
Publisher->OnConversationStarted.AddDynamic(
    this,
    &ThisClass::HandleDialogueConversationStarted);

Publisher->OnConversationStarted.Broadcast(Session);
```

常用 API：

```cpp
Delegate.AddDynamic(Object, &Class::Function);
Delegate.AddUniqueDynamic(Object, &Class::Function);
Delegate.RemoveDynamic(Object, &Class::Function);
Delegate.RemoveAll(Object);
Delegate.Broadcast(Arguments...);
bool bBound = Delegate.IsBound();
```

- `AddDynamic` 会添加一个绑定；同一对象、同一函数重复调用时可能收到多次通知。
- `AddUniqueDynamic` 会避免相同对象与函数的重复绑定。对象可能反复初始化时优先考虑它。
- `AddDynamic` / `RemoveDynamic` 的回调必须是 `UFUNCTION()`，并且参数签名完全匹配。
- 多播 `Broadcast` 在没有监听者时是安全的；`IsBound()` 是可选的日志或性能分支，不是 Broadcast 的前置条件。
- 动态多播不能有返回值；通过参数传递事件数据，监听者各自处理。

### 6.3 项目真实链路

对话开始：

```text
UDialogueQuestSubsystem::StartConversation
  -> ActiveSession 写入完成
  -> OnConversationStarted.Broadcast(ActiveSession)
  -> AEscapeGamePlayerController 通过 AddDynamic 接收
  -> ShowDialogueUI
```

选项点击：

```text
UButton::OnClicked
  -> UDialogueOptionWidget::HandleButtonClicked
  -> OnOptionClicked.Broadcast(OptionID)
  -> UDialogueWidget 通过 AddDynamic 接收
  -> SelectOption(OptionID) 并刷新 UI
```

背包更新：

```text
UInventoryComponent 修改 Items
  -> OnInventoryUpdated.Broadcast()
  -> UInventoryMenuWidget::RefreshInventory
```

## 7. 生命周期：何时绑定和解绑

### 7.1 建议时机

| 对象 | 常见绑定位置 | 常见解绑位置 |
|---|---|---|
| Actor / Component | `BeginPlay` 或确认依赖对象有效后 | `EndPlay` |
| `UUserWidget` | 初始化函数或 `NativeConstruct` | `NativeDestruct` |
| 临时 UI 子项 | 创建后、首次可用时 | 被父 UI 移除或重建前 |

对 UObject 的动态绑定不会向已经无效的 UObject 调用回调，但这不等于可以忽略解绑。
显式解绑主要解决两个问题：同一有效对象重复初始化后的重复绑定，以及长生命周期发布者
继续保留不再需要的订阅语义。

### 7.2 安全解绑形式

动态多播：

```cpp
if (IsValid(DialogueSubsystem))
{
    DialogueSubsystem->OnConversationStarted.RemoveDynamic(
        this,
        &ThisClass::HandleDialogueConversationStarted);
    DialogueSubsystem->OnConversationEnded.RemoveDynamic(
        this,
        &ThisClass::HandleDialogueConversationEnded);
}
```

原生多播：

```cpp
Delegate.Remove(Handle);
// 或者：Delegate.RemoveAll(this);
```

单播委托：

```cpp
Delegate.Unbind();
```

## 8. 常见错误定位表

| 现象 | 优先检查 | 常见根因 |
|---|---|---|
| `AddDynamic` 编译失败 | 委托宏和回调声明 | 回调缺少 `UFUNCTION()`，或参数/`const`/引用不一致 |
| 广播后没有反应 | 发布者是否真的走到 `Broadcast` | 没绑定、绑定到错误对象，或之前已解绑 |
| 同一次事件触发两次 UI 刷新 | 绑定位置和调用次数 | 重复 `AddDynamic`，初始化重复执行 |
| `Execute` 断言 | `IsBound` | 原生单播未绑定却直接 `Execute()` |
| 无法在蓝图中绑定 | 委托类型和属性 | 使用原生委托，或动态多播缺少 `BlueprintAssignable` |
| 想从多个监听者获得结果 | 设计本身 | 多播没有返回值；改成普通函数查询、接口，或单播委托 |

## 9. 本项目的选择规则

1. 组件状态变化需要通知 UI / 蓝图：优先动态多播。
2. 只有一个纯 C++ 后续步骤，例如 AI 状态机等待事件：原生单播。
3. 多个纯 C++ 监听者且不需要蓝图：原生多播。
4. 不要用委托代替同步查询。`GetCurrentNode`、`GetAvailableOptions` 这类“现在是什么”
   使用函数返回值；“状态刚刚改变了”才使用委托。
5. 发布者只广播事实，不让它决定监听者具体如何更新 UI、AI 或奖励。

## 10. 后续如何追加

新系统加入委托时，在本文件追加“项目真实链路”和“宏/API 选择”两项；不要只复制
宏定义。每个新增条目至少写明：发布者是谁、监听者是谁、何时绑定、何时广播、是否
需要解绑，以及为什么不直接用普通函数调用。

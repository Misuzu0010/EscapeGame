# 02 属性、GameplayEffect 与 Execution

这一章是 GAS 数值链的核心。建议边读边问自己：**这次伤害从哪里来，最后是谁把 Health 减掉？**

## 一、项目当前的六个属性

文件：[EscapeAttributeSet.h](../../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.h)、[EscapeAttributeSet.cpp](../../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.cpp)

`UEscapeAttributeSet` 目前定义三组“当前值 + 最大值”：

| 当前属性 | 最大属性 | 初始值 | 用途 |
| --- | --- | ---: | --- |
| `Health` | `MaxHealth` | 100 | 生命值，归零触发死亡请求 |
| `Stamina` | `MaxStamina` | 100 | 闪避、弹反等动作的资源 |
| `Posture` | `MaxPosture` | 100 | 架势，归零后产生 `Executable` |

它们不是普通的 `float`，而是 `FGameplayAttributeData`。宏 `ESCAPE_ATTRIBUTE_ACCESSORS` 为每个属性生成 GAS 需要的访问器，例如：

```cpp
UEscapeAttributeSet::GetHealthAttribute()
GetHealth()
SetHealth(...)
InitHealth(...)
```

## 二、属性修改会经过哪些回调

当前代码可以按两道门理解：

```text
GameplayEffect 试图修改属性
        ↓
PreAttributeChange
        ↓
属性真正写入
        ↓
PostGameplayEffectExecute
```

### `PreAttributeChange`

这里先保证六个基础属性不小于 0：

```cpp
NewValue = FMath::Max(0.f, NewValue);
```

它适合做“写入前的基础约束”，不适合放死亡事件或复杂状态转换。

### `PostGameplayEffectExecute`

这里负责当前项目真正的状态收尾：

- 把当前值 Clamp 到 `0 ~ MaxValue`。
- Health 变化时广播 `OnHealthChanged`。
- Health 因负向 Effect 归零时只广播一次 `OnDeathRequested`。
- Posture 归零/恢复时更新 `State.Status.Executable`。
- Posture 受到负向修改时通知恢复组件刷新延迟。
- Stamina 变化时广播 `OnStaminaChanged`。

因此，Ability 只要正确应用 Effect，就会自动进入这些状态处理。

## 三、统一战斗 Effect 的设计

文件：[EscapeGameplayEffectTypes.h](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayEffectTypes.h)、[EscapeGameplayEffectTypes.cpp](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayEffectTypes.cpp)

项目使用一个统一的瞬时 Effect：

```text
UEscapeCombatInstantEffect
  └─ UEscapeCombatExecutionCalculation
```

它通过三个 SetByCaller 标签接收数值：

| SetByCaller 标签 | 含义 | 输出属性 |
| --- | --- | --- |
| `Data.SetByCaller.Damage` | 生命伤害 | `Health` 负向修改 |
| `Data.SetByCaller.PostureDamage` | 架势伤害 | `Posture` 负向修改 |
| `Data.SetByCaller.StaminaCost` | 耐力消耗 | `Stamina` 负向修改 |

缺失的 SetByCaller 数值按 0 处理，所以同一个 Effect 可以只改其中一项，也可以同时改三项。

## 四、ExecutionParameters 和 ExecutionOutput

Execution 的函数签名是：

```cpp
void Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const;
```

可以把它理解成：

```text
ExecutionParams —— GAS 给你的输入工具箱
OutExecutionOutput —— 你交还给 GAS 的属性修改结果
```

### `FGameplayEffectCustomExecutionParameters`

它主要用来读取：

- 当前 `FGameplayEffectSpec`。
- SetByCaller 数值。
- EffectContext、Instigator 和 EffectCauser。
- 目标 ASC、来源 ASC。
- 预先声明并捕获的属性。
- 本次执行携带的 GameplayTag。

当前项目的代码就是：

```cpp
const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
const UAbilitySystemComponent* TargetASC =
	ExecutionParams.GetTargetAbilitySystemComponent();
```

然后从 `Spec` 读取 `Damage`、`PostureDamage` 和 `StaminaCost`。

### `FGameplayEffectCustomExecutionOutput`

它负责告诉 GAS“这次要怎样改目标属性”：

```cpp
OutExecutionOutput.AddOutputModifier(
	FGameplayModifierEvaluatedData(
		UEscapeAttributeSet::GetHealthAttribute(),
		EGameplayModOp::Additive,
		-Damage));
```

这不是直接改 C++ 成员变量，而是把修改结果交还给 GAS，再由 AttributeSet 完成最终写入和回调。

## 五、当前战斗 Effect 的完整流程

入口是 [EscapeAbilitySystemComponent.cpp](../../../Source/EscapeGame/Combat/GAS/EscapeAbilitySystemComponent.cpp) 的 `ApplyCombatEffectToTarget`：

```text
Ability 请求 Damage / PostureDamage / StaminaCost
        ↓
ASC 把负数 Clamp 为 0
        ↓
创建 EffectContext，写入 Instigator / EffectCauser
        ↓
创建 UEscapeCombatInstantEffect 的 Spec
        ↓
写入三个 SetByCaller 数值
        ↓
TargetASC->ApplyGameplayEffectSpecToSelf
        ↓
ExecutionCalculation 读取 Spec
        ↓
检查目标是否有 State.Status.Invincible
        ↓
AddOutputModifier 输出 Health/Posture/Stamina 修改
        ↓
AttributeSet 回调完成 Clamp 和状态转换
```

有一个容易误判的地方：瞬时 Effect 不会像持续 Effect 那样留下可长期查询的 Active Effect。当前代码用 `WasSuccessfullyApplied()` 判断执行是否成功，而不是拿持久句柄的 `IsValid()` 当成功标准。

## 六、无敌门禁在哪里生效

`UEscapeCombatExecutionCalculation` 在输出任何数值之前检查：

```cpp
TargetASC->HasMatchingGameplayTag(
	EscapeGameplayTags::State_Status_Invincible)
```

只要目标有无敌 Tag，Health、Posture、Stamina 三种输出都会被跳过。

所以在当前架构里，“无敌时不掉血”不是每个 Ability 自己重复实现的，而是统一 Effect 的共同门禁。

## 七、为什么架势恢复使用另一个 Effect

负向战斗数值使用 `UEscapeCombatInstantEffect`，但架势正向恢复使用 `UEscapePostureRecoveryEffect`。

原因不是架势属于另一套战斗系统，而是当前 UE/GAS 回调链的工程要求：恢复也要经过 AttributeSet 的 Effect 回调，才能同步移除 `State.Status.Executable`。

恢复流程是：

```text
UCombatPostureRecoveryComponent 定时器
  ↓
ASC->ApplyPostureRecoveryEffect
  ↓
Data.SetByCaller.PostureRecovery
  ↓
Posture 正向修改
  ↓
AttributeSet 发现 Posture > 0
  ↓
移除 Executable Tag
```

组件只负责“什么时候恢复、恢复多少”，Posture 数值和 Executable 规则仍在 AttributeSet。

## 八、当前代码没有做什么

当前 ExecutionCalculation 没有实现：

- 暴击。
- 护甲减伤。
- 元素抗性。
- 伤害类型分支。
- 复杂攻击力/防御力捕获。

这些都可以以后放进 Execution，但那会是新的核心战斗规则，不能因为有 API 就默认加入。

## 这一章读完后应该能回答

1. 为什么 Ability 不能直接写 `Health`？
2. `ExecutionParams` 和 `ExecutionOutput` 哪个负责读，哪个负责写？
3. `SetByCaller` 解决了什么问题？
4. 死亡事件为什么放在 AttributeSet，而不是每个 Ability？
5. 为什么架势恢复需要单独的 GameplayEffect？

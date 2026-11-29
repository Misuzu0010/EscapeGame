# 04 敌人、Boss 与 Behavior Tree 到 GAS

这一章把“普通敌人能受击”和“Boss 能按行为树发动 Ability”放在一起看。

## 一、普通敌人的 GAS 装配

文件：[AICharacter_1.h](../../../Source/EscapeGame/AI/AICharacter_1.h)、[AICharacter_1.cpp](../../../Source/EscapeGame/AI/AICharacter_1.cpp)

普通敌人构造时创建：

```text
AAICharacter_1
  ├─ UEscapeAbilitySystemComponent
  ├─ UEscapeAttributeSet
  ├─ UCombatPostureRecoveryComponent
  └─ UAttributeComponent（旧组件，保留兼容）
```

敌人实现 `IAbilitySystemInterface`，因此 Targeting、Director、Behavior Tree 和测试都可以通过标准 GAS 接口获取 ASC，而不用依赖具体敌人类型。

## 二、敌人的 Health 来源

当前已经确认的边界是：

```text
GAS Health = 运行时唯一事实来源
旧 AttributeComponent = 兼容镜像和初始配置来源
```

生成时，旧组件的 `MaxHealth` 只被读取一次，用来初始化 GAS：

```text
AttributeComp.MaxHealth
  ↓ BeginPlay
AbilityAttributeSet.InitMaxHealth
AbilityAttributeSet.InitHealth
```

运行时受到伤害时：

```text
AAICharacter_1::ApplyDamage
  ↓
AbilitySystemComponent->ApplyCombatEffectToTarget(自身 ASC)
  ↓
GAS Health 变化
  ↓
OnHealthChanged 同步旧组件镜像
  ↓
OnDeathRequested 调用 HandleDeath
```

`HandleDeath` 负责表现和生命周期：

- 添加 `Action.State.Dead`。
- 停止移动。
- 关闭 Capsule 碰撞。
- 停止 AI。
- 清空 Blackboard 的 `TargetActor`。
- 设置 3 秒生命周期。

这说明死亡的“数值触发”在 AttributeSet，死亡的“场景清理”在敌人 Actor。

## 三、BossAttack 读取谁作为目标

BossAttack 不自己搜索最近玩家。它在 Trace 回调中通过 Boss 的 AIController 读取：

```cpp
AIController->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"));
```

所以 BossAttack 能否命中，前提是：

1. AI Controller 有 Blackboard。
2. Service 已经写入 `TargetActor`。
3. 目标仍然有效、可受击、拥有 ASC。
4. 动画确实处于 `Window.Combat.AttackTrace`。

## 四、E03 的两个 C++ 节点

### `BTService_UpdateCombatTarget`

文件：[BTService_UpdateCombatTarget.cpp](../../../Source/EscapeGame/AI/Services/BTService_UpdateCombatTarget.cpp)

它每 0.25 秒搜索一次有效的玩家 Pawn，筛选条件包括：

- 不是 Boss 自己。
- 是玩家控制的 Pawn。
- 实现 `IEscapeCombatDamageable`。
- 有项目 ASC。
- 没有 `Action.State.Dead`。
- 在 `MaxTargetDistance` 内。

最后统一写入：

```text
TargetActor
TargetDistance
```

它不选择攻击、不计算动作权重、不激活 Ability。

### `BTTask_ActivateCombatAbility`

文件：[BTTask_ActivateCombatAbility.cpp](../../../Source/EscapeGame/AI/Tasks/BTTask_ActivateCombatAbility.cpp)

它只做四件事：

1. 获取行为树的受控 Pawn。
2. 通过 `IAbilitySystemInterface` 获取项目 ASC。
3. 把配置的 `AbilityTag` 放进 `FGameplayTagContainer`。
4. 调用 `TryActivateAbilitiesByTag`。

激活成功返回 `Succeeded`，失败返回 `Failed`，并记录调试事件。

它不直接做伤害，也不在 C++ 中实现 E02 的权重抽选。

## 五、E02 决策表应该如何落到行为树

当前已确认的初始参数是：

| 动作 | 可用距离 | 冷却 | 权重 | 连续限制 |
| --- | --- | ---: | ---: | --- |
| 近战连击 | `0~350 UU` | 3 秒 | 60 | 不连续两次 |
| 重击 | `0~900 UU` | 5 秒 | 10 | 冷却期间不可重复 |
| 突进 | `350~2000 UU` | 5 秒 | 30 | 近距离不可用 |

决策顺序是：

```text
先过滤距离、冷却和连续限制
  ↓
只保留当前可用动作
  ↓
在可用动作中按权重选择
  ↓
BTTask_ActivateCombatAbility
  ↓
GAS Ability 自己做最终激活校验
```

这里要区分两层：

- 行为树决定“现在想使用哪种动作”。
- GAS 决定“这次 Ability 是否真的允许激活”。

## 六、当前仍属于装配/验证的部分

源码桥接已经存在，但以下内容不能仅凭 C++ 文件宣称完成：

- Blackboard 是否真的包含 `TargetActor`、`TargetDistance`、`bBossPhase3`。
- Behavior Tree 是否正确挂载 Service 和 Task。
- Montage 是否放置正确的 Window/Trace Notify。
- Boss Blueprint 是否授予并配置了 `EscapeBossAttackAbility`。
- E02 权重选择节点是否按设计表装配。

这些属于 UE Editor 装配和后续 PIE 验证，不是 E03 C++ 节点自己能证明的事情。

## 这一章读完后应该能回答

1. 普通敌人的 Health 为什么说只有 GAS 一份？
2. BossAttack 为什么依赖 Blackboard 的 `TargetActor`？
3. Service 和 Task 哪个负责找目标，哪个负责激活？
4. E02 的权重应该放在哪里，而不是写进哪个 C++ 类？

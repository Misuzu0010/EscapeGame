# EscapeGame GAS 代码导读

最后更新：2026-09-21

> 阶段性代码导读：下文保留 2026-09-21 的讲解结构，其中 Ability 直接 Sweep、旧 Trace 事件等流程后来已经演进。当前检测、攻击身份与结算职责以[战斗运行时](../Combat/combat_runtime_overview.md)为入口；变化原因见[技术迭代过程](../../History/project_technical_evolution.md#animation-notify)。本导读中的“当前”均应结合其记录日期理解。

这组文档是给人看的代码导读，不是 API 手册，也不是把每一行代码翻译成中文。阅读时先建立“谁拥有状态、谁发起请求、谁真正改数值”的感觉，再回头看 UE 的类型和函数，会轻松很多。

## 先记住一张图

```text
玩家输入 / 行为树请求
        ↓
Gameplay Ability
        ↓
播放 Montage，等待动画 Notify
        ↓
ASC 接收窗口或 Trace 事件
        ↓
Ability 做目标校验和战斗判断
        ↓
ASC 创建 GameplayEffectSpec
        ↓
ExecutionCalculation 输出属性修改
        ↓
AttributeSet 更新 Health / Stamina / Posture
        ↓
派生 GameplayTag、死亡事件、架势恢复和调试事件
```

一句话概括当前项目：

> Ability 决定“这次动作能不能做以及什么时候结算”，ASC 负责把请求接进 GAS，GameplayEffect 负责传递和计算数值，AttributeSet 负责维护最终属性和状态。

## 建议阅读顺序

不要一开始把所有 Ability 从头读到尾。按下面顺序读，能较快形成完整闭环：

1. [01-角色与ASC.md](01-角色与ASC.md)：先看玩家和敌人的 ASC 从哪里来。
2. [02-属性与GameplayEffect.md](02-属性与GameplayEffect.md)：再看一次伤害怎样变成 Health/Posture/Stamina 的修改。
3. [03-Ability与动画事件.md](03-Ability与动画事件.md)：理解输入、Montage、Notify 和 Ability 的关系。
4. [04-敌人Boss与AI桥接.md](04-敌人Boss与AI桥接.md)：把敌人、BossAttack、Blackboard 和 BT 节点串起来。
5. [05-特殊状态与处决.md](05-特殊状态与处决.md)：最后看 PowerAttack、Parry 和 Execution 这些状态较多的能力。
6. [06-调试测试与常见误区.md](06-调试测试与常见误区.md)：用测试和调试入口检查自己是否真的理解了。

## 当前代码的五个核心对象

| 对象 | 你可以把它理解成 | 当前项目中的主要文件 |
| --- | --- | --- |
| `UEscapeAbilitySystemComponent` | GAS 的项目级交通枢纽 | `Combat/GAS/EscapeAbilitySystemComponent.*` |
| `UEscapeAttributeSet` | Health、Stamina、Posture 的账本 | `Combat/GAS/EscapeAttributeSet.*` |
| `UEscapeGameplayAbility` | 项目 Ability 的公共基类 | `Combat/GAS/EscapeGameplayAbility.*` |
| `UEscapeCombatInstantEffect` | 统一的负向战斗数值 Effect | `Combat/GAS/EscapeGameplayEffectTypes.*` |
| `UANS_CombatWindow` / `UAN_CombatTrace` | 动画发出的时间点通知 | `Combat/Animation/ANS_CombatWindow.*`、`AN_CombatTrace.*` |

## 三条必须分清的边界

### 1. 属性不是普通成员变量

`Health`、`Stamina`、`Posture` 存在于 `UEscapeAttributeSet`，通过 GAS 的 `FGameplayAttribute` 修改。Ability 不应该直接写：

```cpp
TargetCharacter->Health = 0.f;
```

而是创建 GameplayEffect，让 GAS 把修改送进 AttributeSet 的回调链。

### 2. 动画 Notify 不负责伤害

`UANS_CombatWindow` 只报告窗口开始/结束，`UAN_CombatTrace` 只报告某一帧需要检测。真正的目标筛选、Parry、伤害和去重由 Ability 处理。

### 3. 行为树不负责直接扣血

`BTService_UpdateCombatTarget` 只维护 `TargetActor` 和 `TargetDistance`，`BTTask_ActivateCombatAbility` 只按标签请求激活 Ability。Boss 的攻击选择规则属于行为树装配和 E02 决策表，不藏在这两个 C++ 节点里。

## 用一次 Boss 攻击串起代码

```text
BTTask_ActivateCombatAbility
  ↓ TryActivateAbilitiesByTag(Ability.Combat.BossAttack)
UEscapeBossAttackAbility::ActivateAbility
  ↓ 播放 AttackMontage
UANS_CombatWindow::NotifyBegin
  ↓ ASC->BeginCombatWindow(Window.Combat.AttackTrace)
UAN_CombatTrace::Notify
  ↓ ASC->NotifyAttackTrace(SocketName)
UEscapeBossAttackAbility::HandleCombatTraceRequested
  ↓ 读 Blackboard.TargetActor，先检查 Parry，再做 Sweep
UEscapeAbilitySystemComponent::ApplyCombatEffectToTarget
  ↓ SetByCaller.Damage / PostureDamage
UEscapeCombatExecutionCalculation
  ↓ AddOutputModifier(Health / Posture)
UEscapeAttributeSet::PostGameplayEffectExecute
  ↓ Clamp、死亡、Executable、恢复计时
```

玩家轻攻击也是同一条主线，只是 Ability 换成 `UEscapeLightComboAbility`，并额外维护四段连招、输入缓存和单动作命中去重。

## 当前验证边界

这组文档描述的是当前源码事实和已经确认的设计边界。项目仍有部分冷编译、Automation、资产装配和 PIE 验证要由用户统一执行；文档不会把“代码存在”写成“运行通过”。

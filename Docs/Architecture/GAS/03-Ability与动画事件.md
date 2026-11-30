# 03 GameplayAbility、Montage 与动画事件

这一章解释“按下攻击键以后，代码为什么要绕一圈才真正造成伤害”。答案是：**动作时间点属于动画，战斗规则属于 Ability。**

## 一、项目 Ability 的共同基类

文件：[EscapeGameplayAbility.h](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayAbility.h)、[EscapeGameplayAbility.cpp](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayAbility.cpp)

`UEscapeGameplayAbility` 继承自 UE 的 `UGameplayAbility`，只提供三类公共能力：

- `GetEscapeAbilitySystemComponent()`：取当前 Ability 的项目 ASC。
- `GetEscapeAvatarActor()`：取当前 Avatar。
- `HasEscapeGameplayTag(...)`：查询 Avatar ASC 上的 Tag。

构造函数设置：

```cpp
InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
```

这意味着每个角色可以拥有自己的一份 Ability 实例。连击段数、输入缓存、当前 Montage Task 等状态可以存在 Ability 实例里，而不会被所有角色共享。

## 二、输入到 Ability 的标准路径

```text
Enhanced Input
  ↓
AEscapeGameCharacter::Input_*
  ↓
构造 FGameplayTagContainer
  ↓
ASC->TryActivateAbilitiesByTag
  ↓
GAS 查找匹配 AbilitySpec
  ↓
检查阻塞 Tag、资源和 CanActivateAbility
  ↓
Ability::ActivateAbility
```

不要从角色输入函数里手动创建 Ability 对象，也不要直接调用 Ability 的 `ActivateAbility`。角色只负责把输入翻译成 Ability 请求。

## 三、动画为什么要通过 Notify 转发

### `UANS_CombatWindow`

文件：[ANS_CombatWindow.h](../../../Source/EscapeGame/Combat/Animation/ANS_CombatWindow.h)

它是 `AnimNotifyState`，一段动画窗口有 Begin 和 End 两个时点。

```text
NotifyBegin
  ↓
ASC->BeginCombatWindow(WindowTag)
  ├─ 广播 OnCombatWindowBegin
  └─ 添加 Loose GameplayTag

NotifyEnd
  ↓
ASC->EndCombatWindow(WindowTag)
  ├─ 广播 OnCombatWindowEnd
  └─ 移除 Loose GameplayTag
```

当前可见的窗口包括：

- `Window.Combat.Combo`
- `Window.Combat.DodgeCancel`
- `Window.Combat.DodgeIFrame`
- `Window.Combat.Parry`
- `Window.Combat.AttackTrace`
- `Window.Combat.Execution`

NotifyState 不知道自己是在做轻攻击、闪避还是弹反，它只负责报告动画上配置的标签。

### `UAN_CombatTrace`

文件：[AN_CombatTrace.h](../../../Source/EscapeGame/Combat/Animation/AN_CombatTrace.h)

它是一次性 `AnimNotify`，到达判定帧时：

```text
Notify
  ↓
找到 Mesh Owner 的 ASC
  ↓
ASC->NotifyAttackTrace(DamageSourceBone)
  ↓
ASC 广播 OnCombatTraceRequested
  ↓
当前激活的 Ability 处理 Trace
```

它不做 Sweep、不判断目标、不应用伤害。

### `UAN_ExecutionHit`

文件：[AN_ExecutionHit.h](../../../Source/EscapeGame/Combat/Animation/AN_ExecutionHit.h)

它和 `UAN_CombatTrace` 类似，但只转发处决伤害帧：

```text
ExecutionHit Notify
  ↓
ASC->NotifyExecutionHit
  ↓
当前 ExecutionAbility::HandleExecutionHit
```

真正的单次结算由 Execution Ability 校验来源 Montage 和目标状态后完成。

## 四、轻攻击连招

文件：[EscapeLightComboAbility.h](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.h)、`EscapeLightComboAbility.cpp`

轻攻击 Ability 一次激活后，自己维护四段动作：

```text
Segment 0 → Segment 1 → Segment 2 → Segment 3
```

每段会：

1. 从 `CharacterAnimData` 按动作 Tag 查找 Montage 和数值。
2. 创建 `UAbilityTask_PlayMontageAndWait`。
3. 监听 Combo Window、AttackTrace 和 HitResolved 委托。
4. 在 Trace 回调中筛选目标、做单动作去重、应用统一 Effect。
5. Montage 完成后，根据窗口内缓存的输入决定是否进入下一段。

第四段命中后，ASC 会授予 `Combat.PowerAttackReady`，并启动自动过期计时器。

这里的关键思想是：

```text
连招状态属于 LightComboAbility 实例
动画时机来自 Notify
属性修改仍然统一走 ASC/GameplayEffect
```

## 五、闪避

文件：[EscapeDodgeAbility.h](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeDodgeAbility.h)

闪避的关键门禁在 `CanActivateAbility` 和 `ActivateAbility` 两处都检查：

- 基础 GAS 条件是否允许。
- 当前是否在 `Window.Combat.DodgeCancel`。
- 是否死亡、眩晕或可处决。
- `StaminaCost` 不能为负数，当前 Stamina 必须足够。
- Montage 和 AnimInstance 必须有效。

成功激活后：

```text
支付 Stamina
  ↓
应用闪避位移
  ↓
播放 DodgeMontage
  ↓
动画中的 DodgeIFrame 窗口添加 Invincible Tag
  ↓
窗口结束移除 Invincible Tag
```

注意：闪避无敌不是 Ability 一开始就拥有，而是由动画的 `DodgeIFrame` 窗口控制。

## 六、PowerAttack

PowerAttack 需要同时经过：

- `Combat.PowerAttackReady` 资格。
- 目标存在并实现战斗受击接口。
- 目标 ASC 有效。
- 目标没有 Dead Tag，Health 大于 0。
- 目标满足距离和前方角度。

Ready 不应该在 `CanActivateAbility` 阶段被消费。当前代码在真正激活、Montage 加载成功且目标再次校验后，才调用：

```cpp
ASC->ClearPowerAttackReady();
```

Trace 结算前还会再次检查目标，防止“锁定组件尚未清理，但目标已经死亡”的时间差。

## 七、BossAttack

BossAttack 与玩家 Ability 使用相同的 Montage/Window/Trace 管线，但目标来自行为树黑板：

```text
Blackboard.TargetActor
  ↓
BossAttackAbility
  ↓
AttackTrace 窗口内收到 Trace Notify
  ↓
先尝试目标 Parry
  ↓失败
按 TraceDistance、TraceRadius、MaxTargetAngle 做几何判断
  ↓
应用统一 Combat Effect
```

BossAttack 不决定连击、重击、突进的权重。它只执行被行为树选中的具体攻击动作。

## 八、Ability 结束为什么重要

Ability 结束时必须清理：

- ASC 委托。
- 窗口状态和 Loose Tag。
- 活动 Ability 引用。
- Montage Task。
- 输入缓存或动作去重集合。

否则下一次激活可能出现“旧 Ability 还在接收新 Notify”的幽灵问题。

## 这一章读完后应该能回答

1. 为什么攻击伤害不能写在 `UAN_CombatTrace::Notify` 里？
2. Combo Window 和 AttackTrace Window 的区别是什么？
3. 为什么 PowerAttack 要在多个阶段重复检查目标？
4. 闪避无敌来自 Ability 还是动画窗口？
5. BossAttack 和行为树的职责边界在哪里？

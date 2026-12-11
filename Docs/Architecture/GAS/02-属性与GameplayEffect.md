# 02 属性、GameplayEffect 与 Execution

这一章是 GAS 数值链的核心。阅读时请紧扣三个问题：**10 维属性由谁守卫不变量？一次命中怎样套用攻防暴击与独立架势公式？9 个 GameplayEffect 各自解决什么问题？**

## 一、项目当前的 10 维战斗属性

文件：[EscapeAttributeSet.h](../../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.h)、[EscapeAttributeSet.cpp](../../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.cpp)

`UEscapeAttributeSet` 是玩家、普通敌人与 Boss 共用的唯一数值账本（蓝图类默认值 `Combat | GAS → 战斗属性集` 直接配置，无需旧 `AttributeComponent`）：

| 属性 | 类型 / 约束 | 用途 |
| --- | --- | --- |
| `Health` / `MaxHealth` | `>= 0`，`Health <= MaxHealth` | 生命值与上限；负向 Effect 归零触发单次 `OnDeathRequested` |
| `Stamina` / `MaxStamina` | `>= 0`，`Stamina <= MaxStamina` | 闪避、翻滚、弹反、交战冲刺消耗；脱战冲刺免耗耐 |
| `Posture` / `MaxPosture` | `>= 0`，`Posture <= MaxPosture` | 架势与上限；归零派生 `State.Status.Executable` 并触发 `KnockDown` |
| `AttackPower` | `>= 0` | 基础攻击力；动作只配倍率，装备与 Buff 经 GAS 聚合修正 |
| `Defense` | `>= 0` | 普通生命伤害的固定减伤值（不影响架势伤害与处决） |
| `CriticalChance` | `0 ~ 100`（%） | 普通生命伤害暴击概率 |
| `CriticalDamage` | `>= 100`（%） | 暴击总伤害倍率百分比（如 `150` 表示 `1.5x`） |

宏 `ESCAPE_ATTRIBUTE_ACCESSORS` 为每项属性生成 `Get*Attribute()`、`Get*()`、`Set*()`、`Init*()` 访问器。另对外暴露 `OnHealthChanged`、`OnStaminaChanged`、`OnPostureChanged`、`OnDeathRequested` 四个动态多播委托。

## 二、四道回调的分工边界

当前代码把“写入前钳制”、“统一状态不变量”与“瞬时负向 Effect 事件”严格拆开，避免重复广播或漏同步：

```text
GameplayEffect / SetNumericAttributeBase 修改属性
        ↓
PreAttributeChange / PreAttributeBaseChange
  └─ 统一调用 ClampAttributeValue()：有限值检查、非负、Current <= Max、双暴边界
        ↓
属性写入完成
        ↓
PostAttributeChange（单一状态不变量中心）
  ├─ MaxHealth / MaxStamina / MaxPosture 收缩时同步钳制当前值（抬升上限不白嫖回血）
  ├─ 广播 OnHealthChanged / OnStaminaChanged / OnPostureChanged（覆盖 GE、装备、F6 调优台与复活）
  ├─ 复活路径将 Health 恢复至 > 0 时复位 bDeathRequestedBroadcast
  └─ 按 Posture <= 0 && MaxPosture > 0 同步增删 State.Status.Executable，并更新 bPostureDepleted
        ↓（仅瞬时 GE 执行路径）
PostGameplayEffectExecute
  ├─ Health 因负向 Effect 归零且 !bDeathRequestedBroadcast → 置锁并广播一次 OnDeathRequested
  └─ Posture 受到负向修改且尚未处于 bPostureDepleted 耗尽态 → 通知 PostureRecoveryComp 刷新延迟
```

> **为什么需要 `bPostureDepleted` 守卫（2026-12-08 根治）**：若目标架势已经为 `0` 且玩家继续连击，旧代码每次受击都会重置 `2.0s` 恢复延迟，导致敌人永远停在 `State.Status.Executable` 呆坐不还手。引入 `bPostureDepleted` 后，0 架势下持续受击不再无限刷新计时器；同时倒地起身时也会主动回满架势解除该锁。

## 三、三类战斗结算公式与 `UEscapeCombatExecutionCalculation`

文件：[EscapeGameplayEffectTypes.h](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayEffectTypes.h)、[EscapeGameplayEffectTypes.cpp](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayEffectTypes.cpp)

1. **普通生命伤害**（入口 `ASC::ApplyAttackEffectToTarget`）：
   - 攻击者 ASC 创建 `UEscapeCombatInstantEffect` Spec，传入动作倍率 `Data.SetByCaller.DamageMultiplier`（不再接受固定普通伤害覆盖值）。
   - 执行器通过 GAS 属性捕获读取攻击者 `AttackPower`、`CriticalChance`、`CriticalDamage`（天然包含装备与 Buff 聚合修正）及目标 `Defense`：
     ```text
     基础伤害 = max(攻击者 AttackPower × 动作 DamageMultiplier − 目标 Defense, 0)
     若命中暴击（CriticalChance%）→ 最终伤害 = 基础伤害 × (CriticalDamage / 100)
     ```
2. **架势伤害**（同次攻击可并行提交）：
   - 通过 `Data.SetByCaller.PostureDamage` 独立扣减目标 `Posture`，**不套用攻防与暴击公式**；即便生命伤害被防御减为 0，仍可削减架势。
3. **处决伤害**（专用入口 `ASC::ApplyExecutionDamageToTarget`）：
   - 通过 `Data.SetByCaller.ExecutionDamage` 直接输出生命扣减，不走普通攻防暴击公式（普通目标默认 `10000`，Boss 为目标 `MaxHealth × 15%`）。

**统一无敌门禁**：`UEscapeCombatExecutionCalculation` 在输出任何数值前检查目标是否带有 `State.Status.Invincible`；一旦命中无敌，本次生命/架势/耐力输出全部跳过。因此自身动作耗耐不能走这个执行器（见下节 `UEscapeStaminaCostEffect`）。

## 四、项目全部 9 个 GameplayEffect 一览

| GameplayEffect 类 | DurationPolicy | 核心职责与设计要点 |
| --- | --- | --- |
| `UEscapeCombatInstantEffect` | `Instant` | 挂载 `UEscapeCombatExecutionCalculation`，承担攻击扣血、削韧与处决结算 |
| `UEscapePostureRecoveryEffect` | `Instant` | 通过 `Data.SetByCaller.PostureRecovery` 正向恢复架势，走 AttributeSet 回调自动移除 `Executable` |
| `UEscapeHealthRecoveryEffect` | `Instant` | 药水与任务生命同步恢复统一入口，自动钳制至 `MaxHealth` 并刷新 HUD |
| `UEscapeStaminaCostEffect` | `Instant` | `ASC::ConsumeStamina()` 专用自身耗耐，**不经过攻击执行器，因此不受 `State.Status.Invincible` 拦截**（解决闪避/弹反无敌帧内无法扣耐的边界问题） |
| `UEscapeEquipmentBonusEffect` | `Infinite` | 11 槽装备常驻 7 维属性 Additive 加成（`Data.SetByCaller.Equipment.*`），每槽独立持有 `FActiveGameplayEffectHandle` 幂等穿脱 |
| `UEscapeStunEffect` | `HasDuration` | 通过 `Data.SetByCaller.StunDuration` 控制时长并**唯一授予 `State.Debuff.Stun`**（直接驱动 `CharacterAnimInstance::bIsStunned`） |
| `UEscapeDeadEffect` | `Infinite` | **唯一授予 `Action.State.Dead`**，持续至复活调用 `ResetPassiveReactionsForRespawn` 移除句柄 |
| `UEscapeEnemyStatScaleEffect` | `Infinite` | 自由区刷怪器按 `HealthScaleMultiplier` / `AttackPowerScaleMultiplier` 单次缩放精英敌人属性 |
| `UEscapeQuestAttributeRewardEffect` | `Infinite` | 任务永久最大生命奖励（Additive 叠加，与装备槽位句柄完全隔离，换装重算绝不丢失） |

> **UE 5.7 工程避坑（2026-12-08 实测）**：在 C++ `UGameplayEffect` 构造函数（CDO 初始化期）中**禁止**调用 `AddComponent<UTargetTagsGameplayEffectComponent>()`（内部空名 `NewObject` 会触发致命断言），必须改用 `CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(...)` 配合 `SetAndApplyTargetTagChanges(...)` 并加入 `GEComponents`。

## 五、架势恢复组件与阈值滞回

文件：[CombatPostureRecoveryComponent.h](../../../Source/EscapeGame/Combat/GAS/CombatPostureRecoveryComponent.h)

`UCombatPostureRecoveryComponent` 现在同时承担两项职责：
1. **带命名暂停锁的延迟恢复**：通过 `AddRecoveryPauseReason(FName)` / `RemoveRecoveryPauseReason(FName)` 隔离 `"KnockDown"` 与 `"Execution"` 等多来源暂停原因，杜绝两个流程互相提前解封；恢复时经 `ASC->ApplyPostureRecoveryEffect` 写回 GAS。
2. **破势与倒地重臂滞回**（原位于已退役的 `StateMachineComponent`）：维护 `bHitBreakTriggered` 与 `bKnockDownArmed`，通过 `EnsurePostureThresholdDelegateBound(Profile, InitialPostureOverride)` 支持受击前基线初始化（防止首次受击惰性绑定漏判）；仅当架势恢复至严格高于阈值（`>`）时重臂下一轮破势/倒地资格。

## 这一章读完后应该能回答

1. `PostAttributeChange` 与 `PostGameplayEffectExecute` 在当前项目里为什么这样分工？
2. 为什么自身耐力消耗要单独建一个 `UEscapeStaminaCostEffect`，而不能复用 `UEscapeCombatInstantEffect`？
3. 装备加成与任务永久生命加成分别用什么 GE，为什么不会在换装时互相覆盖？
4. `bPostureDepleted` 解决了什么实战死锁？
5. 在 UE 5.7 的 C++ `UGameplayEffect` 构造函数里添加 `UTargetTagsGameplayEffectComponent` 要注意什么？

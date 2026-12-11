# 03 GameplayAbility、Montage 与动画事件

这一章解释现行战斗管线中 **Ability 如何分双轨继承、Montage 如何异步预加载、动画通知如何经心跳窗口与 `AttackRuntime` 驱动命中结算**。核心原则始终不变：**动作时间点属于动画，生命周期与规则属于 Ability，几何采样属于 AttackRuntime。**

## 一、双轨 Ability 基类架构

### 1. 主动能力基类：`UEscapeGameplayAbility`

文件：[EscapeGameplayAbility.h](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayAbility.h)、[EscapeGameplayAbility.cpp](../../../Source/EscapeGame/Combat/GAS/EscapeGameplayAbility.cpp)

所有玩家与敌人的主动战斗能力（`Ability.Combat.*`）均继承 `UEscapeGameplayAbility`（`InstancedPerActor`），集中获得以下基础设施：

- **硬控与死亡基类门禁**：构造函数统一配置 `ActivationBlockedTags`（`Action.State.Dead`、`State.Debuff.{Stun,Knockdown,HitBreak,Parried}`、`State.Status.Blocking`），并在 `CanActivateAbility` 中以 `CombatActionArbiterComponent` 为唯一权威。
- **两阶段原子切招标签预检**：重写 `DoesAbilitySatisfyTagRequirements`，在 Arbiter 执行切招预检时忽略即将被取消的同层主动动作标签，同时严格保留硬控与封锁标签校验。
- **`ScopeLockCount` 延迟收尾守卫**：`EndAbility` 标记为 `override final`——检测到 GAS `ScopeLockCount > 0` 或子类 `ShouldDeferEscapeAbilityEnd()` 返回真时透传给 GAS 延迟队列；解锁后在 `bEndingEscapeAbility` 防重入守卫下按序调用 `OnEscapeAbilityEnd` → `Super::EndAbility` → `OnEscapeAbilityPostEnd`，根治永久激活死锁。
- **零卡顿异步 Montage 预加载**：`OnGiveAbility` 收集子类 `GatherPreloadMontagePaths` 并通过 `FStreamableManager` 发起异步预加载（`OnRemoveAbility`/`BeginDestroy` 对称释放句柄），`ResolvePreloadedMontage` 优先命中内存缓存，仅在异步未完成时回退同步加载。
- **统一 Montage 与近战模板**：封装 `CreateAbilityMontageTask`、`StopAbilityMontageTask`（默认走 `TaskOwnerEnded()` 正确停播归属 Montage）、`NotifyArbiterAbilityActivated`、`NotifyArbiterBlendOut`、`AlignAvatarFacingForAttack` 及面向 [IEscapeCombatWeaponProvider](../../../Source/EscapeGame/Interfaces/EscapeCombatWeaponProvider.h) 的 `ValidateActiveMontageDetectionWindow` / `BeginWeaponMeleeDetection` / `EndWeaponMeleeDetection` / `EndWeaponAttack`。

### 2. 被动反应能力：直接继承 `UGameplayAbility`

`UEscapeHitReactAbility`、`UEscapeStunAbility`、`UEscapeKnockDownAbility`、`UEscapeDeathAbility` **不继承 `UEscapeGameplayAbility`**，而是直接继承引擎 `UGameplayAbility` 并归属 `Ability.Reaction.*` 标签族：
- 原因一：避免在已被施加硬控/死亡标签时被 `UEscapeGameplayAbility` 的 `ActivationBlockedTags` 反向拦截（例如倒地中被致死抢占）；
- 原因二：主动能力或仲裁器执行 `CancelAbilitiesWithTag(Ability.Combat)` 时绝不会误杀正在进行的被动受击/倒地/死亡演出。

## 二、动画通知与心跳窗口管线（已取代旧 `UAN_CombatTrace`）

旧版通过 `UAN_CombatTrace` 在 Ability 内直接做单帧前向 Sweep 的路径已被实例隔离的武器轨迹管线取代（历史 `AN_CombatTrace` 仅保留资产兼容，不再作为现行主线）：

```text
Montage 动画通知（携带 SourceMesh / Animation / MontageInstanceId / 可选 HitboxChannelName）
  ├─ UANS_MeleeWeaponDetection（Branching Point）
  │    → UCombatWindowComponent 心跳登记（支持同 Montage 多部位通道并发重叠）
  │    → ASC::OnMeleeDetectionWindowBegin/End & OnMeleeDetectionChannelWindowBegin/End
  │    → Ability 校验 MontageInstanceId → UEscapeAttackRuntimeComponent 启停检测器
  │    → UEscapeMeleeWeaponDetector（双骨胶囊体 / 单骨球形扫掠）产生候选命中
  │    → AttackRuntime 校验身份/阵营/去重 → FEscapeAttackHitResolver 结算 GAS
  ├─ UANS_ComboWindow（Queued，避免同帧 Branching Point 冲突）
  │    → UCombatWindowComponent 转发连段输入窗口开关 → 驱动 ActionRequestComponent 双门控
  ├─ UANS_CombatWindow
  │    → 转发 DodgeCancel / DodgeIFrame / Parry / MoveCancel / SuperArmor / AI.ComboBranch 等窗口
  ├─ UAN_ExecutionHit
  │    → ASC::NotifyExecutionHit → UEscapeExecutionAbility 单次提交处决伤害
  └─ UAN_UsePotion / UAN_ApplyBuff
       → ASC::NotifyPotionCommit / NotifyBuffCommit → 校验 FGuid 预留并单次扣减与生效
```

- **核心安全不变量**：攻击身份（`FGuid`）与轨迹采样历史全部保存在运行时 `UEscapeAttackRuntimeComponent` 实例中，绝不存入多角色共享的 `AnimNotifyState` 资产；`EndDetection` 关闭当前窗口但保留本段去重集合，`EndAttack` 先作废身份再停止检测；换装、取消、切段或死亡均由 `CombatWindowComponent` 与 `AttackRuntime` 对称清场，杜绝幽灵 Hitbox。

## 三、现行玩家核心主动 Ability 速览

### 1. 轻攻击连招（`UEscapeLightComboAbility`）
文件：[EscapeLightComboAbility.h](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.h)
- 维护 `Segment 0 ~ 3` 四段动作，默认关闭第四段循环（`bLoopLightCombo = false`）以保护重击终结窗。
- 起手与换段调用 `AlignAvatarFacingForAttack()` 对齐锁定目标或移动方向；段间不预停旧 Montage，交由 `DefaultSlot` 按 `BlendIn` 原生等权交叉淡化；`HandleLightComboInput()` 返回布尔值防止未开窗时吞键。
- 连段窗口与 `MoveCancel` 经 `CombatWindowComponent` 与 `ActionRequestComponent` 的 `AllowLatch`/`AllowEmit` 双门控衔接，收招 `MoveCancel` 开放轻重击重开。

### 2. 独立重击与 `L2` 战技架势（`UEscapePowerAttackAbility` / `UEscapeStanceAbility`）
- `R2` 独立触发 `UEscapePowerAttackAbility`（`BP_GA_PowerAttack_Yuno` 已关闭旧长按与 `bRequirePowerAttackReadyTag=False`），活跃期保留 `BlockAbilitiesWithTag` 防止被轻击抢占。
- 按住 `L2` 激活 `UEscapeStanceAbility`（授予 `Action.State.Stance`、移动减速 `0.65x`），期间按 `R1`/`R2` 派生强化战技（强化重击默认伤害倍率 `+0.35`、削韧 `+15`）。

### 3. 闪避、独立翻滚与空中跳劈（`UEscapeDodgeAbility` / `UEscapeRollAbility` / `UEscapeAirAttackAbility`）
- 单按 `IA_Dodge`（`LeftAlt`）即零延迟闪避；支持双击升格翻滚与第 34 帧后接跑（`QueueDodgeRunHandoff`）；`IA_Roll` 也可直接触发独立八向翻滚。
- 闪避/翻滚耗耐走独立 `ASC::ConsumeStamina()`（`UEscapeStaminaCostEffect`），不受无敌帧拦截；`DodgeIFrame` 窗口跨蒙太奇升格翻滚时，`CombatWindowComponent` 重发开启通知并在切入翻滚时显式关闭旧实例窗口，确保重叠无敌帧不丢失。
- 空中按 `R1` 触发 `UEscapeAirAttackAbility` 三段跳劈，已补齐 `MoveCancel` 窗口。

### 4. 消耗品与增益道具（`UEscapeDrinkPotionAbility` / `UEscapeBuffAbility`）
- 两者共享 `UInventoryComponent` 的统一 `FGuid` 异步预留事务：`UEscapeBuffAbility` 重写 `CanActivateAbility` 校验 `ASC->HasPendingBuffAction()`，避免空载荷误打断当前动作；在 `AN_UsePotion` / `AN_ApplyBuff` 提交帧才扣除实物库存并执行 `UItemDefinition::ApplyCommittedEffect`；帧前被打断由 `CancelConsumableUse` 无损回滚预留。

## 这一章读完后应该能回答

1. 为什么 `UEscapeGameplayAbility::EndAbility` 要设为 `override final` 并引入 `ScopeLockCount` 与 `OnEscapeAbilityEnd/PostEnd`？
2. 为什么 4 项被动反应能力必须直接继承 `UGameplayAbility` 而不是 `UEscapeGameplayAbility`？
3. 攻击身份与武器轨迹历史为什么绝对不能存在 `UANS_MeleeWeaponDetection` 里？
4. 为什么连段窗口 `ANS_ComboWindow` 采用 Queued 通知而不是和检测窗口共用 Branching Point？
5. Dodge 升格为 Roll 时，重叠的 `DodgeIFrame` 是怎么保证不丢失无敌的？

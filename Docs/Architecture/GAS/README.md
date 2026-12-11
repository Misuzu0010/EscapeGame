# EscapeGame GAS 代码导读

最后更新：2026-12-11

这组文档是面向当前项目源码的 GAS 现行代码导读，按 `2026-12-11` 代码库与资产实况重写（已同步 4 层战斗 FSM、10 维属性与攻防暴击结算公式、主动/被动双轨 Ability、`AttackRuntime` 多部位检测、Boss 战术大脑、`F` 键独占处决以及旧 `UStateMachineComponent` / `UEscapeCombatComponent` / `UAttributeComponent` 退役）。

阅读时先建立**“谁管理意图与仲裁、谁编排动作、谁检测命中、谁真正改数值、谁执行被动受击反应”**的分层直觉，再对照 C++ 源码会轻松很多。完整战斗职责边界另见 [战斗运行时职责](../Combat/combat_runtime_overview.md)，历史演变见 [项目技术迭代过程](../../History/project_technical_evolution.md)。

[返回架构索引](../README.md) · [返回文档导航](../../README.md)

## 先记住一张图

```text
玩家输入 / Boss 战术大脑 + 行为树请求
        ↓
4 层 FSM：ActionRequestComponent（双门控预输入）
        → CombatActionArbiterComponent（唯一主态与优先级仲裁）
        ↓
主动 GameplayAbility（继承 UEscapeGameplayAbility）
        ↓
播放 Montage，AnimNotifyState 经 CombatWindowComponent 心跳同步窗口
        ↓
UEscapeAttackRuntimeComponent + UEscapeMeleeWeaponDetector（单/多部位轨迹与去重）
        ↓
FEscapeAttackHitResolver（阵营过滤、弹反拦截、统一结算入口）
        ↓
ASC 创建 UEscapeCombatInstantEffect Spec
        ↓
UEscapeCombatExecutionCalculation（捕获攻防双暴 / 独立架势 / 独立处决）
        ↓
UEscapeAttributeSet（10 维属性 Clamp、Executable 标签、死亡事件、bPostureDepleted 守卫）
        ↓
ASC::DispatchDamageReaction → 被动反应 Ability（Ability.Reaction.*，直接继承 UGameplayAbility）
        + UCombatPostureRecoveryComponent（命名暂停与架势滞回）
```

一句话概括当前项目：

> **FSM 管“能不能启动或取消动作”，主动 Ability 管“动作生命周期与窗口编排”，AttackRuntime/HitResolver 管“几何命中与去重”，GameplayEffect/Execution 管“攻防暴击与状态标签”，AttributeSet 管“唯一数值真相与不变量”，被动 Reaction Ability 管“受击、破势、眩晕、倒地与死亡演出”。**

## 建议阅读顺序

1. [01-角色与ASC.md](01-角色与ASC.md)：玩家、敌人与 Boss 的组件树、10 项主动 + 4 项被动能力授予及 4 层 FSM 入口。
2. [02-属性与GameplayEffect.md](02-属性与GameplayEffect.md)：10 维属性、四道回调分工、攻防暴击公式与全部 9 个 GameplayEffect。
3. [03-Ability与动画事件.md](03-Ability与动画事件.md)：主动/被动双轨继承基类、异步预加载、`ANS_MeleeWeaponDetection`/`ANS_ComboWindow` 与 `AttackRuntime` 链路。
4. [04-敌人Boss与AI桥接.md](04-敌人Boss与AI桥接.md)：普通小怪、Boss 战术大脑 + 薄行为树、RootMotion 偏航补偿、多部位判定与遭遇编排。
5. [05-特殊状态与处决.md](05-特殊状态与处决.md)：独立重击与 `L2` 架势、弹反后摇、被动反应体系与 `F` 键独占处决闭环。
6. [06-调试测试与常见误区.md](06-调试测试与常见误区.md)：`109/109` 自动化测试、排查链路、`F6` 实时调优台与实战踩坑总结。

## 当前代码的七个核心对象

| 对象 | 你可以把它理解成 | 当前项目中的主要文件 |
| --- | --- | --- |
| `UCombatActionArbiterComponent` | 战斗主态与优先级总仲裁（`Level 1 被动 > Level 2 主动`） | `Combat/FSM/CombatActionArbiterComponent.*` |
| `UEscapeAbilitySystemComponent` | GAS 交通枢纽 + 被动反应统一路由器 | `Combat/GAS/EscapeAbilitySystemComponent.*` |
| `UEscapeAttributeSet` | 10 维战斗属性的唯一账本与不变量中心 | `Combat/GAS/EscapeAttributeSet.*` |
| `UEscapeGameplayAbility` | 主动战斗 Ability 基类（ScopeLock、预加载、原子切招） | `Combat/GAS/EscapeGameplayAbility.*` |
| `UCombatReactionProfileDataAsset` + `Ability.Reaction.*` | 数据驱动的被动受击/破势/弹反/倒地/死亡/受处决体系 | `Combat/CombatReactionProfileDataAsset.*`、`Combat/GAS/Abilities/Escape{HitReact,Stun,KnockDown,Death}Ability.*` |
| `UEscapeCombatInstantEffect` + 其余 8 项 GE | 攻防暴击、架势、回血、耗耐、装备、眩晕、死亡、精英/任务加成 | `Combat/GAS/EscapeGameplayEffectTypes.*` |
| `UEscapeAttackRuntimeComponent` + `ANS_MeleeWeaponDetection` | 实例隔离的攻击身份、多部位轨迹检测与去重管线 | `Combat/Attack/EscapeAttackRuntimeComponent.*`、`Combat/Animation/ANS_MeleeWeaponDetection.*` |

## 四条必须分清的边界

1. **属性是唯一真相，不设镜像**：历史 `UAttributeComponent` 已于 `2026-11-13` 删除，历史 `UStateMachineComponent` / `UEscapeCombatComponent` 已于 `2026-12-08` 物理删除。生命、耐力、架势、攻防双暴全部由 `UEscapeAttributeSet` 维护，HUD、冲刺、装备与道具统一订阅/经 GAS 读写。
2. **动画 Notify 只发脉冲，不算伤害**：`UANS_MeleeWeaponDetection`、`UANS_ComboWindow`、`UANS_CombatWindow`、`UAN_ExecutionHit`、`UAN_UsePotion`、`UAN_ApplyBuff` 只携带 `MontageInstanceId` 与来源信息向上转发；命中判定、去重、消耗品扣减和伤害结算均由对应 Ability 与 AttackRuntime 负责。
3. **主动与被动 Ability 双轨隔离**：主动战斗能力继承 `UEscapeGameplayAbility` 并受硬控/死亡 `ActivationBlockedTags` 门禁约束；4 项被动反应能力直接继承 `UGameplayAbility` 并归属 `Ability.Reaction.*`，既不会被主动能力门禁反锁，也不会被 `CancelAbilitiesWithTag(Ability.Combat)` 误杀。
4. **AI 只做战术决策，不越权扣血**：Boss 的 `UBossTacticalBrainComponent` + 薄行为树只决定选哪招、何时逼近/绕行，实际动作执行、霸体、受击打断与伤害完全走 4 层 FSM + GAS 管线。

## 用一次 Boss 攻击串起现行代码

```text
BTService_BossTacticalEval (10Hz) → UBossTacticalBrainComponent（选招/读指令）
  ↓ BTTask_BossSelectMove → BTTask_BossApproachAndFace（22°对准，无胶囊半径死区）
BTTask_ActivateCombatAbility → TryActivateAbilitiesByTag(Ability.Combat.BossAttack)
  ↓
UEscapeBossAttackAbility::ActivateAbility
  ├─ 播放招式 Montage，60Hz 追踪 TargetYaw + AnimRootYawDeg（RootMotion 偏航补偿）
  └─ 在 AttackRuntime 创建 FGuid 攻击实例
  ↓
UANS_MeleeWeaponDetection::NotifyBegin（携带 MontageInstanceId + HitboxChannelName）
  ↓ CombatWindowComponent 心跳登记 → ASC::OnMeleeDetectionChannelWindowBegin
UEscapeBossAttackAbility 挂载对应部位（Axe/LeftHand/DragonHead/Foot）检测器 + 锁死朝向
  ↓
UEscapeMeleeWeaponDetector 产生候选命中 → AttackRuntime 校验身份/阵营/去重
  ↓
FEscapeAttackHitResolver（先查目标 Parry，未拦截则调用 ASC::ApplyAttackEffectToTarget）
  ↓
UEscapeCombatInstantEffect → UEscapeCombatExecutionCalculation（攻防暴击 + 独立架势）
  ↓
UEscapeAttributeSet（Clamp、Executable、OnDeathRequested、bPostureDepleted）
  ↓
目标 ASC::DispatchDamageReaction → 路由至 HitReact / KnockDown / Death 被动能力
```

## 当前验证边界

截至 `2026-12-11`，这套 GAS + 4 层 FSM 架构已完成 `EscapeGameEditor` 冷编译（`0` 错 `0` 警）、`-NullRHI` 全域自动化 **`109/109` 通过**，以及在 `/Game/Maps/L_AltusPlateau` 中的多轮 PIE 实机单局验证（含普通小怪与葛孚亚 Boss 战、破势倒地恢复、三阶段与 `F` 键处决）；阶段 C 延后项（独立打包运行、跨会话存档写盘、商人商店）另见 [亚坛阶段 B 日志](../../DevelopmentLogs/2026-12-11-altus-plateau-phase-b-gameplay-loop.md)。

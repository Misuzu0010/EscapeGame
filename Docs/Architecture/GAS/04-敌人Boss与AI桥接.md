# 04 敌人、Boss 与 AI 到 GAS 的桥接

这一章把**普通近战敌人**、**数据驱动 Boss 战术大脑**与**关卡遭遇编排**如何接入 GAS 串起来。更完整的 Boss 战术状态机、葛孚亚资产与刷怪架构另见 [Boss AI 与敌人体系架构](../AI/boss_and_enemy_ai_overview.md)。

## 一、敌人继承层次与 GAS 装配

文件：[AICharacter_1.h](../../../Source/EscapeGame/AI/AICharacter_1.h)、[EscapeMeleeEnemyCharacter.h](../../../Source/EscapeGame/AI/Enemies/EscapeMeleeEnemyCharacter.h)、[EscapeBossCharacter.h](../../../Source/EscapeGame/AI/Boss/EscapeBossCharacter.h)

```text
AAICharacter_1（实现 IAbilitySystemInterface / IEscapeCombatDamageable / IEscapeCombatTargetable）
  ├─ UEscapeAbilitySystemComponent + UEscapeAttributeSet（蓝图类默认值直接配置 10 维属性）
  ├─ UCombatPostureRecoveryComponent + UCombatReactionProfileDataAsset* ReactionProfile
  ├─ 4 层 FSM（ActionRequestComp / CombatWindowComp / CombatArbiterComp）+ AttackRuntimeComp
  ├─ 胶囊体与骨骼网格忽略 ECC_Camera（防近身顶偏第三人称镜头）
  ├─ AEscapeMeleeEnemyCharacter（普通持械小怪：武器/剑鞘挂载与中断清窗）
  └─ AEscapeBossCharacter（挂载 UBossTacticalBrainComponent，默认开启常驻基础韧性）
```

历史 `UAttributeComponent` 已物理删除。敌人生命、架势、攻防双暴全部以 `UEscapeAttributeSet` 为唯一事实来源，初始数值在蓝图类默认值（或“敌人初始属性”详情定制面板）直接编辑；自由区精英敌人由 `AFreeRoamEnemySpawner` 在 `SpawnActorDeferred` 期经 `UEscapeEnemyStatScaleEffect` 单次施加 `MaxHealth`/`AttackPower` 倍率。

## 二、敌人受击与死亡：严格区分“真实击杀”与“非致死销毁”

```text
攻击方 FEscapeAttackHitResolver → ASC::ApplyAttackEffectToTarget(敌人 ASC)
  ↓
UEscapeAttributeSet（Clamp、Executable、Health 归零单次广播 OnDeathRequested）
  ↓
ASC::DispatchDamageReaction
  ├─ Boss 普通 Hit（bRouteNormalHitToAdditiveReaction=true）
  │    → OnAdditiveHitReactionRequested（AdditiveSlot 晃动，不进入 HitReact 僵直，不清空战术计划）
  └─ 破势 / 弹反后摇 / 倒地 / 眩晕 / 死亡
       → 路由至 Ability.Reaction.*，并广播 Arbiter::OnPassivePreempted（清空 AI 待发计划、打断近战检测）
  ↓（致死时）
UEscapeDeathAbility（施加 UEscapeDeadEffect + 播放站立/倒地死亡蒙太奇）
  + AAICharacter_1::HandleDeath（停止移动与 AI、关碰撞、广播 OnEnemyDefeated）
```

> **重要工程契约**：`UEnemyLootDropComponent`、`AFreeRoamEnemySpawner` 与任务击杀统计**只监听 `AAICharacter_1::OnEnemyDefeated`**，绝不监听 `OnDestroyed`。这样在 Boss 遭遇重置或关卡卸载销毁敌人时，绝不会误刷战利品、误记击杀或误算刷怪冷却。

## 三、普通近战小怪如何桥接 GAS

- **攻击能力**：[EscapeEnemyMeleeAbility.h](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeEnemyMeleeAbility.h) 复用 `UEscapeGameplayAbility` + `AttackRuntime` + `ANS_MeleeWeaponDetection` 管线；内置 `WindupTurnRateDegPerSec = 240°/s` 的 60Hz 前摇追踪（带 `ExtractRootMotionFromTrackRange(0, Position)` 偏航补偿），并在 `HandleDetectionBegin` 触发瞬间锁死朝向，兼顾瞄准精度与玩家闪避/弹反公平性。
- **亚坛自由区无感知控制器**：[AltusEnemyAIController.h](../../../Source/EscapeGame/AI/Spawning/AltusEnemyAIController.h) 直接继承 `AAIController` 且**不挂载 `UAIPerceptionComponent`**，保证黑板 `TargetActor`、`bIsReturningHome`、`HomeLocation` 唯一由 `BTService_UpdateCombatTarget` 与受门禁保护的受击仇恨维护，彻底杜绝感知事件打断软脱战 `ReturnHome`。

## 四、Boss 战术大脑 + 薄行为树 + 数据驱动攻击能力

旧版“把 E02 权重表硬塞进行为树节点、用 `UAN_CombatTrace` 扫目标”已被法环式数据驱动架构取代：

```text
BTService_UpdateCombatTarget + BTService_BossTacticalEval (10Hz)
  → UBossTacticalBrainComponent（读取 UBossCombatProfile DataAsset）
     · 阶段过滤 + 距离/夹角筛选 + SetCoolTime 冷却降权 + 防连续复读
     · 公开状态公平“读指令”（拟人反应延迟 + 概率 + 独立规则冷却）
     · afterActOdds 招后对峙 + 监听 Arbiter::OnPassivePreempted 触发 Replan
  → 薄行为树（BT_Boss_Godefroy）
     · BTTask_BossSelectMove → BTTask_BossApproachAndFace → BTTask_ActivateCombatAbility
     · BTTask_BossCombatStrafe（切线绕行维持中距）
  → UEscapeBossAttackAbility（单一数据驱动能力）
     · 多部位 FBossHitboxChannel（双骨胶囊 / 单骨球形）并发挂入 AttackRuntime 共享去重
     · AreaSphere 全向冲击波 + 60Hz 贴身内圈协同扫掠
     · 60Hz TurnSpeedSegments 前摇追踪（对准 TargetYaw + AnimRootYawDeg 防法环旋身倒冲）+ 判定窗锁向
     · 局部/整招 Window.Combat.SuperArmor + Window.AI.ComboBranch 招中无缝派生
```

- **大体型 Boss 朝向与停步关键契约（2026-12-07 根治）**：
  1. `BTTask_BossApproachAndFace` 将选招宽扇区 `MaxHalfAngle` 与起手对准容差解耦（`ApproachFaceToleranceDeg = 22°`），仅全周 AOE 或显式身后招免转正；
  2. 寻路使用 `FAIMoveRequest` 显式关闭 `ReachTestIncludesAgentRadius` 与 `ReachTestIncludesGoalRadius`，消除大胶囊体（`R=72cm`）叠加产生的贴边罚站死区；
  3. 招中追踪必须补偿动画 `[0, Position]` 累计 RootMotion 偏航角，只旋第 0 帧瞄准轴，绝不抹平动作自带蓄力旋身。

## 五、遭遇编排与三阶段转场桥接

- **`UCombatEncounterDirector`**（测试沙盒 `BattleScene`）与 **`ABossArenaController`**（正式关卡 `L_AltusPlateau`）负责 Boss 延迟生成、阶段管理与玩家战败重置。
- **三阶段与硬控/处决协同**：`EnterBossPhase3()` 检查 `State.Lock.PhaseTransition` 并主动避让 Boss 倒地/硬控态；处决与转阶段共享 `State.Lock.PhaseTransition` 与 `State.Lock.DeathDeferred` 协同锁，防止处决中途被转阶段打断或触发重复移除锁警告。

## 这一章读完后应该能回答

1. 为什么敌人掉落与刷怪冷却只能绑定 `OnEnemyDefeated`，而不能绑定 `OnDestroyed`？
2. 为什么 Boss 战术大脑能完全独立于 `EMasterCombatState`，不破坏 4 层 FSM？
3. 为什么法环系大体型 Boss 的招中转向必须追踪 `TargetYaw + AnimRootYawDeg`？
4. Boss 常驻基础韧性（`bRouteNormalHitToAdditiveReaction`）如何防止玩家轻击无限打断起手，同时保留破势/弹反/倒地打断权？
5. `AAltusEnemyAIController` 为什么刻意不挂载 `UAIPerceptionComponent`？

# Boss AI 与敌人体系架构

整理日期：2026-12-11。

本文梳理 EscapeGame 敌人继承层次、参照《艾尔登法环》构建的数据驱动 Boss 战术大脑、多部位近战判定与 RootMotion 追踪机制、「接肢」葛孚亚（`c4750`）全套战斗与渲染资产架构，以及亚坛高原自由区刷怪与遭遇编排体系。

[返回架构索引](../README.md) · [战斗运行时](../Combat/combat_runtime_overview.md) · [GAS 敌人与 AI 桥接](../GAS/04-敌人Boss与AI桥接.md) · [亚坛关卡与玩法闭环](../World/altus_plateau_level_and_gameplay_loop.md)

## 1. 角色继承与组件职责

| 类型 | 继承关系 | 核心职责 | 源码入口 |
| --- | --- | --- | --- |
| `AAICharacter_1` | `ACharacter` + `IAbilitySystemInterface` / `IEscapeCombatDamageable` / `IEscapeCombatTargetable` | 敌人公共基类：持有 ASC、`UEscapeAttributeSet`、`UCombatPostureRecoveryComponent`、4 层 FSM 组件、`AttackRuntimeComp` 与 `ReactionProfile`；胶囊体/骨骼网格忽略 `ECC_Camera` 防顶偏镜头；死亡时广播 `OnEnemyDefeated`（区分真实击杀与非致死销毁） | [AICharacter_1.h](../../../Source/EscapeGame/AI/AICharacter_1.h) |
| `AEscapeMeleeEnemyCharacter` | `AAICharacter_1` | 普通持械近战敌人（如 `BP_Enemy_Katana`）：挂载武器/剑鞘静态网格，订阅 `CombatArbiterComp->OnPassivePreempted` 清理中断攻击窗口 | [EscapeMeleeEnemyCharacter.h](../../../Source/EscapeGame/AI/Enemies/EscapeMeleeEnemyCharacter.h) |
| `AEscapeBossCharacter` | `AAICharacter_1` | Boss 专属基类（如 `BP_Boss_Godefroy`）：挂载 `UBossTacticalBrainComponent`，构造默认开启常驻基础韧性（`Arbiter->bRouteNormalHitToAdditiveReaction = true`），避免轻击无限打断起手 | [EscapeBossCharacter.h](../../../Source/EscapeGame/AI/Boss/EscapeBossCharacter.h) |
| `UBossAnimInstance` | `UAnimInstance` | Boss 线程安全动画实例：`NativeUpdateAnimation` 采集世界速度/朝向 → `NativeThreadSafeUpdateAnimation` 计算 `ForwardSpeed`/`RightSpeed`/`GroundSpeed`/`bIsMoving`/`bIsDead`/`bIsPhase3` 驱动 `BS_Godefroy_Locomotion` | [BossAnimInstance.h](../../../Source/EscapeGame/AI/Boss/BossAnimInstance.h) |
| `AAltusEnemyAIController` | `AAIController` | 亚坛自由区敌人专用控制器：**不挂载 `UAIPerceptionComponent`**，保障 `TargetActor`/`bIsReturningHome`/`HomeLocation` 唯一由 `BTService_UpdateCombatTarget` 与受门禁保护的受击仇恨维护，杜绝感知回调打断软拴绳 `ReturnHome` | [AltusEnemyAIController.h](../../../Source/EscapeGame/AI/Spawning/AltusEnemyAIController.h) |

## 2. 法环式数据驱动 Boss 战术大脑与薄行为树

设计核心：**上层战术大脑只负责选招、读指令与对峙节奏，绝不污染 `EMasterCombatState`**；下层动作提交、霸体、破势、倒地、处决与死亡 100% 走既有 4 层 FSM + GAS 管线。

```text
BTService_UpdateCombatTarget + BTService_BossTacticalEval (10Hz)
  ↓ 写入 TargetActor / Distance / Angle / 计划/反制/对峙/硬控/三阶段黑板键
UBossTacticalBrainComponent（读取 UBossCombatProfile DataAsset）
  ├─ 招式筛选：Phase 2/3 过滤 + 距离/夹角门禁 + SetCoolTime 冷却降权 + 防连续复读
  ├─ 公平“读指令”：仅观测玩家公开状态（喝药/翻滚/近身贪刀等）+ 拟人反应延迟 + 概率 + 独立冷却
  ├─ 招中派生：监听 Window.AI.ComboBranch 实时裁决无缝派生下一招
  ├─ 招后对峙：按 afterActOdds 决策切线绕行或连攻
  └─ 被动联动：订阅 Arbiter::OnPassivePreempted 清空待发计划；OnAdditiveHitReactionRequested 播叠加晃动
  ↓
薄行为树（BT_Boss_Godefroy）
  ├─ BTTask_BossSelectMove       → 触发大脑加权选招并回写 bHasPlannedMove
  ├─ BTTask_BossApproachAndFace  → 步行/疾跑逼近、过近面朝后撤、原地 ±90°/±180° 或平滑转正
  ├─ BTTask_ActivateCombatAbility → 通过 GAS 激活 UEscapeBossAttackAbility
  └─ BTTask_BossCombatStrafe     → 招后切线绕行并维持理想中距（支持读指令反制即时打断）
```

### 大体型 Boss 逼近与起手对准关键契约（2026-12-07 根治）
- **选招宽扇区与起手对准容差解耦**：[BTTask_BossApproachAndFace.cpp](../../../Source/EscapeGame/AI/Tasks/BTTask_BossApproachAndFace.cpp) 新增 `ApproachFaceToleranceDeg = 22°` 与 `ResolveRequiredFaceHalfAngle()`，避免因招式选招扇区较宽（`75°~180°`）导致玩家绕侧后时 Boss 不转身直接砍空；仅自身圆心全周 AOE（`StormWhirlwind`）或显式身后招免转正。原地转体期间暂关 `bOrientRotationToMovement` 防刹车残速冲突；过近后撤时保持面朝玩家。
- **消除大胶囊体停步死区**：寻路使用 `FAIMoveRequest` 显式关闭 `ReachTestIncludesAgentRadius` 与 `ReachTestIncludesGoalRadius`（验收半径 `DesiredMaxRange * 0.78f`），避免 `72 cm` Boss 胶囊与 `34 cm` 玩家胶囊叠加超过招式射程导致反复 `AlreadyAtGoal` 罚站；非 `RequestSuccessful` 统一回退 `AddMovementInput` 平滑直走。

## 3. 数据驱动攻击能力：多部位判定、贴身内圈与 RootMotion 偏航补偿

文件：[EscapeBossAttackAbility.h](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBossAttackAbility.h)、[EscapeEnemyMeleeAbility.h](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeEnemyMeleeAbility.h)、[BossCombatTypes.h](../../../Source/EscapeGame/AI/Boss/BossCombatTypes.h)

1. **多部位并行近战通道（`FBossHitboxChannel`）**：
   - `ANS_MeleeWeaponDetection` 携带 `HitboxChannelName`（如 `Axe` / `LeftHand` / `DragonHead` / `LeftFoot`）；`UCombatWindowComponent` 与 `ASC::OnMeleeDetectionChannelWindowBegin/End` 支持同一 Montage 内多肢体窗口并发重叠与独立关闭。
   - `UEscapeAttackRuntimeComponent` 对同一攻击 `FGuid` 句柄并行挂载多个 `UEscapeMeleeWeaponDetector`（支持双骨骼胶囊体与 `EndSocket = NAME_None` 单骨骼球形扫掠），并共享同一 `SubmittedTargets` 去重集合。
2. **60Hz 贴身内圈协同扫掠与零物理挑飞**：
   - 解决大体型长柄武器贴脸内圈挥空问题（保留绕背与高空错层安全区）；`FCombatActionDefinition` 默认击退/挑飞冲量已归零，AI 受击不再注入 `AddImpulse` 破坏 RootMotion。
3. **RootMotion 累计偏航补偿（防法环旋身倒冲）**：
   - 法环系 Boss 动作的 `Root` 骨骼在蓄力旋身期自带 `45°~175°` 偏航旋转，而真实突进与落斧轴固定在 Frame-0 正面。`EscapeBossAttackAbility`（60Hz `TurnSpeedSegments` + `DefaultWindupTurnRateDegPerSec=220°/s` + `ComboBranchMinTurnRateDegPerSec=260°/s`）与 `EscapeEnemyMeleeAbility`（`WindupTurnRateDegPerSec=240°/s`）均通过 `ActiveMontage->ExtractRootMotionFromTrackRange(0.f, Position, ExtractContext)` 实时提取累计 `AnimRootYawDeg`，追踪目标改为 **`TargetYaw + AnimRootYawDeg`**，只旋第 0 帧瞄准轴；并在武器检测/攻击窗口激活瞬间强制锁死朝向，保证玩家闪避与弹反公平性。
4. **常驻基础韧性与局部霸体**：
   - `AEscapeBossCharacter` 常驻开启 `bRouteNormalHitToAdditiveReaction = true`（待机/走位期承受普通轻击仅播 `AdditiveSlot` 晃动，不触发僵直与战术重置）；出招期间结合 `bGrantDefaultSuperArmorDuringBrainMoves` 与 `Window.Combat.SuperArmor` 维持霸体；破势、弹反后摇、倒地、眩晕、处决与死亡仍按单调优先级正常打断。

## 4. 「接肢」葛孚亚（`c4750`）资产与渲染架构

全套资产独立位于 `/Game/AI/BOSS/Godefroy/`（完整保留旧 `/Game/AI/BOSS/BOSS_Gate_Keeper` 不改动），已在 `L_AltusPlateau`（`ABossArenaController`）与 `BattleScene`（`BP_CombatEncounter`）接入：

- **招式与反制配置（`DA_Boss_Godefroy_Profile`）**：**17 招完整招式池**（含 2026-12-08 新增的 `CloseDoubleSweep`、`QuickLeftSwipe`、`LeapingOverheadCleave`、`QuickAxeSlam`、`Phase3ChargingRampage`）+ **8 条读指令反制规则** + 4 向原地转向蒙太奇；9 招多部位动作已补齐 `HitboxChannels`，全部 13+ 招前摇 `TurnSpeedSegments` 按真实检测帧重配。
- **被动反应与处决配置（`DA_Reaction_Boss_Godefroy`）**：
  - `AM_Godefroy_KnockDown`：三段整合蒙太奇，已由 `SortMontageSectionsAndSave` 修正为严格升序（`Start(0.0s) → Loop(1.4s) → End(3.467s)`），彻底根治架势归零抽风死循环；
  - `AM_Godefroy_HitBreak`（`HitBreakDuration = 0.0` 自动播完）与 `AM_Godefroy_ParryStagger`（`BlockRecoveryDuration = 0.0` 自动播完）；
  - `AM_Godefroy_KnockDownDeath` 已关闭 `bEnableAutoBlendOut` 防尾帧弹站；
  - `ExecutionVictimMontage = AM_Godefroy_ExecutionVictim`、`ExecutionAlignmentDistanceOverride = 140 cm`。
- **网格绕序与材质体系（2026-12-10 根治）**：
  - `SK_Godefroy` 已离线翻转 53/53 子网格三角面绕序并经 Legacy FBX 导入器（`importUniformScale = 100`）重导，实测 `body` 槽位绕序与顶点法线一致率达 **`99.96%`**，双 UV 通道完整，保留 `SKEL_Godefroy`、`PA_Godefroy` 与 3 个干净 Socket（`BossAxe_Start`、`BossAxe_End` 挂于蒙皮骨 `R_Ax1`、`BossLockPoint`）；
  - 6 套母材质（`M_Godefroy_{Opaque,Cloth,Masked,Hair,SkinSSS,Crystal}`）+ 17 个 MI + 45 张贴图（含 `UV1` 面部 `Ch2`、SSS 遮罩与 24 张 `AAT100` DetailBlend 贴图）；51 材质槽按原版 `NpcParam` 对齐为 32 可见 / 19 隐藏（含隐藏无 Havok 布料物理的 `[41] Hiar_cloth`）。

## 5. 遭遇编排与自由区刷怪架构

| 组件 / Actor | 职责与核心不变量 | 源码入口 |
| --- | --- | --- |
| `UCombatEncounterDirector` | 管理多波次与三阶段 Boss 战生命周期；`EnterBossPhase3()` 检查 `State.Lock.PhaseTransition` 并主动避让 Boss 倒地/硬控态；非致死销毁或重置不误判 Boss 击败 | [CombatEncounterDirector.h](../../../Source/EscapeGame/Combat/Encounter/CombatEncounterDirector.h) |
| `ABossArenaController` | 正式关卡 `L_AltusPlateau` Boss 竞技场总控：门内触发盒校验拱门已解锁 → 升战斗雾墙 → 延迟生成葛孚亚 → 玩家复活监听 `GameMode::OnPlayerRespawned` 同步重置导演并降雾墙（绝不回锁门）→ Boss 真实击败永久降雾墙并写 `BossState=2` 与世界事件 | [BossArenaController.h](../../../Source/EscapeGame/Combat/Encounter/BossArenaController.h) |
| `AFreeRoamEnemySpawner` | 亚坛自由区 5 处刷怪点：`SpawnActorDeferred` 在 `BeginPlay` 前注入类型标签、归位原点、软脱战/索敌半径、掉落表与 `UEscapeEnemyStatScaleEffect` 单次缩放；按 NavMesh + 安全区/禁刷区 + 玩家最小距离过滤；连续 3 周期采样失败自动退避至 `8.0s`；严格分离“真实击杀冷却（`OnEnemyDefeated`）”与“意外销毁立即补位（`OnDestroyed`）” | [FreeRoamEnemySpawner.h](../../../Source/EscapeGame/AI/Spawning/FreeRoamEnemySpawner.h) |

## 6. 验证边界

- **自动化回归**：`EscapeGame.BossBrain`（`8/8`）、`EscapeGame.CombatEncounter`（`2/2`）及 `EscapeGame.AltusLoop` 刷怪/三阶段/倒地/大体型处决用例均已纳入 `-NullRHI` **`109/109` 全部通过**。
- **资产与实机验收**：葛孚亚 53/53 绕序（`99.96%`）与 `2048px` 棚拍通过；`L_AltusPlateau` 5 处刷怪点与 Boss 竞技场经 NavMesh 校验与用户多轮 PIE 实机验收（含倒地恢复、三阶段、`F` 键处决）；5 个新增葛孚亚招式的长局数值节奏微调与独立打包目标验收留待后续。

## 7. 源码与日志索引

- **核心源码**：[BossCombatTypes.h](../../../Source/EscapeGame/AI/Boss/BossCombatTypes.h)、[BossCombatProfile.h](../../../Source/EscapeGame/AI/Boss/BossCombatProfile.h)、[BossTacticalBrainComponent.h](../../../Source/EscapeGame/AI/Boss/BossTacticalBrainComponent.h)、[BTService_BossTacticalEval.h](../../../Source/EscapeGame/AI/Services/BTService_BossTacticalEval.h)、[BTTask_BossSelectMove.h](../../../Source/EscapeGame/AI/Tasks/BTTask_BossSelectMove.h)、[BTTask_BossApproachAndFace.h](../../../Source/EscapeGame/AI/Tasks/BTTask_BossApproachAndFace.h)、[BTTask_BossCombatStrafe.h](../../../Source/EscapeGame/AI/Tasks/BTTask_BossCombatStrafe.h)
- **相关开发日志**：[12 月 7 日 Boss 大脑与朝向修复](../../DevelopmentLogs/2026-12-07-boss-godefroy-ai-assets-and-targeting.md)、[12 月 8 日多部位判定与破势恢复](../../DevelopmentLogs/2026-12-08-boss-multi-hitbox-posture-recovery-and-moveset.md)、[12 月 10 日葛孚亚材质与绕序根治](../../DevelopmentLogs/2026-12-10-boss-godefroy-materials-textures-and-winding-fix.md)、[12 月 11 日亚坛阶段 B 闭环](../../DevelopmentLogs/2026-12-11-altus-plateau-phase-b-gameplay-loop.md)

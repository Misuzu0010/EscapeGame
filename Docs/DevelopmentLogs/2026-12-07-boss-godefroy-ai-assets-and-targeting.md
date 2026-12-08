# 2026-12-07：Boss 战术大脑、「接肢」葛孚亚（c4750）闭环装配与敌人出招朝向/RootMotion 追踪系统级修复

> **记录起始日期**：2026-11-30 ~ 2026-12-07 · **日志回填日期**：2026-12-08  
> **基准分支**：`refactor/wave2-full-integration`（基于 `172a3e8` 之后未提交的 Boss AI 与敌人索敌追踪专题工作）  
> **导航**：[返回开发日志索引](README.md) · [2026-11-30 11 槽装备后端](2026-11-30.md) · [2026-12-07 UI v2 专题](2026-12-07-ui-v2-astral-elden-assembly.md) · [项目架构记忆](../AI_Memory/architecture.md) · [完整文档索引](../INDEX.md)

本专题完整记录 Boss 侧战斗逻辑闭环与敌人出招索敌/追踪体系的端到端落地：从 2026-11-30 参照《艾尔登法环》构建数据驱动 Boss 战术大脑、导入并修复最终 Boss「接肢」葛孚亚（`c4750`）全套模型/材质/动画/蒙太奇/行为树资产与蓝图排版，到 2026-12-07 针对实机“敌人出招不对准玩家”问题进行源码与 PIE 逐帧诊断，一次性根治起手容差误用、胶囊体停步死区、前摇追踪盲区、**法环 RootMotion 旋身与追踪相抵消导致倒冲**以及普通近战小怪前摇无追踪等 5 项缺陷，并同步升级 `ue-mcp` 与 `UE_MCP_Bridge` 至 `1.4.15`。

**验证范围与边界声明**：
- **2026-11-30 首轮闭环验证**：
  - 双目标编译：`Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`）与 `Build.bat EscapeGame Win64 Development` 均 `0` 错误 `0` 警告通过；
  - `-NullRHI` 全域自动化回归：`EscapeGame.BossBrain` 等全集共 **`86/86` 通过**（`0` 失败，`LOGCLASS_INIT_ISSUES=0`；独立装备分支既有前置 `EscapeGame.Equipment.AllTenSlotsAndGASStats` 在 `EscapeEquipmentTest.cpp:48` 存在历史遗留失败，未在本专题改动）；
  - 资产巡检与视觉修复：`/Game/AI/BOSS/Godefroy/` 下全套资产（含 5 项外观修复后共 125 份资产）校验有效，`0` 错误 `0` 警告；`BattleScene` PIE 实机确认 Boss 生成、接地、大斧插槽命中与 60% 血量转三阶段流程跑通。
- **2026-12-07 朝向追踪修复与 `ue-mcp 1.4.15` 升级验证**：
  - **编辑器目标编译**：`Build.bat EscapeGameEditor Win64 Development`（含新版 `UE_MCP_Bridge 1.4.15` 与全部 C++ 朝向修复）全量/增量均退出码 `0`（最终增量 `6.01s`，本项目源码 `0` 错误 `0` 警告）；
  - **无头自动化测试（`-NullRHI`）**：`EscapeGame.BossBrain.*`（含新增 `ApproachFaceToleranceDecoupling`）**`5/5` 全部通过（`EXIT CODE: 0`）**；
  - **资产回读与落盘**：`DA_Boss_Godefroy_Profile` 全部 13 招 `TurnSpeedSegments` 与 `BT_Boss_Godefroy` 对齐参数已保存落盘，重开编辑器后回读确认 `ApproachFaceToleranceDeg = 22`、`FallbackTurnRateDegPerSec = 320`、`MaxApproachSeconds = 4`、`DefaultWindupTurnRateDegPerSec = 220`、`ComboBranchMinTurnRateDegPerSec = 260`、`WindupTurnRateDegPerSec = 240` 全部生效；
  - **PIE 实机复测（`BattleScene`，经 `ue-mcp 1.4.15` 采样）**：实测中距 `780 cm / 110°` 侧背与原 `355 cm / 115°` 死区两套回归场景——Boss 不再原地罚站、不再反向倒冲，稳定转正至 `0°~11.4°` 并贴近至 `151~411 cm` 连续朝玩家方向出招。
- **未覆盖边界**：2026-12-07 朝向修复后**尚未**复跑非 Editor 独立游戏目标 `EscapeGame Win64 Development`（`EscapeGame.exe`）以及 `EscapeGame.BossBrain.*` 之外的跨模块 `-NullRHI` 全集；普通武士小怪（`BP_Enemy_Katana`）前摇追踪已完成 C++ 编译、CDO 生效校验与站桩 0° 对齐验证，动态侧步绕行手感与 Boss 全程弹反/处决/通关体验留待人工实战微调。同期工作区中由其他会话产出的 UI v2、相机、倒地蒙太奇及 `RuntimePropertyTuner` 改动未纳入本篇日志。

---

## 一、法环式数据驱动 Boss 战术大脑与 4 层 FSM 闭环（2026-11-30）

### 1. 分层架构定位
遵循既有 4 层战斗 FSM 单一仲裁边界：**Boss 战术大脑仅负责上层战术意图与招式选型**，下层动作提交、受击/霸体/破势/处决/死亡完全走 `UCombatActionArbiterComponent` 与 GAS 管线，不污染 `EMasterCombatState`。

```text
BTService_UpdateCombatTarget + BTService_BossTacticalEval (10Hz)
  → UBossTacticalBrainComponent（读取 UBossCombatProfile DataAsset）
     · 阶段过滤 (Phase 2/3) + 距离/夹角筛选 + SetCoolTime 冷却降权 + 防连续复读
     · 公开战斗状态公平“读指令”（拟人反应延迟 + 概率 + 独立规则冷却）
     · afterActOdds 招后绕行对峙节奏 + 监听 Arbiter 被动抢占触发 Replan
  → 薄行为树（BT_Boss_Godefroy）
     · BTTask_BossSelectMove → BTTask_BossApproachAndFace → BTTask_ActivateCombatAbility
     · BTTask_BossCombatStrafe（招后对峙）
  → UEscapeBossAttackAbility（单一数据驱动攻击能力）
     · WeaponSockets 武器轨迹 / AreaSphere 全向 AOE / LegacyTargetSweep 兼容
     · 60Hz TurnSpeedSegments 前摇追踪 + Window.Combat.SuperArmor 局部霸体
     · Window.AI.ComboBranch 招中动态派生无缝切招
```

### 2. 新增与改造的核心源码清单
| 模块 / 文件 | 职责与核心能力 |
| --- | --- |
| [BossCombatTypes.h](../../Source/EscapeGame/AI/Boss/BossCombatTypes.h) | 定义 `EBossHitDetectionMode`、`EBossPlayerObservationTrigger`、`EBossTacticalIntent`、`FBossTurnSpeedSegment`、`FBossComboBranchRule`、`FBossMoveDefinition`、`FBossReactionRule`、`FBossTurnMontageSet`。 |
| [BossCombatProfile.h](../../Source/EscapeGame/AI/Boss/BossCombatProfile.h) / [.cpp](../../Source/EscapeGame/AI/Boss/BossCombatProfile.cpp) | Data-Driven 单一事实源 `UBossCombatProfile`，集中托管招式池、读指令规则、原地转向蒙太奇、转阶段配置与步速/对峙参数，支持 `GatherAllPreloadMontagePaths`。 |
| [BossTacticalBrainComponent.h](../../Source/EscapeGame/AI/Boss/BossTacticalBrainComponent.h) / [.cpp](../../Source/EscapeGame/AI/Boss/BossTacticalBrainComponent.cpp) | Boss 战术大脑组件：10Hz 冷却推进与公开状态观测、带随机种子可测的加权抽招、招中派生裁决、被动抢占清空计划、霸体叠加轻受击晃动，兼容 `CombatEncounterDirector` 外部转阶段与独立血量阈值自触发三阶段。 |
| [EscapeBossCharacter.h](../../Source/EscapeGame/AI/Boss/EscapeBossCharacter.h) / [.cpp](../../Source/EscapeGame/AI/Boss/EscapeBossCharacter.cpp) | Boss 角色基类（继承 `AAICharacter_1`），挂载 `TacticalBrainComp`。 |
| [BossAnimInstance.h](../../Source/EscapeGame/AI/Boss/BossAnimInstance.h) / [.cpp](../../Source/EscapeGame/AI/Boss/BossAnimInstance.cpp) | Boss 线程安全动画实例，计算 2D 局部前/右速度与移动/死亡/三阶段状态供 `BS_Godefroy_Locomotion` 驱动。 |
| [BTService_BossTacticalEval.h](../../Source/EscapeGame/AI/Services/BTService_BossTacticalEval.h) / [.cpp](../../Source/EscapeGame/AI/Services/BTService_BossTacticalEval.cpp) | 10Hz 驱动大脑观测并将距离、偏角、计划/反制/对峙/硬控/三阶段标志同步至黑板。 |
| [BTTask_BossSelectMove.h](../../Source/EscapeGame/AI/Tasks/BTTask_BossSelectMove.h) / [.cpp](../../Source/EscapeGame/AI/Tasks/BTTask_BossSelectMove.cpp) | 触发大脑加权选招并回写 `bHasPlannedMove`。 |
| [BTTask_BossApproachAndFace.h](../../Source/EscapeGame/AI/Tasks/BTTask_BossApproachAndFace.h) / [.cpp](../../Source/EscapeGame/AI/Tasks/BTTask_BossApproachAndFace.cpp) | 按预选招式射程步行/疾跑逼近、过近后撤、进入射程后按原地 RootMotion `±90°/±180°` 或平滑插值转正。 |
| [BTTask_BossCombatStrafe.h](../../Source/EscapeGame/AI/Tasks/BTTask_BossCombatStrafe.h) / [.cpp](../../Source/EscapeGame/AI/Tasks/BTTask_BossCombatStrafe.cpp) | 招后对峙期面朝目标切线绕行并维持理想中距，支持读指令反制即时打断。 |
| [EscapeBossAttackAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBossAttackAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBossAttackAbility.cpp) | 统一数据驱动 Boss 攻击能力，新增多段 `StartMoveSegment`、武器插槽检测、`AreaSphere` 球形判定、60Hz 招中转向、`Window.AI.ComboBranch` 派生与局部/整招霸体（同时保留旧 `LegacyTargetSweep` 回归兼容）。 |
| [EscapeGameplayTags.h](../../Source/EscapeGame/Core/EscapeGameplayTags.h) / [.cpp](../../Source/EscapeGame/Core/EscapeGameplayTags.cpp)、[ANS_CombatWindow.cpp](../../Source/EscapeGame/Combat/Animation/ANS_CombatWindow.cpp)、[CombatEncounterDirector.cpp](../../Source/EscapeGame/Combat/Encounter/CombatEncounterDirector.cpp) | 补齐 `Window.AI.ComboBranch` 等标签与遭遇导演三阶段联动通知。 |
| [EscapeBossBrainTest.cpp](../../Source/EscapeGame/Tests/EscapeBossBrainTest.cpp) | 新增 5 组无头自动化测试，覆盖阶段筛选、冷却降权/防复读、读指令延迟/独立冷却、招中派生/被动 Replan 与起手对准容差解耦。 |

---

## 二、「接肢」葛孚亚（`c4750`）全套资产导入、视觉修复与蓝图整理（2026-11-30）

### 1. 资产落位与遭遇接入
- 全套 Boss 资产独立落位于 `/Game/AI/BOSS/Godefroy/`（完整保留旧 `/Game/AI/BOSS/BOSS_Gate_Keeper` 资产不改动）：
  - 骨架与网格：`Mesh/SK_Godefroy`、`SKEL_Godefroy`、`PA_Godefroy`（挂设大斧检测插槽 `BossAxe_Start` / `BossAxe_End`，`CharacterMesh0.RelativeRotation = (0, +90, 0)` 使模型本地 `-Y` 精确对齐 Actor `+X` 正前方）；
  - 动画与蒙太奇：`Animations/` 下 29 个 `AS_Godefroy_*`（已校准 `bUseNormalizedRootMotionScale = false` 以适配百倍骨架缩放）+ 2D `BS_Godefroy_Locomotion`；`Montages/` 下 23 个 `AM_Godefroy_*`（含中文通知轨道：`近战武器检测`、`霸体窗口`、`AI连招派生窗口`、`移动取消窗口`、`攻击判定窗口`）；
  - AI 与配置：`ABP_Boss_Godefroy`、`DA_Boss_Godefroy_Profile`（13 招完整招式池 + 6 条读指令反制规则 + 4 向原地转向蒙太奇）、`AI/{BB_Boss_Godefroy, BT_Boss_Godefroy, BP_Boss_Godefroy_Controller}`、`BP_GA_Boss_Godefroy_Attack`、`BP_Boss_Godefroy`；
  - 关卡接线：`BattleScene` 中 `BP_CombatEncounter` 的 `BossClass` 指向 `BP_Boss_Godefroy_C`。

### 2. 模型导入 5 项视觉缺陷修复与蓝图版面整理
- **外观缺陷根治（125/125 资产校验通过）**：
  1. 针对解包模型包含 22 个互斥变体/过场/重复 `ModelDispMask` 材质槽导致穿模堆叠的问题，通过 `M_Godefroy_Hidden` 精准隐藏冗余槽位；
  2. 补导法环通用毛发贴图 `AAT500_Hair_01_a` 并构建双 UV 遮罩头发材质 `M_Godefroy_Hair`；
  3. 为皇家残破披风 `M_Godefroy_Cloth` 增加纯黑破洞 Alpha Cutout 与双面渲染；
  4. 将全部 12 张 OpenGL 法线贴图统一开启 `FlipGreenChannel = True`，消除光照凹凸反转；
  5. 微调主材质 PBR `BaseColorBoost` 与 `AOFloor`，修复整体偏暗发黑观感。
- **蓝图与材质图节点整理**：对本轮产出的 `ABP_Boss_Godefroy`、`BP_Boss_Godefroy_Controller`、`BT_Boss_Godefroy`、`M_Godefroy_Hair`、`M_Godefroy_Cloth` 执行网格分层排布，消除节点重叠坨在一起的问题。

---

## 三、敌人出招不瞄准玩家：5 项根因诊断与系统级修复（2026-12-07）

通过源码审查、全部 13 招动画逐帧 RootMotion 采样及 `BattleScene` PIE 实机抓包，确认**索敌本身正常**（Boss 与 `BP_Enemy_Katana` 均正常获取 `TargetActor = BP_Yuno0` 且 `SK_Godefroy` 朝向 `Yaw = +90°` 正确），但存在 **5 个叠加缺陷**导致实战中频频砍空甚至背对玩家倒冲：

### 1. 根因清单与修复明细
| # | 现象与实测证据 | 根因定位 | 修复方案 |
| --- | --- | --- | --- |
| **1** | 玩家绕至 Boss 侧后 **`104°`** 时，`QuickElbowCheck` 未转身直接砍向空气，`TurnL90/R90/180` 几乎不触发。 | [BTTask_BossApproachAndFace.cpp](../../Source/EscapeGame/AI/Tasks/BTTask_BossApproachAndFace.cpp) 直接用招式的选招宽扇区 `MaxHalfAngle`（`75°~180°`）判定起手是否已对准。 | 新增 `ApproachFaceToleranceDeg = 22°` 与 `ResolveRequiredFaceHalfAngle()` 将选招扇区与起手对准容差解耦；仅自身圆心全周 AOE（`StormWhirlwind`）或显式身后招免转正。原地转体期间暂关 `bOrientRotationToMovement` 防刹车残速打架；过近后撤时保持面朝玩家不露背。 |
| **2** | PIE 实测 `Distance = 357.4 cm` 时 Boss 原地罚站 `3.5s` 既不走也不转，直到超时重选。 | `MoveToActor(..., DesiredMaxRange * 0.85f, bStopOnOverlap = true)` 将 Boss 胶囊体半径（`72 cm`）与玩家半径（`~34 cm`）叠加至停止半径，超过 `DesiredMaxRange`（`331.2 cm`），形成约 `56 cm` 死区反复返回 `AlreadyAtGoal`。 | 改用 `FAIMoveRequest` 显式关闭 `ReachTestIncludesAgentRadius` 与 `ReachTestIncludesGoalRadius`，验收半径设为 `DesiredMaxRange * 0.78f`；任意非 `RequestSuccessful` 状态均回退 `AddMovementInput` 平滑直走。 |
| **3** | **最关键根因**：PIE 实测 Boss 起手对准玩家（`angleAbs = 0°`）发动 `LungeDoubleSlash` 后，竟沿 `-158°` **反向倒冲 `880 cm`** 飞至 `dist = 1640~1745 cm`。 | 逐帧审计 13 招动画发现，法环动作 `Root` 骨骼在蓄力旋身期自带 `45°~175°` 偏航旋转（如 `LungeDoubleSlash` 峰值 `+159.4°`、`DelayedHeavyOverhead` `-154.6°`），而动作真实突进与落斧轴固定在 **Frame-0 正面**。原 `TickTurnTracking()` 直接将 `ActorYaw` 强掰回 `TargetYaw`，抹平了动画自带旋转，导致后续局部 RootMotion 增量整体偏转甚至反向。 | 在 [EscapeBossAttackAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBossAttackAbility.cpp) 与 [EscapeEnemyMeleeAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeEnemyMeleeAbility.cpp) 中，通过 `ActiveMontage->ExtractRootMotionFromTrackRange(0.f, Position, ExtractContext)` 实时读取累计 RootMotion 偏航 `AnimRootYawDeg`，追踪目标改为 `TargetYaw + AnimRootYawDeg`，只旋第 0 帧瞄准轴，绝不与动画旋身打架。 |
| **4** | `LungeDoubleSlash`（`1.033~1.967s`）、`HorizontalSlash`（`1.033~1.500s`）、`UltraDelayGreatSlam`（`0~0.500s` & `0.867~1.700s`）存在大片前摇追踪盲区；招中连招派生跳过 `ApproachAndFace`。 | `DA_Boss_Godefroy_Profile` 原 `TurnSpeedSegments` 未对齐真实 `ANS_MeleeWeaponDetection` / 攻击窗口；`EscapeBossAttackAbility` 无连招派生保底速率且命中期未锁向。 | 对照 13 招蒙太奇真实检测帧全面重配 `DA_Boss_Godefroy_Profile` 的 `TurnSpeedSegments`（全 13 招从 `0.0s` 连续覆盖至落斧前 `0.08~0.15s`）；`EscapeBossAttackAbility` 增加 `DefaultWindupTurnRateDegPerSec = 220°/s` 与 `ComboBranchMinTurnRateDegPerSec = 260°/s`，并在武器检测/攻击窗口激活期间强制锁死朝向（保证公平闪避与弹反）。 |
| **5** | 普通武士小怪（`BP_Enemy_Katana`）动作速率 `0.54×` 较慢，抬手后玩家小幅侧移即挥空。 | `BT_Enemy_Katana` 虽在攻击前调用 `BTTask_RotateToFaceBBEntry (Precision = 15°)`，但进入 `EscapeEnemyMeleeAbility` 后完全无前摇追踪。 | [EscapeEnemyMeleeAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeEnemyMeleeAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeEnemyMeleeAbility.cpp) 新增 `WindupTurnRateDegPerSec = 240°/s` 的 60Hz 前摇追踪（含 RootMotion 偏航补偿），并在 `HandleDetectionBegin` 触发瞬间停止追踪锁死刀锋落点。 |

### 2. 开发工具链同步升级
- 应用户要求将 [mcp_config.json](file:///C:/Users/%E6%9D%8E/.gemini/config/mcp_config.json) 中的 `ue-mcp` 从 `1.4.8` 升级至 `1.4.15`，并通过 `npx -y ue-mcp@1.4.15 deploy` 将项目桥接插件 [UE_MCP_Bridge.uplugin](../../Plugins/UE_MCP_Bridge/UE_MCP_Bridge.uplugin)（269 份源码）更新至 `1.4.15`（`bridgeApiVersion: 3`）并完成编译与联调验证。

---

## 四、验证结果与下一步

| 验证层次 | 执行范围与入口 | 结果与证据 |
| --- | --- | --- |
| **2026-11-30 双目标编译与全域回归** | `Tools/build/Build-Cold.ps1` + `EscapeGame.exe` + `-NullRHI` 全域测试 | 双目标 0 错 0 警；全域回归 **`86/86` 通过**（`LOGCLASS_INIT_ISSUES=0`）；`/Game/AI/BOSS/Godefroy/` 125/125 资产校验通过。 |
| **2026-12-07 编辑器编译** | `Build.bat EscapeGameEditor Win64 Development`（含 `UE_MCP_Bridge 1.4.15` 与 RootMotion 补偿修复） | 退出码 `0`（最终增量 `6.01s`，本项目源码 `0` 错误 `0` 警告）。 |
| **2026-12-07 无头专项回归** | `UnrealEditor-Cmd.exe -ExecCmds="Automation RunTests EscapeGame.BossBrain; Quit" -NullRHI` | **`5/5` 通过（`EXIT CODE: 0`）**：`ApproachFaceToleranceDecoupling`、`ComboBranchAndPassiveReplan`、`InputReadingDelayAndCooldown`、`SetCoolTimeDecayAndAntiRepeat`、`WeightedSelectionAndPhaseFilter`。 |
| **2026-12-07 PIE 实机采样复测** | `BattleScene` PIE（`ue-mcp 1.4.15` 实机采样） | ① 中距 `780 cm / 110°` 侧背：Boss 彻底消除倒冲，稳定转正至 `0°~11.4°` 并贴近至 `151~411 cm` 连续朝玩家出招；② 原 `355 cm / 115°` 死区：无罚站卡死，立刻逼近至 `203~333 cm` 并在 `9.9°` 对准后出招。 |
| **待补验证项** | 独立游戏目标 `EscapeGame.exe` 重编、全模块 `-NullRHI` 跨系统回归、武士小怪动态侧步实战与 Boss 全程人工通关微调 | **待验证**（不外推为已通过）。 |

### 学到的内容与下一步
- **关键工程教训**：针对带复杂蓄力旋身 RootMotion 的动作（特别是魂系大体型 Boss），招中追踪必须补偿 `[0, Position]` 累计 RootMotion 偏航角（对准 `TargetYaw + AnimRootYaw`），否则会直接破坏动画局部增量空间；同时，AI 寻路停步半径必须与任务自身中心距阈值保持同口径（禁用胶囊体半径叠加），否则大体型角色必然出现贴边罚站死区。
- **下一步**：
  1. 在 `BattleScene` 实机手打完整测试 Boss 二/三阶段连招节奏、闪避/弹反判定窗口、架势破防处决以及武士小怪侧步绕行手感，按体验微调 `ApproachFaceToleranceDeg` 与 `TurnSpeedSegments`；
  2. 择机在干净收口前补跑一次独立游戏目标 `EscapeGame.exe` 编译与全模块 `-NullRHI` 回归测试（并排查前置装备分支遗留的 `EscapeEquipmentTest.cpp:48` 断言）。

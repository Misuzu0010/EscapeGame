# 2026-12-08：Boss 多部位近战判定、破势/倒地恢复状态机闭环与葛孚亚（c4750）招式扩充

> **记录起始日期**：2026-12-08 · **日志回填日期**：2026-12-08  
> **基准分支**：`refactor/wave2-full-integration`（基于 `711d923`）  
> **导航**：[返回开发日志索引](README.md) · [2026-12-08 倒地整合蒙太奇重构](2026-12-08-knockdown-unified-montage-and-hitbreak-fix.md) · [2026-12-07 Boss 战术大脑与葛孚亚装配](2026-12-07-boss-godefroy-ai-assets-and-targeting.md) · [项目架构记忆](../AI_Memory/architecture.md) · [完整文档索引](../INDEX.md)

本专题记录 2026-12-08 围绕 Boss 实战判定精度、敌人破势/倒地状态转换流畅度与「接肢」葛孚亚（`c4750`）动作扩充完成的三大闭环改造：
1. **Boss 多部位并行近战判定与贴身防挥空体系**：支持单招式多肢体（大斧/左手/龙头/腿部）分段或并发扫掠、贴身内圈协同判定、取消受击物理挑飞，并修复葛孚亚 `BossAxe_End` 插槽挂骨与蒙太奇 BranchingPoint 边界重叠告警；
2. **根治敌人破势动作生硬、缺起身恢复步骤及破势后原地呆坐不还手**：打通 `Start → Loop → End → 自动回满架势清除 Executable` 完整恢复闭环，补齐 `bPostureDepleted` 防 0 架势无限重置延迟守卫，并为 Boss 启用常驻基础韧性（普通攻击分流叠加晃动，消除轻击无限打断起手）；
3. **葛孚亚（`c4750`）动作库扩充**：从原解包资源导出并导入 7 组新 RootMotion 动画，新建并装配 9 个蒙太奇（三段整合 `AM_Godefroy_KnockDown`、重破势/弹反恢复、倒地死亡与 5 个全新战斗招式），将 Boss 招式池由 12 招扩展至 17 招、读指令反制规则由 6 条扩展至 8 条。

**验证范围与边界声明**：
- **编辑器目标编译**：`EscapeGameEditor Win64 Development` 完整 UBT 编译通过（退出码 `0`，`46.26s`，本项目源码 `0` 错误 `0` 警告）；补齐测试计时器帧推进辅助后 Live Coding 增量热编通过（`result: success`）。
- **自动化回归（经 `ue-mcp` 实时编辑器执行）**：共 **`26/26` 全部通过（`0` 失败）**：
  - `EscapeGame.BossBrain`：**`8/8` 通过**（含新增 `CloseRangeDetectionAndNoLaunchImpulse`、`MultiLimbHitboxChannels`、`PoiseNoStunlockAndKnockDownRecovery`）；
  - `EscapeGame.Combat.FSM`：**`11/11` 通过**（含扩展 `UnifiedKnockDownAndHitBreakBoundary` 覆盖倒地暂停/起身回满架势/二轮重臂与 0 架势防无限重置）；
  - `EscapeGame.GAS`：**`7/7` 通过**。
- **资产落盘与回读校验**：新增 7 份 `AS_Godefroy_*` 与 9 份 `AM_Godefroy_*`，更新 `SK_Godefroy`、`DA_Boss_Godefroy_Profile`、`BP_Boss_Godefroy` 及 2 份重叠窗口蒙太奇；全部保存后回读确认 `dirtyPackageCount = 0`，`Saved/Logs/EscapeGame.log` 无 BranchingPoint 或蒙太奇报错。
- **未覆盖边界**：本次未重编独立打包游戏目标 `EscapeGame Win64 Development`（`EscapeGame.exe`），也未在 PIE 下对 5 个新增招式的实战伤害/节奏做人工手打终调；工作区中未跟踪的 `Content/AltusBossArena/` 场景素材不属于本专题，未纳入本次提交。

---

## 12:30 - Boss 多部位近战判定、贴身内圈扫掠与受击去物理挑飞

### 目标与问题
- 葛孚亚大量动作并非纯斧头挥砍，而是穿插左臂、龙头、脚踏等多部位攻击；原单组 `WeaponStartSocket/WeaponEndSocket` 无法区分分段或并发肢体判定，且大体型长柄武器在贴脸近身时存在内圈盲区。
- 玩家轻击与敌人受击管线仍带默认物理击退/击飞冲量（`KnockbackImpulse=600 / LaunchImpulse=300`），容易将小怪与 Boss 挑飞离地，破坏 RootMotion 与受击演出。
- 实机审计还发现 `SK_Godefroy` 的 `BossAxe_End` 插槽错挂在无蒙皮根节点 `R_Ax2` 上，且 `AM_Godefroy_LungeDoubleSlash` 与 `AM_Godefroy_StormLungeLeap` 存在窗口边界重合导致的 BranchingPoint 日志告警。

### 已完成内容与修改文件
1. **C++ 多部位判定与贴身协同扫掠**
   - [BossCombatTypes.h](../../Source/EscapeGame/AI/Boss/BossCombatTypes.h)：新增 `FBossHitboxChannel`（支持双骨骼胶囊体与单骨骼球形扫掠、`ActiveWindowIndex` 匿名窗口路由）以及贴身内圈参数（`bEnableCloseRangeInnerSweep`、`CloseRangeReach`、`CloseRangeHalfAngle`）。
   - [ANS_MeleeWeaponDetection.h](../../Source/EscapeGame/Combat/Animation/ANS_MeleeWeaponDetection.h) / [.cpp](../../Source/EscapeGame/Combat/Animation/ANS_MeleeWeaponDetection.cpp)、[CombatAnimNotifyHelpers.h](../../Source/EscapeGame/Combat/Animation/CombatAnimNotifyHelpers.h)：通知状态新增 `HitboxChannelName` 字段并按部位后缀显示编辑器名称。
   - [CombatWindowComponent.h](../../Source/EscapeGame/Combat/FSM/CombatWindowComponent.h) / [.cpp](../../Source/EscapeGame/Combat/FSM/CombatWindowComponent.cpp)、[EscapeAbilitySystemComponent.h](../../Source/EscapeGame/Combat/GAS/EscapeAbilitySystemComponent.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/EscapeAbilitySystemComponent.cpp)：支持同一 Montage 不同部位窗口并发重叠与独立关闭，不相互误关聚合窗口标签。
   - [EscapeAttackRuntimeComponent.h](../../Source/EscapeGame/Combat/Attack/EscapeAttackRuntimeComponent.h) / [.cpp](../../Source/EscapeGame/Combat/Attack/EscapeAttackRuntimeComponent.cpp)、[EscapeMeleeWeaponDetector.h](../../Source/EscapeGame/Combat/Attack/EscapeMeleeWeaponDetector.h) / [.cpp](../../Source/EscapeGame/Combat/Attack/EscapeMeleeWeaponDetector.cpp)：同一攻击句柄支持并行挂载多个部位检测器（含 `EndSocket = NAME_None` 单点球形扫掠）并共享 `SubmittedTargets` 去重。
   - [EscapeBossAttackAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBossAttackAbility.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBossAttackAbility.cpp)：接入分部位多窗口管理、`ResolveHitboxChannelsForWindow`、60Hz 贴身内圈协同扫掠（保留绕背与高空错层安全区）以及大脑招式默认常驻霸体（`bGrantDefaultSuperArmorDuringBrainMoves`）。
   - [AICharacter_1.cpp](../../Source/EscapeGame/AI/AICharacter_1.cpp)、[CharacterAnimData.h](../../Source/EscapeGame/Character/Animation/CharacterAnimData.h)、[EscapeLightComboAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.cpp)：将 `FCombatActionDefinition` 默认击退/击飞冲量归零，AI 受击不再注入 `AddImpulse` 物理挑飞。
2. **葛孚亚既有资产修复（经 `ue-mcp`）**
   - `Content/AI/BOSS/Godefroy/Mesh/SK_Godefroy.uasset`：将 `BossAxe_End` 从无蒙皮根骨 `R_Ax2` 重绑至 `R_Ax1`，设置 `RelativeLocation = (-2.4, 0, 0)`（匹配 `c4750_Armature` 100× 缩放，沿 `-X` 刚性延伸 `240 cm` 至 `288.3 cm` 斧刃尖端）。
   - `Content/AI/BOSS/Godefroy/DA_Boss_Godefroy_Profile.uasset`：为 9 招多部位动作补齐 `HitboxChannels`（覆盖 `Axe / LeftHand / DragonHead / LeftFoot`）。
   - `Content/AI/BOSS/Godefroy/Montages/AM_Godefroy_LungeDoubleSlash.uasset` 与 `AM_Godefroy_StormLungeLeap.uasset`：将相邻检测窗口结束时间提前 `0.020s`（`2.300→2.280s`、`1.633→1.613s`），消除重叠边界告警。
   - 同步保存 `Content/AI/Normal/Katana/BP_Enemy_Katana.uasset`、`Content/ThirdPerson/Blueprints/BP_Yuno.uasset` 及清理 `BattleScene` 外部测试 Actor。

---

## 14:55 - 敌人破势/倒地状态转换与“原地呆坐不还手”根因根治

### 现象与三重根因定位
实战反馈“敌人被破势时动作转换僵硬、没有破势后恢复正常状态的步骤，之后会原地呆坐，攻击时不执行下一个动作，直到玩家开始移动才恢复”。逐层追踪源码与蓝图后定位出 3 个叠加根因：
1. **资产与硬直截断冲突**：`BP_Boss_Godefroy` 将 `5.833s` 完整跪地+起身动画（`AM_Godefroy_Stagger` / `a000_008700`）填在 `HitBreakMontage` 中，同时把 `HitBreakDuration` 写死为 `2.20s`，导致 Boss 刚跪地就被 `StopAnimMontage()` 硬切弹回站立；而架势清零 `KnockDown` 的 4 个蒙太奇槽位全为 `None`，破防时直接停动画罚站。
2. **0 架势 `State.Status.Executable` 永久死锁**：`StateMachineComponent::FinishKnockDownToIdle()` 退出倒地时未回复架势，架势留在 `0` 且持续持有 `State.Status.Executable`；同时 `EscapeAttributeSet::PostGameplayEffectExecute()` 在架势已经为 `0` 时仍对每次受击调用 `Recovery->NotifyPostureDamaged()`，反复重置 `2.0s` 恢复延迟——只要玩家持续攻击，Boss 与小怪就永远被 `bIsHardControlled` / `ActivationBlockedTags(Executable)` 锁死在待机，直到玩家停手移开超过 2 秒才解除。
3. **Boss 待机/走位期轻击无限僵直**：`EscapeBossAttackAbility` 仅在招式播放期授予 `SuperArmor`，Boss 处于 `Idle / ApproachAndFace / Strafe` 时没有常驻基础韧性且 `NormalHitMontages` 为空；玩家连续轻击反复触发 `0.20s` 隐形 `HitReact` 并广播 `OnPassivePreempted` 清空 `BossTacticalBrain` 计划，循环打断 Boss 起手。

### 已完成内容与修改文件
- [CombatPostureRecoveryComponent.h](../../Source/EscapeGame/Combat/GAS/CombatPostureRecoveryComponent.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/CombatPostureRecoveryComponent.cpp)：新增 `AddRecoveryPauseReason` / `RemoveRecoveryPauseReason` / `ResetRecoveryTimers`，使用独立命名暂停集合隔离 `KnockDown` 与处决暂停锁，防止互相提前解封或泄漏。
- [EscapeAttributeSet.h](../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.h) / [.cpp](../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.cpp)：新增 `bPostureDepleted` 状态守卫，仅在架势尚未耗尽或首次归零时刷新恢复延迟，0 架势下持续受击不再无限重置计时器。
- [StateMachineComponent.h](../../Source/EscapeGame/Character/Components/StateMachineComponent.h) / [.cpp](../../Source/EscapeGame/Character/Components/StateMachineComponent.cpp)：
  - `HitBreakDuration` 下限放开至 `0.0`（`0` 表示经 `EMontagePlayReturnType::Duration` 自动跟随含 `RateScale` 的完整破势蒙太奇时长，杜绝半途截断起身）。
  - 新增 `bRestorePostureOnKnockDownRecover`（默认 `true`）与 `KnockDownRecoverPostureRatio`（默认 `1.0`）；`StartKnockDown()` 暂停架势回复并移除有效倒地蒙太奇前的硬 `StopAnimMontage()` 改走 `DefaultSlot` 自然交叉淡化；`FinishKnockDownToIdle()` 在退回 `Idle` 与归还 `Arbiter` 前先解除暂停并自动回满架势，立即清除 `State.Status.Executable` 并重臂下一轮 `HitBreak / KnockDown`；`ClearKnockDown()` 对称解除暂停锁。
- [CombatActionArbiterComponent.h](../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.h) / [.cpp](../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.cpp)、[EscapeBossCharacter.cpp](../../Source/EscapeGame/AI/Boss/EscapeBossCharacter.cpp)：新增 `bRouteNormalHitToAdditiveReaction`（`AEscapeBossCharacter` 构造默认开启 `true`），Boss 承受常规 `Hit` 仅触发 `OnAdditiveHitReactionRequested` 播放叠加晃动而不进入 `HitReact` 僵直、不清空待发战术计划；`HitBreak / Block / KnockDown / Stun / Execution / Death` 仍按单调优先级正常硬控打断。
- [EscapeActionFSMTest.cpp](../../Source/EscapeGame/Tests/EscapeActionFSMTest.cpp)、[EscapeBossBrainTest.cpp](../../Source/EscapeGame/Tests/EscapeBossBrainTest.cpp)：扩展 `UnifiedKnockDownAndHitBreakBoundary` 并新增 `CloseRangeDetectionAndNoLaunchImpulse`、`MultiLimbHitboxChannels`、`PoiseNoStunlockAndKnockDownRecovery` 回归用例。

---

## 15:10 - 葛孚亚（`c4750`）新动作导出、导入与蓝图/招式表装配

使用项目既有 Blender 管线 `Intermediate/BossImport/export_c4750_rootmotion_fbx.py`（Blender 4.5.3 LTS）从 `c4750` 资源包批量提取 7 组新 RootMotion FBX，经 `ue-mcp` 导入至 `/Game/AI/BOSS/Godefroy/Animations/`（全部校准 `bEnableRootMotion=true`、`bUseNormalizedRootMotionScale=false`、`RootMotionRootLock=RefPose`），新建并保存 9 份蒙太奇：

### 1. 破势 / 倒地 / 死亡过渡资产（全部装配至 `BP_Boss_Godefroy` `StateMachineComp`）
| 蒙太奇 | 源动画 (`c4750`) | 配置要点 |
| --- | --- | --- |
| `AM_Godefroy_KnockDown` | `AS_Godefroy_Stagger` (`a000_008700`, `5.833s`) | 三段整合蒙太奇：`Start(0.000s→Loop)` 踉跄跪地、`Loop(1.400s→Loop)` 跪地可处决循环（首尾误差 `< 7 mm`）、`End(3.467s→None)` 撑斧起身恢复，`BlendIn=0.20 / BlendOut=0.25` |
| `AM_Godefroy_HitBreak` | `AS_Godefroy_HeavyStagger` (`a000_012020`, `4.600s`) | 原地重踉跄 + 完整起身恢复（`RateScale=1.45`，约 `3.17s`），`HitBreakDuration = 0.0` 自动播完 |
| `AM_Godefroy_ParryStagger` | `AS_Godefroy_HeavyStagger` (`a000_012020`, `4.600s`) | 弹反大硬直 + 完整起身恢复（`RateScale=1.20`，约 `3.83s`），`BlockRecoveryDuration = 0.0` 自动播完 |
| `AM_Godefroy_KnockDownDeath` | `AS_Godefroy_KnockDownDeath` (`a000_011061`, `6.333s`) | 跪地直接倒下死亡，装配至 `KnockDownDeathB/FMontage` 并补齐前后左右四向映射 |

### 2. 新增 5 招 Boss 战斗动作（`DA_Boss_Godefroy_Profile` 总招式 `12 → 17`，反制规则 `6 → 8`）
| MoveId / 显示名 | 源动画 (`c4750`) | 阶段与定位 | 判定通道与新增交互 |
| --- | --- | --- | --- |
| `CloseDoubleSweep`（近身双段交叉斩） | `a000_003011` (`3.667s`) | Phase 2~3 近身双段横扫（`0~480 cm`） | `Axe`（全窗）+ `LeftHand`（首窗），可派生 `QuickLeftSwipe / QuickAxeSlam` |
| `QuickLeftSwipe`（疾风左臂反手挥击） | `a000_003024` (`3.333s`) | Phase 2~3 `0.60s` 超快近身反手（`0~400 cm`） | `LeftHand + DragonHead`，接入近身防贪刀规则 `PunishCloseGreed_LeftSwipe` |
| `LeapingOverheadCleave`（跃步凌空重劈） | `a000_003025` (`4.667s`) | Phase 2~3 中距 `3.2m` 跃步重劈（`240~780 cm`） | `Axe`，接入抓中距翻滚规则 `PunishMidRoll_LeapCleave` |
| `QuickAxeSlam`（疾步重斧压斩） | `a000_003037` (`2.667s`) | Phase 2~3 短节奏前踏压斩（`0~460 cm`） | `Axe`，与 `HorizontalSlash / QuickLeftSwipe` 双向互连派生 |
| `Phase3ChargingRampage`（狂暴突进五连冲斩） | `a000_020006` (`10.000s`) | Phase 3 远距 `19m` 五连冲锋狂斩（`480~1550 cm`） | `Axe`（全窗）+ `LeftHand / DragonHead`（2/4/5 段窗），整招霸体 |

---

## 问题、原因与纠正

1. **`ue-mcp 1.4.15` 默认 daemon 模式在 Antigravity 下连接超时**：`shim.js` 虽拉起 daemon，但在 `language_server` 沙箱下无法建立本地回环 WebSocket。将用户配置 `mcp_config.json` 中 `ue-mcp` 的 `env` 切换为 `UE_MCP_SERVER_MODE=in-process` 后秒连成功并全程稳定执行。
2. **自动化测试单次 `FTimerManager::Tick(2.1f)` 未触发新设计时器**：UE 的 `FTimerManager` 首次 Tick 仅将 `PendingTimerSet` 迁入活跃堆，且同帧受 `GFrameCounter` 防重入保护。测试中改为推进 `++GFrameCounter` 并执行两步 Tick 模拟真实多帧后，全部新增断言一次通过。

---

## 验证结果与下一步

| 验证项 | 执行入口 / 范围 | 结果 |
| --- | --- | --- |
| **编辑器 C++ 完整编译** | `project.build`（`EscapeGameEditor Win64 Development`） | 退出码 `0`（`46.26s`，本项目源码 `0` 错 `0` 警）；后续测试 `.cpp` 调整经 Live Coding 热编通过 |
| **Boss 大脑与判定回归** | `EscapeGame.BossBrain` | **`8/8` 通过**（含 `MultiLimbHitboxChannels`、`CloseRangeDetectionAndNoLaunchImpulse`、`PoiseNoStunlockAndKnockDownRecovery`） |
| **四层状态机与倒地回归** | `EscapeGame.Combat.FSM` | **`11/11` 通过**（含扩展版 `UnifiedKnockDownAndHitBreakBoundary`） |
| **GAS 属性与处决契约** | `EscapeGame.GAS` | **`7/7` 通过** |
| **资产落盘与日志巡检** | `editor.list_dirty_packages` + `Saved/Logs/EscapeGame.log` | `dirtyPackageCount = 0`，无 BranchingPoint 或蒙太奇加载报错 |

### 学到的内容与下一步
- **关键工程经验**：架势归零驱动的 `State.Status.Executable` 锁必须与 `KnockDown` 生命周期形成对称闭环（进入时命名暂停恢复、退出时主动回满架势解除标签），并且 `PostGameplayEffectExecute` 绝不能在架势已归零后继续重置恢复计时器，否则任意持续攻击都会永久锁死 AI；对大体型 Boss 而言，普通受击必须通过常驻基础韧性分流至 `AdditiveSlot`，将全身打断权严格留给破势/弹反/倒地。
- **下一步**：
  1. 在 `BattleScene` PIE 下实机体验葛孚亚破势跪地、自然起身反击、连续压制及 5 个新招式的出招节奏与伤害数值，按手感微调 `PlayRate`、`DamageMultiplier` 与 `KnockDownLoopMinimumDuration`；
  2. 择机复跑独立游戏目标 `EscapeGame Win64 Development`（`EscapeGame.exe`）与全模块 `-NullRHI` 回归。

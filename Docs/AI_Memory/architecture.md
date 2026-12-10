# EscapeGame 项目架构记忆

更新日期：2026-12-08（已完成旧 `UStateMachineComponent` 与 `UEscapeCombatComponent` 彻底退役及被动反应全量迁移至 GAS；保留既有 UI v2、防穿墙摄像机、实时调优台与 Boss 朝向/架势闭环边界）。

本页用于恢复当前源码的职责划分。2026-11-29 已完成两波双 Worktree 架构重构与首轮 PIE 战斗手感调优封版：Wave 1（`wt-build-editor` + `wt-combat-core`）完成 Runtime/Editor 模块边界拆离与战斗 FSM/GAS/攻击运行时/AI 收敛；Wave 2（`wt-dialogue-quest` + `wt-inventory-interact`）完成对话任务跨世界生命周期/存档闭环/控件池、统一世界交互协议、消耗品与增益物品统一异步预留事务及背包 UI 视图模型解耦；随后完成轻重击抢占防护、滞空禁二段跳与离散缓冲 TTL、5 组攻击蒙太奇帧位校准及 BossAttack 空蒙太奇预检与 BT 告警静默。全量通过 Editor 冷编译、非 Editor 独立游戏目标编译、`77/77` 全域回归（增量修改后 `EscapeGame` `70/70` 复跑通过，`LogClass` 未初始化反射错误归零）、555 份核心目录资产校验与 `BattleScene` PIE 基础操控验证（Boss 出招实战待填入 `BP_GA_BossAttack.AttackMontage` 后验收）。

旧结构、方案变更和阶段性判断统一参见[项目技术迭代过程](../History/project_technical_evolution.md)。当前会话与适用的 `AGENTS.md` 决定协作方式；本页不重复保存操作授权规则。

## 1. 项目与模块

EscapeGame 是 UE 5.7 第三人称探索与战斗原型，包含近战、敌人 AI、背包、交互、对话任务和编辑器装配工具。

| 边界 | 当前入口与职责 |
| --- | --- |
| 运行时模块 | [EscapeGame.Build.cs](../../Source/EscapeGame/EscapeGame.Build.cs)：角色、战斗、任务、背包、运行时 UI（已剥离全部编辑器依赖） |
| 编辑器模块 | [EscapeGameEditor.Build.cs](../../Source/EscapeGameEditor/EscapeGameEditor.Build.cs)：GameHUD（含 `BuildAllEscapeUIv2Widgets` 一键 14 WBP 重建）/Quest/Inventory/Dialogue/CharacterAttributes/BatchAnimRootMotion Builder、共享 `EscapeWidgetBlueprintBuilderUtils`（含 2× 超采样 1× 护角 `MakeNineSlice2xBox` 与 `1640×920` 统一页眉 `BuildUnifiedMenuHeader`）、`MontageNotifyOrganizerLibrary` 蒙太奇中文轨道整理库、Weapon/UTA 曲线导入工具与属性默认值详情定制 |
| 资源导入器插件 | [ResourceImporter.uplugin](../../Plugins/ResourceImporter/ResourceImporter.uplugin)：`ResourceImporterEditor` 与插件自己的工具内容 |
| 项目与插件配置 | [EscapeGame.uproject](../../EscapeGame.uproject)：模块、引擎版本与插件开关（`FunctionalTestingEditor` 与 `UE_MCP_Bridge` 已加 `Editor` 目标白名单） |

运行时模块已依赖 `GameplayAbilities`、`GameplayTasks` 和 `GameplayTags`。历史 `Source/EscapeGame/EditorTools/` 已彻底拆离：局内属性菜单（`CharacterAttributesMenuWidget` 等 3 个控件）归位 `Source/EscapeGame/UI/`，其余纯编辑器工具与测试迁入 `Source/EscapeGameEditor/` 并在 [DefaultEngine.ini](../../Config/DefaultEngine.ini) 配置 `[CoreRedirects]` 兼容既有 EUW/蓝图资产；`EscapeGame.Build.cs` 已移除 `Target.bBuildEditor` 分支及冗余 Shader/VM/RHI 依赖。

## 2. 核心对象与状态归属

| 对象 | 持有或协调的内容 |
| --- | --- |
| `AEscapeGameCharacter` | 玩家输入、第三人称相机（`CameraBoom` 默认使用 `UEscapeSpringArmComponent` 环境专属防穿墙，胶囊体与骨骼网格忽略 `ECC_Camera`；第一人称已退役）、按探索/交战态自动收拔刀的装备挂载、快捷栏槽位选择（`SelectHotbarSlot`/`OnSelectedHotbarSlotChanged`，对应 `1–5` 键）、属性菜单输入（`AttributesAction`/`O` 键）与组件聚合；主 HUD 生命周期已移交 `AEscapeGamePlayerController::EnsureHUDForPawn`；将独立分键（含独立 `RollAction`/`IA_Roll`）/跳跃/架势/下蹲/交互请求统一送入 Arbiter，地面出招/弹反/处决期隔离 `AddMovementInput` 防污染 RootMotion，并支持 `ResetForRespawn` |
| `AEscapeGamePlayerController` | 输入上下文、第三人称锁定镜头近身俯仰抑制与偏航死区（`CombatLockCamera.cpp` / `ComputeCombatLockDesiredRotation`，缓存 `CachedLockSpringArm`/`CachedLockTargeting`）、本地玩家唯一 `HUDWidgetInstance` 托管与换 Pawn 重绑（任意全屏菜单或对话开启时自动折叠主 HUD、关闭后自动恢复）、统一 `EscapeUIZOrder`（`MainHUD=0`/`GameplayMenu=20`/`Dialogue=30`/`DebugHUD=100`/`PropertyTuner=110`）、非 Shipping `F6`/`TogglePropertyTuner` 通用实时参数调优台托管（默认非阻塞输入模式）、菜单开启门禁（战斗动作/硬控禁开）、通过解耦委托（含 `QuestJournalWidget::OnCloseRequested`）零闪屏互斥切换背包/属性/任务日志、按 `ActiveSession.bLockPlayer` 控制对话锁移动/显示鼠标、被动受击/入战按中断策略自动中断对话与 UI |
| `UEscapeSpringArmComponent` | 定制第三人称弹簧臂（继承 `USpringArmComponent`）：复用父类延迟与偏移，按 `ProbeChannel`（默认 `ECC_Camera`）扫掠并迭代剔除全部 `APawn`/角色附着物/`ECC_Pawn` 与（开启 `bOnlyCollideWithWorldStatic` 时的）非 `WorldStatic` 物体，提供撞墙拉近与离墙平滑恢复（`CollisionPullInSpeed`/`CollisionRecoverySpeed`） |
| `URuntimePropertyTunerWidget` / `FRuntimePropertyTunerModel` | 非 Shipping 原生 Slate 悬浮调参工作台（`F6` / `TogglePropertyTuner`，零 WBP 依赖，承袭 UI v2 视觉令牌）：纯反射后端严格按「核心自研参数 → 战斗数值 GAS → 引擎基座核心白名单 → 可选引擎进阶」四层稳定排序，支持玩家/敌人/Boss `UEscapeAttributeSet` 实时修改（经 `IsASCReadyForAttributeSet` 守卫走 `SetNumericAttributeBase` 同步 HUD 与实战结算）及一键快捷测试（满血满耐/一键破架势/半血转阶段/1HP 残血）、震动试播、资产下钻、单项/全量恢复、差异导出与 `#if WITH_EDITOR` 回写蓝图 CDO / DataAsset |
| `AAICharacter_1` | 敌人的 ASC、AttributeSet、攻击运行时、4 层 FSM 组件、反应资产配置（`ReactionProfile`）、胶囊体/骨骼网格忽略 `ECC_Camera` 防顶偏镜头及死亡清理 |
| `AEscapeBossCharacter` | Boss 专属角色基类（继承 `AAICharacter_1`），挂载 `UBossTacticalBrainComponent` 作为上层战术大脑；下层动作仲裁与受击/霸体/破势/死亡完全复用既有 4 层 FSM，不污染 `EMasterCombatState` |
| `UBossTacticalBrainComponent` | 数据驱动 Boss 战术大脑（读取 `UBossCombatProfile` DataAsset）：管理阶段筛选、距离/夹角门禁、`SetCoolTime` 冷却降权、防连续复读、玩家公开状态公平“读指令”（含拟人反应延迟、概率与独立规则冷却）、招中 `Window.AI.ComboBranch` 动态派生与 `afterActOdds` 招后对峙节奏；在 `OnRegister`/`BeginPlay` 订阅 `Arbiter::OnPassivePreempted` 与 `OnAdditiveHitReactionRequested`（被动打断即触发 Replan，霸体轻击在 `AdditiveSlot` 叠加晃动），兼容 `CombatEncounterDirector` 外部转阶段与独立血量阈值自触发 Phase 3 |
| `UBossAnimInstance` | Boss 线程安全动画实例（`NativeUpdateAnimation` 采样世界速度/朝向 → `NativeThreadSafeUpdateAnimation` 计算 `ForwardSpeed`/`RightSpeed`/`GroundSpeed`/`bIsMoving`/`bIsDead`/`bIsPhase3`） |
| `AEscapeMeleeEnemyCharacter` | 普通持械敌人的武器/剑鞘装配和攻击中断清理 |
| `UActionRequestComponent` | Layer 1 输入边沿、防连发屏蔽、带离散 TTL 过期裁剪（`MaxBufferHoldSeconds`，`MoveCancel` 持续摇杆豁免）的双门控预输入缓冲（`AllowLatch`/`AllowEmit`）、`Interact` 抑制与 AI 请求汇聚 |
| `UCombatWindowComponent` | Layer 2A 脉冲窗口托管，按 `MontageInstanceId` + 纪元防残留回收并对称同步近战检测 |
| `UCombatActionArbiterComponent` | Layer 2B 唯一 `EMasterCombatState`（含 `Crouching`/`Interacting`）/ `State.Master.*` 与 `EExplorationCombatMode`（`OutOfCombat`/`InCombat`）仲裁中枢，实施两阶段原子切招预检（活跃期保留 `BlockAbilitiesWithTag`，仅在 `MoveCancel`/`BlendOut` 解除）、滞空禁锁存二次跳跃、收招 `MoveCancel` 开放轻重击重开、被动单调优先级表（`Dead > Execution > KnockDown > Stunned > HitReact`）、自洽订阅宿主 `OnDeathRequested` 与 `ResetForRespawn`；不再直接裸写 `State.Debuff.*`/`Action.State.Dead` 或同步任何旧镜像状态机 |
| `UEscapeAbilitySystemComponent` | 能力激活、被动受击/破势/弹反后摇/眩晕/倒地/死亡统一路由（`DispatchDamageReaction` / `ApplyStunReaction` / `RequestDeathReaction` / 4 项 `Ability.Reaction.*` 被动能力自动授予与引用计数移动输入锁）、独立 `UEscapeStaminaCostEffect`（`ConsumeStamina` 不受无敌拦截）、处决/转阶段锁与 GAS 数值提交接口 |
| `UEscapeAttributeSet` | 玩家与敌人的生命、耐力、架势和基础战斗属性；在 `Pre/PostAttributeChange` 统一维护不变量与 `State.Status.Executable` / 死亡广播锁复位（含 `SetHealth`/`SetPosture` 重生路径） |
| `UEscapeAttackRuntimeComponent` | 单次攻击身份、活动实例、池化复用检测器、阵营防友伤过滤与目标去重（默认关 Tick，仅在活跃攻击时开启） |
| `UCombatReactionProfileDataAsset` / `Ability.Reaction.*` | 替代已退役削除的 `UStateMachineComponent`：DataAsset（`DA_Reaction_*`）统一承载全部 29 项受击/破势/弹反后摇/空中大受击/倒地/死亡配置；4 项被动 GAS 能力（`UEscapeHitReactAbility`、`UEscapeStunAbility`、`UEscapeKnockDownAbility`、`UEscapeDeathAbility`）与 2 项 GE（`UEscapeStunEffect`、`UEscapeDeadEffect`）及 `UCombatPostureRecoveryComponent` 架势滞回构成唯一被动反应真源；`State.Debuff.Stun` 仅由独立眩晕授予并驱动 `CharacterAnimInstance::bIsStunned`，`ABP_Final_Samurai` 零修改兼容 |
| `USprintComponent` | 冲刺请求、速度、监听 `OnStaminaChanged` 统一刷新回耐延迟与架势移速缩放；脱战 `OutOfCombat` 跑图免耗耐力，支持 `ResetForRespawn` |
| `UInventoryComponent` | 槽位、数量、未预留库存查询（`GetUnreservedCountOfItem`）、同步物品使用、面向 `Consumable` / `BuffItem` 的统一原子预留事务（`CreateItemUseReservation` / `StartConsumableUse` / `StartBuffItemUse` / `CommitConsumableUse` / `CancelConsumableUse`），以及将 `UEquipmentDefinition`/`UWeaponDefinition` 路由至 `UEquipmentComponent` 执行满包原位原子穿脱换装 |
| `UEquipmentComponent` | 角色 11 槽装备运行时单一事实源（`MainWeapon` + 10 个防具/饰品槽：`Offhand`/`Helmet`/`Chest`/`Gloves`/`Legs`/`Boots`/`Amulet`/`RelicBelt`/`RingLeft`/`RingRight`）；负责 `UEquipmentDefinition` / `UWeaponDefinition` 原子穿脱与满包原位换装、双戒自动择空、按槽施加/回收常驻 `UEscapeEquipmentBonusEffect`（7 维属性聚合）与引用计数 `GrantedTags`，以及 `UEscapeEquipmentSaveGame` 软路径读写闭环 |
| `UDialogueQuestSubsystem` | 跨世界安全的对话会话（弱引用参与方、`OnWorldBeginTearDown`/`OnWorldCleanup`/`OnEndPlay`/`OnDestroyed`/`OnDeathRequested` 自动收尾、`MaxTalkDistance` 周期距离检测、受 Arbiter 与 `FInterruptPolicy` 约束）、任务进度、全局旗标、配置缓存、全局追踪任务与 `UEscapeDialogueSaveGame` 读写闭环 |

角色入口：[玩家](../../Source/EscapeGame/Character/EscapeGameCharacter.cpp)、[控制器](../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp)、[敌人基类](../../Source/EscapeGame/AI/AICharacter_1.cpp)、[普通近战敌人](../../Source/EscapeGame/AI/Enemies/EscapeMeleeEnemyCharacter.h)。

## 3. 属性与 HUD

`UAttributeComponent` 已从当前角色属性路径移除。玩家与敌人分别持有自己的 `UEscapeAttributeSet`，不能重新建立 Sprint 或 HUD 的生命/耐力镜像。

```text
角色持有 ASC + AttributeSet
  → Ability / Sprint / ItemAction 经 GAS 修改数值
  → AttributeSet Clamp 并广播生命、耐力和死亡事件
  → HUD 更新显示；角色执行死亡与 AI 清理
```

- [EscapeAttributeSet.h](../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.h)：属性、访问器和变化事件（含 `OnHealthChanged`/`OnStaminaChanged`/`OnPostureChanged`/`OnDeathRequested`）；基础属性包含攻击、防御、暴击率和暴击伤害。
- [SprintComponent.cpp](../../Source/EscapeGame/Character/Components/SprintComponent.cpp)：只缓存 GAS 对象引用，耐力查询和修改通过属性集/ASC。
- [GameHUDWidget.h](../../Source/EscapeGame/UI/GameHUDWidget.h)：`InitializeGASWidget(AttributeSet, Inventory)`、`BindInteractComponent(InteractComp)`、`BindHotbarCharacter(Character)`；共享 [EscapeUIStyleTokens.h](../../Source/EscapeGame/UI/EscapeUIStyleTokens.h) 视觉令牌，驱动血/耐/架势三联条与扣血延迟残影条、低频附近 Boss 自动探测与 Boss 血/架势双条、顶部罗盘方位刷新、底部 5 格快捷栏、右上角一体化任务追踪及底部居中 `[E]` 交互提示，销毁时对称解除订阅；锁定点由 [CombatLockMarkerWidget.h](../../Source/EscapeGame/UI/CombatLockMarkerWidget.h) 切换常规微星环与可处决古金八芒星双态。
- [CharacterAttributesMenuWidget.h](../../Source/EscapeGame/UI/CharacterAttributesMenuWidget.h)：`InitializeForCharacter(Character)` 渲染独立 `ComputeCombatPower()` 战斗力与实时 GAS 属性，经 `UEquipmentComponent` 绑定全部 11 个装备槽（`Slot_MainWeapon` + 10 个防具/饰品槽）的图标、稀有度色调边框、属性悬浮说明与左/右键点击卸下，空白立绘 `Image_CharacterPortrait` 自动折叠。
- [角色战斗属性默认值](../Reference/Guides/character_attribute_defaults.md)：角色蓝图中的初始值入口，以及详情面板与模块加载问题。

攻击、防御、暴击等属性字段的存在不代表所有公式已经接入。具体效果以 `GameplayEffect` 与 Execution 实现为准。

## 4. 战斗的当前调用边界

详细事实和待办集中在[当前战斗架构](../Architecture/Combat/combat_runtime_overview.md)。本页只保留职责入口：

```text
输入（R1/R2/L2/L1/Dodge/Interact）/ 行为树请求
  → ActionRequestComponent 采样边沿与双门控预输入缓冲
  → CombatActionArbiterComponent 短路仲裁（Level 1 被动抢占 > Level 2 主动请求）
  → GameplayAbility 校验并通过 AttackRuntime 为动作段创建攻击身份
  → Montage 的 Notify / NotifyState 经 CombatWindowComponent（MontageInstanceId + 心跳隔离）同步窗口与检测
  → AttackRuntime 启动独立 Detector，产生命中候选并校验身份/准入/去重
  → HitResolver 统一提交既有 GAS 后端
  → AttributeSet 更新属性；受击/死亡/处决锁回流 Arbiter 触发被动抢占或延迟死亡
```

- [CombatFSMTypes.h](../../Source/EscapeGame/Combat/FSM/CombatFSMTypes.h)、[ActionRequestComponent.h](../../Source/EscapeGame/Combat/FSM/ActionRequestComponent.h)、[CombatWindowComponent.h](../../Source/EscapeGame/Combat/FSM/CombatWindowComponent.h)、[CombatActionArbiterComponent.h](../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.h)：4 层解耦 FSM 中枢实现。
- [EscapeStanceAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeStanceAbility.h)：`L2` 按住架势能力，协作派生强化 `R1`/`R2` 攻击。
- [EscapeLightComboAbility.cpp](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.cpp)：轻击 1–4 段（默认关闭第四段循环以保护重击终结窗）、布尔返参 `HandleLightAttackInput` 防吞键、段间不预停旧 Montage 交由 `DefaultSlot` 按 `BlendIn` 原生等权交叉淡化、起手转向（`AlignAvatarFacingForAttack`）与攻击生命周期。
- [EscapeAttackRuntimeComponent.h](../../Source/EscapeGame/Combat/Attack/EscapeAttackRuntimeComponent.h)：用 `TMap<FGuid, AttackInstance>` 保存活动攻击，每段用 `TSet` 保留已准入目标。
- [EscapeMeleeWeaponDetector.h](../../Source/EscapeGame/Combat/Attack/EscapeMeleeWeaponDetector.h)：武器轨迹检测；轨迹历史属于运行实例，不属于共享动画通知资产。
- [EscapeAttackHitResolver.h](../../Source/EscapeGame/Combat/Attack/EscapeAttackHitResolver.h)：结算入口不承担几何查询，不保存跨攻击可变状态。
- [ANS_MeleeWeaponDetection.h](../../Source/EscapeGame/Combat/Animation/ANS_MeleeWeaponDetection.h)：检测窗口适配器；通过心跳脉冲与 `CombatWindowComponent` 联动。
- [ANS_ComboWindow.h](../../Source/EscapeGame/Combat/Animation/ANS_ComboWindow.h)：连段输入窗口；转发 `MontageInstanceId` 心跳脉冲并交由 `ActionRequestComponent` 双门控消费。
- 处决与转阶段使用 `State.Lock.PhaseTransition` 与 `State.Lock.DeathDeferred` 协同锁定，避免处决过程卡死 Boss 转阶段或触发异步死亡竞态。

`UStateMachineComponent`、`ECharacterState` 与 `UEscapeCombatComponent` 已彻底物理删除；6 份角色/敌人/Boss 蓝图的 29 项反应配置已无损迁移至 `/Game/Combat/Reactions/DA_Reaction_*.uasset` 并完成蓝图清残重保存。`UEscapeGameplayAbility` 分层基类现统一提供 `ScopeLockCount` 延迟结束守卫、`OnGiveAbility` 异步 Montage 预加载、硬控/死亡基类 `ActivationBlockedTags` 门禁、MontageTask/Arbiter 同步及面向 [IEscapeCombatWeaponProvider](../../Source/EscapeGame/Interfaces/EscapeCombatWeaponProvider.h) 的近战窗口模板；索敌系统通过 [IEscapeCombatTargetable](../../Source/EscapeGame/Interfaces/EscapeCombatTargetable.h) 解耦具体敌人类；`UEscapeBossAttackAbility` 已统一经由 `AttackRuntime` + `HitResolver` 结算，受击物理冲量与 AI 黑板仇恨已归位至现役 `RequestDamageReaction`。

角色换装、动作取消和死亡通过 `CombatWindowComponent` 与 `AttackRuntime` 同步作废对应窗口与攻击身份，避免幽灵 Hitbox 或残留无敌。具体动作衔接、成本、伤害和中断规则读取各 Ability 与[4 层 FSM 设计](../Designs/Combat/2026-11-27-elden-ring-fsm-overhaul-design.md)。

敌人 AI 的请求入口在 `AI/Tasks/`；普通小怪与 Boss 的动作选择分离管理：Boss 采用 `UBossTacticalBrainComponent` + 薄行为树（[BTService_BossTacticalEval.h](../../Source/EscapeGame/AI/Services/BTService_BossTacticalEval.h)、[BTTask_BossSelectMove.h](../../Source/EscapeGame/AI/Tasks/BTTask_BossSelectMove.h)、[BTTask_BossApproachAndFace.h](../../Source/EscapeGame/AI/Tasks/BTTask_BossApproachAndFace.h)、[BTTask_BossCombatStrafe.h](../../Source/EscapeGame/AI/Tasks/BTTask_BossCombatStrafe.h)）驱动单一数据驱动 [EscapeBossAttackAbility.h](../../Source/EscapeGame/Combat/GAS/Abilities/EscapeBossAttackAbility.h)（支持 `WeaponSockets` 大斧轨迹扫掠、`AreaSphere` 全向冲击波、TAE 60Hz `TurnSpeedSegments` 招中追角、`Window.Combat.SuperArmor` 局部霸体与 `Window.AI.ComboBranch` 招中无缝派生，并向后兼容旧 CDO 模式）。最终 Boss「接肢」葛孚亚（`c4750`）全套资产位于 `/Game/AI/BOSS/Godefroy/`（保留旧 `/Game/AI/BOSS/BOSS_Gate_Keeper` 资产不变），并已接入 `BattleScene` 的 `BP_CombatEncounter`。Director 管理遭遇阶段，Benchmark 与 Debug 提供观察数据，这些源码入口本身不证明完整 Demo 已通过验收。

## 5. 对话、任务与显示快照

配置、运行时与 UI 显示类型已分层解耦：`UDialogueDefinition` 和 `UQuestDefinition` 描述内容；`UDialogueQuestSubsystem` 持有可变状态（运行时映射对外为 `Transient, BlueprintReadOnly`）；Widget 消费显示快照与对象池。

- 类型头分层：[EscapeQuestTypes.h](../../Source/EscapeGame/Dialogue/EscapeQuestTypes.h)（任务静态/显示快照结构、`FDialogueCondition` 与统一本地化真源 `EscapeQuestText::GetQuestStateDisplayText`）、[EscapeDialogueRuntimeTypes.h](../../Source/EscapeGame/Dialogue/EscapeDialogueRuntimeTypes.h)（`LogEscapeDialogue`、显式初始化全部 7 个布尔位的 `FInterruptPolicy`、运行时与无损存档记录）及伞形兼容头 [EscapeDialogueTypes.h](../../Source/EscapeGame/Dialogue/EscapeDialogueTypes.h)。
- [DialogueParticipantComponent.h](../../Source/EscapeGame/Dialogue/DialogueParticipantComponent.h) 与 [DialogueNPC.cpp](../../Source/EscapeGame/Dialogue/DialogueNPC.cpp)：8 个布尔配置项全部显式初始化（`bCanTalk = true`），新增 `MaxTalkDistance`，移除空 `Tick`，`CanInteract` 校验 `bCanInteract && bCanTalk && !IsConversationActive()`。

| 数据 | 稳定标识与内容 |
| --- | --- |
| `ActiveSession` | 当前对话参与者、DialogueID、CurrentNodeID、生效 `InterruptPolicy` 与会话状态 |
| `DialogueRuntimeMap` | 以 DialogueID 为键，记录节点/选项访问进度、`BranchFlags` 与 `LastTalkPartnerID` |
| `QuestRuntimeMap` | 以 QuestID 为键，记录任务状态与目标进度 |
| `GlobalFlagMap` | 以 FlagID 为键，保存跨对象共享旗标 |
| 配置缓存 | `LoadedDialogueDefinitions`、`LoadedQuestDefinitions` |
| 追踪任务 | `TrackedGameplayTag`；与 Journal 的 `SelectedQuestID` 分开，任务进入终态时自动置空并广播 |

[DialogueQuestSubsystem.cpp](../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.cpp) 已包含以下实际实现：

- **跨世界安全与自动中断**：`Initialize`/`Deinitialize` 监听 `FWorldDelegates::OnWorldBeginTearDown` 与 `OnWorldCleanup`；以 `TWeakObjectPtr` 持有参与方与发起者并对称绑定/解绑 `OnEndPlay`、`OnDestroyed`（PendingKill 安全解绑）与 `UEscapeAttributeSet::OnDeathRequested`；支持 `MaxTalkDistance > 0` 的 0.2s 周期超距中断及 `RequestInterruptConversation` 策略拦截。
- **节点进入与防卡死**：统一 `EnterDialogueNode` 负责写入已看记录、执行 `OnEnterEffects` 并广播 `OnDialogueNodeChanged`；`GetAvailableOptions` 按 `SortOrder` 升序稳定排序；提供 `AdvanceOrCloseConversation()` 与 `SkipConversation()` 消除无选项节点卡死。
- **条件与效果闭环**：`EvaluateCondition` 统一支持 `EConditionCompareMode`，支持 `GlobalFlagIs`（缺键按 `false`）、`QuestStateIs`（缺键按 `NotStarted`）、`DialogueNodeSeen`（支持跨对话扫描）、`ObjectiveCompleted` 与 `HasItem`；`ApplyEffect` 支持 `SetGlobalFlag`、`CloseDialogue`、`StartQuest`（不裸写无定义追踪标签）、`AddObjectiveProgress`（支持 `UQuestDefinition::bAutoComplete`）、`SetQuestState`（终态自动清追踪）、`GiveItem`/`RemoveItem`/`SaveGame`。
- **存档闭环**：[EscapeDialogueSaveGame.h](../../Source/EscapeGame/Dialogue/EscapeDialogueSaveGame.h) 补充 `TrackedQuestID` 与 `FDialogueSaveRecord` 的 `BranchFlags`/`LastTalkPartnerID`，`UDialogueQuestSubsystem` 提供 `WriteStateToSaveGame` / `ReadStateFromSaveGame` / `SaveStateToSlot` / `LoadStateFromSlot`（读档先以 `ForcedBySystem` 结束进行中对话并剔除指向终态任务的追踪标签）。

## 6. 任务与菜单 UI

```text
Subsystem 状态变化
  → QuestID / DialogueNode 事件
  → Widget 按需过滤并查询 FQuestDisplayData / FDialogueNode
  → 对象池复用行控件（Collapsed / SelfHitTestInvisible）
```

- [DialogueWidget.cpp](../../Source/EscapeGame/UI/DialogueWidget.cpp) / [DialogueOptionWidget.cpp](../../Source/EscapeGame/UI/DialogueOptionWidget.cpp)：弱引用持有 Subsystem，单次绑定按钮，接入 `OptionWidgetPool` 对象池、`OnDialogueNodeChanged`/`OnConversationEnded` 监听与 `NativeDestruct` 对称解绑；通过 `GetDisplayOptions()` 支持灰显不可选选项与 `FailureHint`、通过 `ResolveSpeakerDisplayName()` 渲染可读说话人名、绑定 `Button_History` 运行时可滚动对话记录浮层、`Button_Skip`/`Image_SpeakerPortrait`/`Image_ContinueIndicator`、`NativeOnPreviewKeyDown` 键盘焦点恢复与无选项点击推进。
- [QuestJournalWidget.cpp](../../Source/EscapeGame/UI/QuestJournalWidget.cpp)：缓存任务快照、Dirty 刷新、池化复用 `QuestRows`（含 `★ ` 追踪标记）、恢复本地选择、空状态提示及右栏预览（含奖励摘要）；`Button_CloseJournal` 在 C++ 绑定并广播 `OnCloseRequested` 交由控制器收口，追踪按钮在 `SetTrackedQuest` / `ClearTrackedQuest` 间切换。
- [QuestTrackerWidget.h](../../Source/EscapeGame/UI/QuestTrackerWidget.h)：HUD 自动追踪模式下按 `ChangedQuestID` 过滤无关任务刷新、接入 `ObjectiveRowPool` 池化复用目标行，并与 Journal 手动预览保持边界。
- [QuestListRowWidget.h](../../Source/EscapeGame/UI/QuestListRowWidget.h) / [QuestObjectiveRowWidget.h](../../Source/EscapeGame/UI/QuestObjectiveRowWidget.h)：直接依赖轻量头 `EscapeQuestTypes.h`，共享 `EscapeQuestText::GetQuestStateDisplayText`（统一 `ReadyToTurnIn` 为“可交付”）。

Journal 普通关闭使用 `Collapsed` 并保留缓存；退出生命周期才解绑。不能用 `IsInViewport` 代替逻辑打开状态，也不应在 Tick 中重新构建整个任务列表。

WidgetTree、BindWidget 名称、控件类与贴图配置由 Builder 和蓝图共同决定；只读 C++ 无法证明当前资产装配和实际画面正确。最新装配记录见[《星月断章》UI v2 全量拼装与精修日志](../DevelopmentLogs/2026-12-07-ui-v2-astral-elden-assembly.md)（历史重装见[任务 UI 重装日志](../DevelopmentLogs/2026-11-12-quest-ui-reassembly.md)）。

## 7. 背包、物品与交互

[InventoryComponent.h](../../Source/EscapeGame/Inventory/InventoryComponent.h) 用 `TArray<FItemStack>` 保存槽位，提供堆叠、添加/移除、交换、拆分、未预留库存查询（`GetUnreservedCountOfItem`）、可丢弃数量与玩家标记。变化通过 `OnInventoryUpdated` 通知 Menu、Hotbar 和 Slot。

- **数据契约**：[ItemData.h](../../Source/EscapeGame/Inventory/ItemData.h) 声明 `LogEscapeInventory`，`FItemData::ItemType` 显式默认初始化为 `EItemType::Key`（根除未初始化 `EnumProperty` 启动错误），保留既有 DataTable 序列化字段并通过 `UItemDefinition`（`ItemLogic`）作为物品行为单一真源。
- **统一异步蒙太奇预留事务**：`Consumable`（`StartConsumableUse` -> `ASC::StartPotionAction` -> `UEscapeDrinkPotionAbility`）与 `BuffItem`（`StartBuffItemUse` -> `ASC::StartBuffAction` -> `UEscapeBuffAbility`）共享同一套 `FGuid` 预留机制（`CreateItemUseReservation` / `ReserveItemForAsyncUse` / `CommitConsumableUse` / `CancelConsumableUse`）：
  - 发起前统一校验 `GetUnreservedCountOfItem > 0`（防单份物品双花）、角色非 `Dead` 与 `ItemLogic->CanUse`；
  - 提交帧先验证实物库存并优先从 `PreferredSlotIndex` 扣减（槽位变动时倒序回退），扣减成功后再经 `UItemDefinition::ApplyCommittedEffect` 落地实际效果（`UItemAction_Boosting` 重写为直接调用 `ApplyBuff`）；
  - 蒙太奇在 Notify 帧前被打断或激活失败时由 `CancelConsumableUse` 无损回滚预留。
- **道具行为门禁**：[ItemAction_Healing.cpp](../../Source/EscapeGame/Inventory/Items/ItemAction_Healing.cpp)、[ItemAction_RestoreStamina.cpp](../../Source/EscapeGame/Inventory/Items/ItemAction_RestoreStamina.cpp)、[ItemAction_EnhanceStamina.cpp](../../Source/EscapeGame/Inventory/Items/ItemAction_EnhanceStamina.cpp) 与 [ItemAction_Boosting.cpp](../../Source/EscapeGame/Inventory/Items/ItemAction_Boosting.cpp) 均已补齐 `CanUse_Implementation` 准入校验并接入 `LogEscapeInventory`。
- **背包 UI 与 HUD**：纯 C++ 筛选/排序视图模型已抽离至 [InventoryViewTypes.h](../../Source/EscapeGame/Inventory/UI/InventoryViewTypes.h)（`FInventoryFilterState` 与强类型枚举）；[InventoryMenuWidget.h](../../Source/EscapeGame/Inventory/UI/InventoryMenuWidget.h) 通过 `OnRequestCloseMenu` / `OnRequestToggleAttributesMenu` / `OnRequestToggleQuestJournal` 与控制器解耦；[InventoryWidgetStyle.cpp](../../Source/EscapeGame/Inventory/UI/InventoryWidgetStyle.cpp) 缓存软路径贴图查询；[InventoryHotbarWidget.cpp](../../Source/EscapeGame/Inventory/UI/InventoryHotbarWidget.cpp) 补齐 `1..5` 快捷键编号；[GameHUDWidget.cpp](../../Source/EscapeGame/UI/GameHUDWidget.cpp) 重绑定前对称解绑旧 `AttributeSetRef`。
- **统一世界交互协议**：[InteractableInterface.cpp](../../Source/EscapeGame/Interfaces/InteractableInterface.cpp) 与 [PickupInterface.cpp](../../Source/EscapeGame/Interfaces/PickupInterface.cpp) 提供默认 C++ `_Implementation` 修复 `CanInteract`/`CanPickUp` 默认返回 `false` 陷阱；[PickupData.cpp](../../Source/EscapeGame/Interaction/PickupData.cpp) 双实现 `IInteractableInterface` 与兼容 `IPickupInterface` 并移除 `ECC_Visibility` 阻挡防遮挡镜头与索敌；[InteractDoor.cpp](../../Source/EscapeGame/Interaction/InteractDoor.cpp) 经 `Execute_CanInteract` 与 `GetUnreservedCountOfItem` 阻断已开门二次扣钥匙；[InteractComponent.cpp](../../Source/EscapeGame/Interaction/InteractComponent.cpp)（`LogEscapeInteraction`）提供 `FindBestInteractableActor()` 去重、准入过滤、距离平方升序+朝向点积排序及真实返回值校验。

## 8. 动画、布料与工具

[CharacterAnimInstance.cpp](../../Source/EscapeGame/Character/Animation/CharacterAnimInstance.cpp) 在 GameThread 更新时提取移动、状态、冲刺、风力和布料信息，再在 `NativeThreadSafeUpdateAnimation` 中读取缓存计算动画输出。线程边界不能被后续扩展打破。

- [ClothLODControllerComponent.h](../../Source/EscapeGame/Character/Components/ClothLODControllerComponent.h)：按距离、可见性和 Mesh LOD 调整布料质量，包含传送重置。
- [WindSimulationComponent.h](../../Source/EscapeGame/Character/Components/WindSimulationComponent.h)：合成基础风、移动风和噪声风，供动画表现读取。
- [WeaponImportToolLibrary.h](../../Source/EscapeGameEditor/Public/WeaponImportToolLibrary.h)：武器资源与定义资产导入工具（已迁入 `EscapeGameEditor` 并支持失败事务回滚）。
- [GameHUDWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/GameHUDWidgetBuilderLibrary.h)（含 `BuildAllEscapeUIv2Widgets` 一键重建 6 组 14 份规范 WBP）、[QuestJournalWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/QuestJournalWidgetBuilderLibrary.h)、[QuestTrackerWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/QuestTrackerWidgetBuilderLibrary.h)、[InventoryWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/InventoryWidgetBuilderLibrary.h)、[CharacterAttributesWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/CharacterAttributesWidgetBuilderLibrary.h)、[DialogueWidgetBuilderLibrary.h](../../Source/EscapeGameEditor/Public/DialogueWidgetBuilderLibrary.h)：均已收敛至 `EscapeGameEditor` 并复用共享 `EscapeWidgetBlueprintBuilderUtils`（含 `MakeNineSlice2xBox` 2× 超采样 1× 护角封装与 `BuildUnifiedMenuHeader` `1640×920` 统一页眉），运行时任务/库存/属性规则仍归各系统。
- [ResourceImportToolLibrary.h](../../Plugins/ResourceImporter/Source/ResourceImporterEditor/Public/ResourceImportToolLibrary.h)：独立插件中的资源导入后端；安装和重建步骤见[使用指南](../Reference/Guides/resource_importer_euw_setup.md)。
- [UTACurveToolLibrary.h](../../Source/EscapeGameEditor/Public/UTACurveToolLibrary.h)：数学曲线采样与编辑器资产写入（已迁入 `EscapeGameEditor`）。

工具代码、编辑器资产生成与游戏运行效果是不同验证层次；文档维护不触发工具执行或 UE 编译。

## 9. 继续工作前读什么

1. 先按任务定位本页对应的源码入口，再看相关设计和最近日志；不要重新加载整份旧方案。
2. 战斗状态与待办读[当前战斗架构](../Architecture/Combat/combat_runtime_overview.md)；演变原因读[技术迭代过程](../History/project_technical_evolution.md)。
3. 属性默认值问题读[配置指南](../Reference/Guides/character_attribute_defaults.md)和[2026-11-13 诊断](../DevelopmentLogs/2026-11-13.md)。磁盘存在 DLL、模块清单指向 DLL 和进程已经加载 DLL 是三件事。
4. 对话任务以当前 Subsystem 为准；历史架构或设计里的“尚未实现”不能覆盖已存在源码，也不能据源码推断运行通过。
5. 修改性能敏感路径前确认数据归属、每帧查询和委托生命周期；本页列出的容器和缓存是现有结构，不是新增优化已经生效的证明。

## 10. 当前验证边界

截至 2026-11-29（完成 Wave 1/Wave 2 四路 Worktree 架构级重构，以及面向 PIE 实机手感的战斗 FSM/GAS 仲裁升级与 `ue-mcp` 蒙太奇/蓝图资产校准）：
- **Editor 冷编译**：`Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`）退出码 `0`（`23.46s`，本项目源码 `0` 错 `0` 警）。
- **非 Editor 独立游戏目标构建**：`Build.bat EscapeGame Win64 Development` 退出码 `0`（`39.86s`，成功生成 `EscapeGame.exe`，本项目源码 `0` 错 `0` 警），实证 Runtime/Editor 模块边界持续保持纯净。
- **全量无头自动化测试**：`EscapeGame.GAS+EscapeGame.CombatEncounter+EscapeGame.Combat.FSM+EscapeGame.CombatBenchmark+EscapeGame.Dialogue+EscapeGame.Inventory+EscapeGame.Interaction+EscapeGame.UI+EscapeGame.Editor+ResourceImporter.Editor`（`-NullRHI`）共 **`77/77` 全部通过（`0` 失败，`LOGCLASS_INIT_ISSUES=0`）**，含新增的 `BufferTTLAndAirborneJumpGate`（离散预输入 TTL 与滞空防落地二连跳）与 `PowerAttackPreemptionProtectionAndComboInputBool`（重击活跃期防轻击抢占、第四段默认禁循环及未开窗防吞键）。
- **编辑器资产与契约巡检（`ue-mcp`）**：`/Game/ThirdPerson/Blueprints`（11/11）、`/Game/EditorTools`（2/2，已修复 `EUW_WeaponImporter` 失效 `BaseDamage` 引脚）、`/Game/UI`（185/185）与 `/Game/AI`（357/357）全量校验有效且零报错零警告；轻击 1–4 段与重击蒙太奇已按 60fps 骨骼采样校准 `BlendIn`、`ANS_ComboWindow` 与 `MoveCancel`；`BP_GA_LightCombo_Yuno` 已同步关闭 `bLoopLightCombo`。
- **尚未覆盖边界**：2026-11-30 已完成仓库目录整理、合入 `main`（`d08ad64`）、11 槽装备后端扩展，以及 **Boss 战术大脑与「接肢」葛孚亚（`c4750`）全套战斗闭环**：
  - `Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`）与 `Build.bat EscapeGame Win64 Development` 双目标均 `0` 错 `0` 警通过；
  - `-NullRHI` 全域回归（`EscapeGame.BossBrain+EscapeGame.GAS+EscapeGame.CombatEncounter+EscapeGame.Combat.FSM+EscapeGame.CombatBenchmark+EscapeGame.Dialogue+EscapeGame.Inventory+EscapeGame.Interaction+EscapeGame.UI+EscapeGame.Editor+ResourceImporter.Editor`）共 **`86/86` 通过（`0` 失败，`LOGCLASS_INIT_ISSUES=0`）**；另注：既有前置 `EscapeGame.Equipment.AllTenSlotsAndGASStats` 在 `EscapeEquipmentTest.cpp:48` 存在 `AbilityActorInfo.IsValid()` 断言失败（属独立装备分支历史遗留，未在 Boss 轮次改动）；
  - `/Game/AI/BOSS/Godefroy` 下 121 份资产（骨架/网格/38 贴图/4 PBR 主材质/16 MI/29 动画含 `bUseNormalizedRootMotionScale=false` 校准/23 蒙太奇含 TAE 窗口与中文轨道/BlendSpace/ABP/DA/BB/BT/Controller/BP）全量校验有效（`0` 错 `0` 警）；
  - `BattleScene` PIE 实机验证确认 `BP_CombatEncounter` 自动生成 `BP_Boss_Godefroy`，完成材质渲染、接地站位、接近转向、大斧插槽轨迹命中（`BP_Yuno0` 扣血）及 60% 血量切入三阶段并触发 `StormWhirlwind` 范围攻击（PIE 日志 `0` 错 `0` 警）。玩家侧手动操作连招手感、弹反/处决配对与完整通关体验仍待后续人工实战微调。
- **2026-12-07《星月断章》UI v2 专题验证边界**（详见[UI v2 全量拼装与精修日志](../DevelopmentLogs/2026-12-07-ui-v2-astral-elden-assembly.md)）：
  - `Build.bat EscapeGameEditor Win64 Development`（含 UHT `-WarningsAsErrors`）0 错 0 警通过（最终增量 `8.47s`）；`BuildAllEscapeUIv2Widgets` 成功重建并保存全部 6 组 14 份规范 WBP，`BattleScene.umap` 零修改；
  - 编辑器内自动化测试 `EscapeGame.UI`（`6/6`）+ `EscapeGame.Editor`（`11/11`）共 **`17/17` 通过（`0` 失败、`0` 错误）**；
  - `BattleScene` PIE 实机截图（`2552×1329`）经两轮视觉终审全部 **`5/5 PASS`**（战斗 HUD、行囊背包、角色属性、任务日志、叙事对话）；
  - 未覆盖项：本 UI 轮次未复跑独立游戏目标 `EscapeGame.exe` 及非 UI 模块全量 `-NullRHI` 回归。

- **2026-12-07 ~ 2026-12-08 摄像机防穿墙与通用实时参数调优台专题验证边界**（详见[摄像机防穿墙与实时参数调优台日志](../DevelopmentLogs/2026-12-07-camera-anticlip-and-runtime-property-tuner.md)）：
  - `Tools/build/Build-Cold.ps1`（`EscapeGameEditor Win64 Development`）与 `Build.bat EscapeGame Win64 Development -NoUBTMakefiles` 双目标均 `0` 错 `0` 警通过（已清除历史 HotReload DLL，确认 `Source/EscapeGame` 零编辑器依赖泄漏）；
  - 无头 CDO & `BattleScene` 审计实证 `BP_Yuno:CameraBoom` 已切换为 `EscapeSpringArmComponent`，且 `BP_Yuno` / `BP_Enemy_Katana` / `BP_Boss_Godefroy` 胶囊体与骨骼网格均对 `ECC_Camera = ECR_Ignore`；
  - `-NullRHI` 专项测试 `EscapeGame.UI` **`8/8` 全部通过**（`0` 失败、`0` `ensure`、`0` `LogClass` 错误，含新增 `CameraAntiClipAndCloseLock`、`RuntimePropertyTunerReflection`、`RuntimePropertyTunerGASAndTiering`）；
  - 未覆盖项：冷编译后的防穿墙手感与三段式 `F6` 调优面板待重开编辑器在 PIE 中实机确认，且未在本专题内复跑非 UI 模块全量跨系统 `-NullRHI` 回归。

- **2026-12-07 Boss 葛孚亚与敌人出招朝向/RootMotion 追踪修复边界**（详见[Boss 闭环与朝向追踪修复日志](../DevelopmentLogs/2026-12-07-boss-godefroy-ai-assets-and-targeting.md)）：
  - `BTTask_BossApproachAndFace` 解耦 `ApproachFaceToleranceDeg = 22°` 与选招宽扇区，改用无胶囊体半径叠加的 `FAIMoveRequest` 消除近距死区并在后撤期保持面朝目标；`EscapeBossAttackAbility` 与 `EscapeEnemyMeleeAbility` 均接入基于 `ExtractRootMotionFromTrackRange(0, Position)` 的累计 RootMotion 偏航补偿（追踪对准 `TargetYaw + AnimRootYaw`），并在命中判定窗口期锁向；`DA_Boss_Godefroy_Profile` 13 招 `TurnSpeedSegments` 已按真实检测帧重配；
  - `Build.bat EscapeGameEditor Win64 Development`（含同步升级的 `UE_MCP_Bridge 1.4.15`）`0` 错 `0` 警通过（增量 `6.01s`）；`-NullRHI` `EscapeGame.BossBrain.*` **`5/5` 通过**；`BattleScene` PIE 实机复测确认消除 `LungeDoubleSlash` 反向倒冲与 `355 cm` 死区罚站；
  - 未覆盖项：本朝向修复轮次尚未复跑独立游戏目标 `EscapeGame.exe` 及除 `BossBrain` 外的跨模块全量 `-NullRHI` 测试。

- **2026-12-08 旧 `UStateMachineComponent` / `UEscapeCombatComponent` 彻底退役与被动反应 GAS 化验证边界**（详见[退役旧 StateMachine 迁移至 GAS 日志](../DevelopmentLogs/2026-12-08-retire-statemachine-to-gas.md)，已线性合入 `refactor/wave2-full-integration @ 08e933b` 并清理隔离工作树）：
  - 物理删除 `StateMachineComponent.{h,cpp}` 与 `EscapeCombatComponent.{h,cpp}`，全部 29 项序列化配置无损迁入 `/Game/Combat/Reactions/DA_Reaction_*.uasset` 并绑定到 6 份角色/敌人/Boss 蓝图；重保存后无头复检 6 份蓝图与 `ABP_Final_Samurai` 均 **0 错 0 警** 加载（`ReactionProfile` 全量一致）；
  - 工作树内 `Build.bat EscapeGameEditor Win64 Development` 与非 Editor 独立游戏目标 `Build.bat EscapeGame Win64 Development`（含 UHT `-WarningsAsErrors`）双目标均 `0` 错 `0` 项目告警通过（成功生成 `EscapeGame.exe`，实证 Runtime/Editor 模块边界纯净）；合入主目录后 `EscapeGameEditor Win64 Development` 完整编译再次 `0` 错 `0` 警通过（`129.18s`）；
  - `-NullRHI` 全域回归（`EscapeGame.Combat.FSM+EscapeGame.GAS+EscapeGame.BossBrain+EscapeGame.Equipment+EscapeGame.CombatEncounter+EscapeGame.CombatBenchmark+EscapeGame.Dialogue+EscapeGame.Inventory+EscapeGame.Interaction+EscapeGame.UI+EscapeGame.Editor+ResourceImporter.Editor`）共 **`102/102` 全部通过（`0` 失败，`StateMachineComp`/`EscapeCombatComp`/`LogClass` 告警 `0` 条）**，含修复的历史 `EscapeGame.Equipment` `4/4` 回归以及新增的 `EscapeGame.Combat.FSM.GASPassiveReactionsAndBugFixes`（覆盖非法眩晕拦截、`HitBreak`/`Stun` 标签语义分离、`UEscapeBuffAbility` 空载荷预检、Dodge→Roll 重叠 I-Frame 保持）；
  - 未覆盖项：编辑器 PIE 实机受击/破势/弹反后摇/倒地起身/死亡/空中大受击手感与动画表现待人工实机验收。

不在架构记忆中维护旧 PID、端口、资产数量、逐批编译状态和固定帧数；这些现场证据留在对应开发日志与统一的迭代过程。

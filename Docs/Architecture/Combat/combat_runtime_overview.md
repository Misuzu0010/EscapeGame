# 战斗运行时职责与当前证据

整理日期：2026-12-08。本页集中维护战斗源码中的职责和已记录的验证边界（已同步旧 `UStateMachineComponent`/`UEscapeCombatComponent` 退役与 GAS 被动反应重构）。本轮记录的编译、无头自动化测试与蓝图清残复检均不包含 PIE 游戏内实操验收。

[返回文档导航](../../README.md) · [项目技术迭代过程](../../History/project_technical_evolution.md) · [12 月 8 日退役旧 StateMachine 至 GAS 日志](../../DevelopmentLogs/2026-12-08-retire-statemachine-to-gas.md) · [11 月 27 日重构日志](../../DevelopmentLogs/2026-11-27.md)

## 源码职责

| 对象 | 职责 | 源码入口 |
| --- | --- | --- |
| 玩家 / 敌人 Character | 持有 ASC、属性集、攻击运行组件与 4 层 FSM 组件，提供输入、Mesh、武器与动画上下文 | [玩家](../../../Source/EscapeGame/Character/EscapeGameCharacter.h)、[敌人](../../../Source/EscapeGame/AI/AICharacter_1.h) |
| `UActionRequestComponent` | 统一采样玩家独立分键/架势长按边沿与 AI 行为树请求，托管双门控预输入（`AllowLatch`/`AllowEmit`）与 `Interact` 长按抑制 | [动作请求组件](../../../Source/EscapeGame/Combat/FSM/ActionRequestComponent.h) |
| `UCombatWindowComponent` | 以 `MontageInstanceId` + 脉冲纪元隔离托管战斗窗口，`BlendOut`/打断时对称关闭窗口与近战检测 | [战斗窗口组件](../../../Source/EscapeGame/Combat/FSM/CombatWindowComponent.h) |
| `UCombatActionArbiterComponent` | 唯一 `EMasterCombatState` 与 `State.Master.*` 仲裁中枢（`Level 1 被动抢占 > Level 2 主动请求`） | [动作仲裁组件](../../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.h) |
| GameplayAbility | 编排当前动作、成本、动作合法性、Montage 与结束清理；含独立 `L2` 架势能力 `UEscapeStanceAbility` | [能力目录](../../../Source/EscapeGame/Combat/GAS/Abilities)、[架势能力](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeStanceAbility.h) |
| `UEscapeAbilitySystemComponent` | 接通 GAS、能力激活、被动受击/破势/弹反/眩晕/倒地/死亡统一路由（`DispatchDamageReaction` / `ApplyStunReaction` / `RequestDeathReaction`）、处决/转阶段锁与数值修改入口 | [ASC](../../../Source/EscapeGame/Combat/GAS/EscapeAbilitySystemComponent.h) |
| `UEscapeAttributeSet` | 保存生命、耐力、架势等数值，维护属性约束及变化回调（`OnDeathRequested`） | [属性集](../../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.h) |
| `UEscapeAttackRuntimeComponent` | 持有单次攻击身份、上下文、目标去重和检测器，受理候选命中 | [攻击运行组件](../../../Source/EscapeGame/Combat/Attack/EscapeAttackRuntimeComponent.h) |
| `UEscapeMeleeWeaponDetector` | 跟踪武器 Start/End Socket 的运动，产生候选命中 | [近战检测器](../../../Source/EscapeGame/Combat/Attack/EscapeMeleeWeaponDetector.h) |
| `FEscapeAttackHitResolver` | 接收已准入的候选，接通既有防御与 GAS 数值结算 | [命中结算](../../../Source/EscapeGame/Combat/Attack/EscapeAttackHitResolver.h) |
| AnimNotify / AnimNotifyState | 只向 `CombatWindowComponent`（回退 ASC）转发带 `MontageInstanceId` 的动画脉冲与来源身份 | [动画通知目录](../../../Source/EscapeGame/Combat/Animation) |
| `UCombatReactionProfileDataAsset` & GAS 被动反应能力 | 承载全部 29 项受击/破势/弹反后摇/空中大受击/倒地/死亡数据资产（`DA_Reaction_*`），由 `UEscapeHitReactAbility`、`UEscapeStunAbility`（`UEscapeStunEffect`）、`UEscapeKnockDownAbility`、`UEscapeDeathAbility`（`UEscapeDeadEffect`）与 `UCombatPostureRecoveryComponent` 架势滞回协同执行，直接通过 `State.Debuff.Stun` 驱动 `CharacterAnimInstance::bIsStunned`（`ABP_Final_Samurai` 零修改兼容） | [反应配置资产](../../../Source/EscapeGame/Combat/CombatReactionProfileDataAsset.h)、[共享反应类型](../../../Source/EscapeGame/Combat/CombatReactionTypes.h) |
| Controller / Behavior Tree | 选择目标与动作，通过 `ActionRequestComponent` / Arbiter 请求能力执行 | [AI目录](../../../Source/EscapeGame/AI) |

玩家 `PossessedBy` 与 `BeginPlay` 接通幂等的 ActorInfo 初始化并绑定 `OnDeathRequested`；AI 在 `BeginPlay` 初始化 ASC 并在权限允许时授予启动能力。这里仅描述已读源码与无头测试覆盖范围，不据此声称网络同步或完整联机验收通过。

`UStateMachineComponent`、`ECharacterState` 与 `UEscapeCombatComponent` 均已彻底退役删除（相关配置已全部迁移至 `/Game/Combat/Reactions/DA_Reaction_*.uasset`）。新增战斗动作、窗口与被动反应必须接入 `ActionRequestComponent`、`CombatWindowComponent`、`CombatActionArbiterComponent` 与 GAS `Ability.Combat.*` / `Ability.Reaction.*`。

## 近战与动画的连接

```text
输入 / 行为树
  → GameplayAbility 创建攻击上下文和句柄
  → Montage 通知报告检测窗口
  → AttackRuntime 启动本次动作的武器轨迹检测器
  → 检测器提交候选命中
  → AttackRuntime 校验身份、来源、目标门禁并去重
  → HitResolver 接通 GAS 数值和受击处理
```

攻击身份和采样历史属于运行实例，不能存入多角色共用的通知资产。`EndDetection` 关闭窗口但保留本段去重；`EndAttack` 先作废身份再停止检测；换装、取消、退出世界通过对应清理入口停止旧实例。

| 通知 | 源码中的用途 |
| --- | --- |
| `ANS_MeleeWeaponDetection` | 接近战检测 Begin/End；Branching Point 直接转发 Payload 的 Montage 实例身份 |
| `ANS_ComboWindow` | 通过 Queued 通知转发连段输入窗口的开关和 Montage 实例身份 |
| `ANS_CombatWindow` | 转发闪避取消、无敌、弹反等标签窗口 |
| `AN_ApplyBuff` / `AN_UsePotion` | 发送效果提交时机；实际合法性、数量与效果由接收者处理 |

前三段轻击在 Combo 窗口开放时收到轻击输入，即刻播放下一段。第四段在允许循环时用同一流程接回第一段。窗口结束只关闭输入许可。换段时先清理旧窗口和旧攻击实例，再播放新 Montage。对应入口见 [LightCombo 源码](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.cpp)。

历史变更：[攻击检测与动画通知](../../History/project_technical_evolution.md#animation-notify)、[近战生命周期](../../History/project_technical_evolution.md#melee-lifecycle)。

### 玩家输入流（魂系独立分键与架势模型）

Enhanced Input 将实体按键映射为布尔动作，[`EscapeGameCharacterInput.cpp`](../../../Source/EscapeGame/Character/EscapeGameCharacterInput.cpp) 将按住/松开边沿统一送入 [`UActionRequestComponent`](../../../Source/EscapeGame/Combat/FSM/ActionRequestComponent.h)，[`UCombatActionArbiterComponent`](../../../Source/EscapeGame/Combat/FSM/CombatActionArbiterComponent.h) 结合 [`UCombatWindowComponent`](../../../Source/EscapeGame/Combat/FSM/CombatWindowComponent.h) 下发的 `AllowLatch`/`AllowEmit` 双门控决定缓冲与立即释放：

| 输入动作 (`IMC_Default`) | 默认按键绑定 | FSM 动作请求与行为 |
| --- | --- | --- |
| `IA_Attack` (`R1`) | `LeftMouseButton` | 独立轻击（无长按阈值阻塞）；地面连段/衔接重击或派生 `L2` 架势轻击；空中自动转为空中攻击；面对可处决/弹反后刚体目标由 Arbiter 优先吸附处决 |
| `IA_PowerAttack` (`R2`) | `ThumbMouseButton2`、`Gamepad_RightTrigger`、`C` | 独立重击（已移除旧 `0.3s` Hold 触发器，且 `BP_GA_PowerAttack_Yuno` 已设 `bRequirePowerAttackReadyTag=False`）；在 `L2` 架势中按 `R2` 触发强化重击（默认伤害倍率 +0.35、削韧 +15） |
| `IA_Stance` (`L2`) | `ThumbMouseButton`、`Gamepad_LeftTrigger`、`Q` | 按住进入 `UEscapeStanceAbility`（维持 `Action.State.Stance` 与移动减速 `0.65x`），期间配合 `R1`/`R2` 派生战技招式，松开或被回避/受击打断时退出 |
| `IA_Parry` (`L1`) | `RightMouseButton` | 独立弹反；玩家主攻/弹反/处决能力期间按 `L1` 会受 Arbiter 与 `ActivationBlockedTags` 门禁仲裁，弹反仅裁定敌方/无敌对标签的来袭攻击 |
| `IA_Dodge` | `LeftAlt` | 单按即零延迟闪避（移除旧 `0.28s` 双击等待）；在可取消窗与 `BlendOut` 收招阶段按优先级抢占攻击/架势/喝药 |
| `IA_InteractCharacter` | `E` | 仅在 `CanInteract()` 允许时触发世界交互，成功后进入短时 `Interacting` 护盾态（阻止同帧误挥刀）；且按住 `Interact` 期间抑制 `R1`/`R2`/`L2`/`L1` 误触发 |
| `IA_Crouch` | `LeftControl` | 经 `CanCrouch()` 仲裁校验，出招/闪避/冲刺/跳跃/受击时通过 `EnsureStandingFromCrouch()` 自动同步起身退蹲 |

### 探索脱战 ↔ 交战警戒双模式与第一人称退役

- **探索脱战态 (`OutOfCombat` / `State.CombatMode.OutOfCombat`)**：默认无锁与无敌对威胁态下维持探索模式；`USprintComponent` 跑图冲刺免耗耐力（`bFreeSprintOutOfCombat = true`），`AEscapeGameCharacter` 根据 `UWeaponDefinition::SheathedWeaponSocketName` 自动将武器收回剑鞘挂点；允许开启 NPC 日常对话与全屏探索菜单。
- **交战警戒态 (`InCombat` / `State.CombatMode.InCombat`)**：出招、架势、弹反、处决、锁定目标、承受伤害或遭遇导演处于活跃战斗阶段时自动激活；冲刺恢复耐力消耗，武器切回手持 `AttachSocketName`，日常对话禁止开启且受击/入战自动中断正在进行的非强制对话，并关闭阻塞游戏输入的菜单 UI；脱离行为、锁定与威胁超过 `OutOfCombatDelaySeconds`（默认 `6.0s`）自动退回 `OutOfCombat`。
- **第一人称退役**：移除 `FirstPersonCameraComponent` 运行时实例与 `ToggleCameraAction` 输入绑定（`IMC_Default` 已解绑 `IA_ToggleCameraMode` `V`，`BP_Yuno` 与 `BP_ThirdPersonCharacter` 的 `ToggleCameraAction` 已设为 `None`），仅保留第三人称战斗与探索视角。

连段与重击、闪避预输入均采用双门控：未到取消/连段发射窗但允许预输入锁存（`AllowLatch`）时保留在请求槽位，待 `AllowEmit` 开放瞬间即刻由 Arbiter 发出并消费；若因体力不足或硬控（`Dead`/`KnockDown`/`Stunned`/`Execution`）被拒，则清理冲突缓冲。轻击前四段衔接规则见 [LightCombo 源码](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.cpp)。

背包、任务日志、角色属性和对话通过 `EscapeGamePlayerController` 统一接管输入。接管时清理按住键位、`ActionRequestComponent` 缓冲与持续移动请求；菜单快捷键仍能关闭菜单。

### 第三人称中键锁定

- 输入：`BattleScene` 使用的 Yuno、控制器和 `IMC_Default` 已在编辑器回读确认，中键走布尔动作 `IA_LockOn` 的 `Started`。再按一次解除；菜单持有输入时不会发起锁定（第一人称模式已废弃，仅保留第三人称相机）。
- 选敌：[CombatTargetingComponent](../../../Source/EscapeGame/Combat/Targeting/CombatTargetingComponent.cpp) 是唯一锁定状态。按键时在玩家周围查询 Pawn 碰撞，只接收存活、可锁定的 `AAICharacter_1`。锁定点必须投进本地玩家实际画面，且从镜头到锁定点的 `Visibility` 射线无遮挡。默认以画面高度的 4% 为屏幕中心距离档宽，同档选离玩家近的，单次扫描不排序。最大距离默认 2000 UU，从玩家位置计算。
- 表现：[控制器镜头](../../../Source/EscapeGame/Camera/CombatLockCamera.cpp) 用弹簧臂起点到目标锁定点的方向平滑控制第三人称视角，不修改角色转向模式。[原生标记](../../../Source/EscapeGame/UI/CombatLockMarkerWidget.cpp) 仅为当前目标绘制菱形，和镜头使用同一个锁定点；目标遮挡、出画或菜单打开时不画，不接管输入。现有镜头震动仍由 Camera Manager 叠加。
- 退出：锁住后不自动换人；只在锁着时以 10 Hz 检查目标存活、距离和遮挡。遮挡宽限默认 0.35 秒。换 Pawn、玩家死亡或目标失效会清锁。暂不绑定鼠标拨动切换，也不新增联机目标复制。
- 调参：玩家蓝图的 `CombatTargetingComp` 可改「最大锁定距离」「锁定中心优先档宽」「遮挡宽限时长」；在 `BP_ThirdPersonPlayerController` 类默认值可改「锁定镜头跟随速度」和「锁定镜头俯仰偏移」。俯仰偏移默认 0°、范围 -20° 至 20°，负值往下看，正值往上看；只改锁定后的构图，不移动敌人身上的标记挂点。敌人蓝图可以关闭「允许玩家锁定」，或通过「锁定点插槽」指定骨骼或插槽；默认取胶囊中心上方 45% 半高。

### 敌人被弹反后摇

玩家弹反成功后仍通过原有 GAS 效果削减攻击者架势并拦截原命中；即使没有实际架势减量，也向攻击者提交带 `Ability.Combat.Parry` 标记的反应请求。为状态机配置了「被弹反后摇蒙太奇」的敌人在未被更高优先级控制时进入 `Block`；未配置的角色仍走原有架势规则。

太刀小怪进入 `Block` 时，先让战斗动作门禁失效，再取消当前近战能力并清除武器检测。行为树的战斗和巡逻分支沿用现有受控门禁。`BP_Enemy_Katana` 只使用 `AM_Enemy_Block_Hit_Break`，其素材为 `AS_Block_Hit_Break_Seq`，不联播其它 Block 片段。普通受击与重复弹反不重播或延长后摇，死亡、倒地和眩晕仍可抢占。

手感配置位于各角色/敌人蓝图绑定的 `ReactionProfile`（`UCombatReactionProfileDataAsset`，资产位于 `/Game/Combat/Reactions/DA_Reaction_*`）：`Combat → Hit Reaction` 有「普通受击硬直时长」和「破势硬直时长」；`Combat → Block` 有「被弹反后摇时长」。后者填 `0` 时使用蒙太奇实际时长（播放失败时用破势硬直时长兜底），填正数时以配置秒数解除行动锁且不改变播放速率。时长小于动画时，解锁时会淡出仍在播放的蒙太奇；大于动画时，动画结束后仍会等剩余后摇。

## 属性与道具

数值来源为 `UEscapeAttributeSet`；冲刺组件保存冲刺行为和速度控制，HUD 订阅属性变化。配置步骤、蓝图迁移值和面板问题统一维护于 [角色属性默认值](../../Reference/Guides/character_attribute_defaults.md)。

Buff 与喝药共用“动画只报告提交点”的原则，但消费时机不同。Buff 的具体消费规则不得由喝药流程推导；喝药用预留身份连接动画播放、单次提交和取消释放。操作步骤保留在 [道具动画桥接清单](../../Plans/Combat/2026-10-23-item-animation-bridge-checklist.md)，演变记录见 [道具事务](../../History/project_technical_evolution.md#item-animation)。

## 记录到的验证及其范围

| 证据时间 | 原文记录 | 能支持的结论 | 不能扩大的结论 |
| --- | --- | --- | --- |
| 2026-09-17 | 开发日志记录统一冷编译复验通过 | 当批修复有构建依据 | 不代表之后每批源码均已编译 |
| 2026-11-10 | Combo 新类冷编译记录、EscapeGame-2628 热重载记录及资产回读 | 对应批次的类、引用和结构已有证据 | 不等于所有连段、取消、药水和双人动画运行通过 |
| 2026-11-10 | 近战窗口运行日志记录了采样和停止，单帧峰值最高 435 | 该次运行曾执行采样；软预算超限值得后续测量 | 未带完整攻击身份，不能证明每段伤害、去重或覆盖全部正确 |
| 2026-11-12 | 普通小怪源码与独立资产装配日志 | 当批用户报告 C++ 编译成功，资产引用和导航查询有回读 | 仍不能据此标记普通小怪战斗和移动运行验收完成 |
| 2026-11-13 | 属性配置和模块加载诊断日志 | 默认值回读与新旧 DLL 状态有记录 | 新面板加载、最终构建和 PIE 结果需各自证据 |
| 2026-11-27 | 4 层 FSM 重构、魂系独立分键、非战斗↔战斗闭环、探索/交战双模式与第一人称退役：`Build-Cold.ps1` 退出码 `0`、`42/42` 无头自动化测试（GAS/Encounter/FSM/Dialogue）及 `ue-mcp` 9 份蓝图/输入校验 | 新 FSM 组件与 42 项自动化用例（含非战斗闭环/复活与脱战免耐冲刺）、9 个蓝图/AnimBP `compile_all`/`validate`（0 错 0 警）及 `IMC_Default` / `BP_Yuno` / `BP_ThirdPersonCharacter` / `BP_GA_PowerAttack_Yuno` 持久化修改已有证据 | 不替代 PIE 实机手感试玩、下蹲/收拔刀动画实景表现与 Boss 三阶段完整通关验证 |
| 2026-12-08 | 退役 `UStateMachineComponent`/`UEscapeCombatComponent` 并迁移被动反应至 GAS（`refactor/wave2-full-integration @ 08e933b`）：工作树 `EscapeGameEditor` 与非 Editor `EscapeGame.exe` 双目标 + 主目录 `EscapeGameEditor` 完整编译均退出码 `0`、6 份 `DA_Reaction_*` 无损迁移与 6 份角色/敌人/Boss 蓝图 + `ABP_Final_Samurai` 复检 `0` 错 `0` 警、`-NullRHI` 全域自动化测试 `102/102` 通过（`0` 失败） | 4 项被动 GAS 能力、2 项 GE、架势滞回迁移、Arbiter 瘦身、历史 3 处战斗/测试 Bug 修复、Runtime/Editor 边界纯净与 6 份蓝图清残均有构建与无头实测证据 | 不替代编辑器 PIE 实机手感与动画表现（含空中大受击与三段倒地/起身实机验收） |

来源：[9月17日日志](../../DevelopmentLogs/2026-09-17.md)、[Montage审计](../../DevelopmentLogs/2026-10-23-animation-notify-montage-editor-audit.md)、[普通小怪日志](../../DevelopmentLogs/2026-11-12-normal-enemy-melee.md)、[属性迁移复盘](../../DevelopmentLogs/2026-11-13.md)、[4 层 FSM 架构与移植设计](../../Designs/Combat/2026-11-27-elden-ring-fsm-overhaul-design.md)、[12 月 8 日退役旧 StateMachine 至 GAS 日志](../../DevelopmentLogs/2026-12-08-retire-statemachine-to-gas.md)。

## 后续仍需独立确认

- 编辑器 PIE 实机操作下的连段手感、R1/R2/L2/L1 分键节奏、下蹲/交互互斥与武器收拔刀挂点视觉表现。
- 药水帧前/帧后中断、单次提交与数量变化。
- 架势跨阈值、恢复资格、倒地抢占和输入锁恢复。
- 处决双方动画兼容性、Boss 配置和完整三阶段遭遇。
- `ABP_Final_Samurai` 后续如推进 Phase 3 多 Slot 重构时的 KawaiiPhysics/IK 回归与性能数据。

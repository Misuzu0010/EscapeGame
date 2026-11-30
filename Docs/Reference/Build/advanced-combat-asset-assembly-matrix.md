# Advanced Combat Boss Demo 资产装配矩阵

本文只描述 C07～D04 需要的资产接口和检查点，不修改 `.uasset`。路径来自当前仓库文件名扫描；“待确认”表示需要在 Unreal Editor 中打开资产核对 Skeleton、Slot、Notify 和引用，不表示资产已经可用。

## 2026-11-10 玩家接线更新

下方保留早期 Demo 清册，玩家实际装配优先以动画通知原子计划第 6 节及 Editor 审计的 2026-11-10 快照为准：轻/重击已用 ANS_MeleeWeaponDetection 启停武器 Socket 持续轨迹检测，前三段 Combo 用专用 Queued ANS_ComboWindow；不按旧表改回单次 AN_CombatTrace。四段轻击与重击的 DodgeCancel 已新增，玩家 Dodge 八向已配置；Parry 固定使用可替换的 Parry_R，适用于接入的新命中流程，不保留旧 BossAttack 白名单。治疗药水 HealingPotion 为 Consumable，恢复量来自 DA_Logic_HealingPotion 的 25 点配置。新批次闪避取消 C++ 已由用户 EscapeGame-2628 热重载构建通过，PIE/视觉仍未验收；Boss/AI 动画配置不在本轮范围。

## 玩家输入

| 逻辑动作 | C++ 字段/入口 | 预期 Input Action | 当前仓库线索 | 装配状态 |
| --- | --- | --- | --- | --- |
| 移动 | `MoveAction` -> `Move` | `IA_Move` | `Content/Input/Actions/IA_Move.uasset` | 待 Editor 确认映射 |
| 轻攻击/重击优先 | `AttackAction` -> `Input_LightAttack` | `IA_Attack` | `Content/Input/Actions/IA_Attack.uasset` | 待 Editor 确认 GAS 入口 |
| 闪避 | `DodgeAction` -> `Input_Dodge` | 需新增或指定 Dodge Action | 当前仅见代码字段，未指定唯一资产 | 待配置 |
| 弹反 | `ParryAction` -> `Input_Parry` | 需新增或指定 Parry Action | 当前仅见代码字段，未指定唯一资产 | 待配置 |
| 锁定 | `LockOnAction` -> `Input_ToggleLockOn` | 需新增或指定 LockOn Action | 当前仅见代码字段，未指定唯一资产 | 待配置 |
| 处决 | `ExecutionAction` -> `Input_Execution` | 需新增或指定 Execution Action | 当前仅见代码字段，未指定唯一资产 | 待配置 |

`IMC_Default` 需要确保上述 Action 只绑定一次。Quest、背包、相机和移动映射属于既有系统，装配时只确认没有抢占战斗键，不在本矩阵中重配。

## 玩家 Ability 与 Montage

| Ability | C++ 配置字段 | 资产线索 | 必须装配的 Notify/窗口 | 备注 |
| --- | --- | --- | --- | --- |
| LightCombo | `UEscapeLightComboAbility::CombatData` | `CharacterAnimData` 数据资产，具体路径待确认 | 每段 `UANS_CombatWindow`=`Window.Combat.Combo`；每个攻击判定放 `UAN_CombatTrace` | `Action.Combat.Light.1`～`4` 必须各有 Montage |
| PowerAttack | `PowerAttackMontage` | `Content/Katana_Animations/AnimationForYuno/AS_Power_Attack_Seq_Montage.uasset`、临时目录同名线索 | `Window.Combat.AttackTrace` + `UAN_CombatTrace` | 只有 Ready Tag 存在且目标门禁合法时消费 |
| Dodge | `DodgeMontage` | `Content/Katana_Animations/Animations/Sequence/06_Dodge/01_Dodge/` 下方向动作线索 | `Window.Combat.DodgeIFrame` | 资源不足或窗口外不产生无敌 |
| Parry | `ParryMontage` | `Content/Katana_Animations/AnimationForYuno/AS_Parry_L_Seq.uasset`、`AS_Parry_R_Seq.uasset` | `Window.Combat.Parry` | 默认 Stamina=20；只有 BossAttack 可弹反 |
| Execution 玩家 | `ExecutionMontage` | `Content/Katana_Animations/Animations/Sequence/02_Attack/16_Execution/01_Execution/` | 在玩家 Montage 本体放 `UAN_ExecutionHit` 单次 Notify | Notify 前不扣血；重复 Notify 不重复结算 |
| Execution 目标 | `TargetExecutionMontage` | `Content/Katana_Animations/Animations/Sequence/02_Attack/16_Execution/02_Target/` | 不放伤害 Notify | 必须与目标 SkeletalMesh Skeleton/Slot 兼容 |

LightCombo 的四段 Montage 线索在 `Content/Katana_Animations/Animations/Sequence/02_Attack/` 和 `Content/Katana_Animations_temp/AnimationForYuno/AS_Combo_Attack_05_01_Seq_Montage.uasset`～`05_04`；最终使用哪一组需在 Editor 确认，不自动覆盖 Blueprint 或 DataAsset。

## Boss Ability 与 AI

| 项目 | 代码接口 | 资产/装配要求 | 验证点 |
| --- | --- | --- | --- |
| BossAttack | `AttackMontage` | Boss 骨架兼容 Montage；放 `Window.Combat.AttackTrace` 和 `UAN_CombatTrace` | Blackboard `TargetActor` 有效，攻击窗口才发起伤害 |
| Boss ASC | `UEscapeAbilitySystemComponent` + `UEscapeAttributeSet` | Boss Actor 实现 `IAbilitySystemInterface` | Phase2/3 标签来自 Director |
| Behavior Tree | `BTService_UpdateCombatTarget`、`BTTask_ActivateCombatAbility` | Blackboard 至少有 `TargetActor`、`TargetDistance`、`bBossPhase3` | Task 只激活 Ability，不直接伤害 |
| Encounter Director | `BossClass`、`Phase3BossAbilities` | Wave、BossClass、SpawnTransform 配置有效 | 60% 只触发一次；处决期间不并发切 Phase3 |

## Socket、Skeleton 和通用检查

1. `UAN_CombatTrace::DamageSourceBone` 必须是当前 Mesh 或武器 Mesh 存在的 Socket/Bone；不存在时当前代码有角色位置回退，只能作为调试线索，不能当作最终命中配置。
2. 玩家和目标处决 Montage 的 Skeleton、Slot、AnimBP 输出必须兼容；两段动作都必须是非循环，目标不能在玩家伤害帧之前自然结束。
3. 处决默认 `AlignmentDistance=120`，需要按胶囊半径和动画接触姿态在 Editor 调整；代码会检测移动受阻，不通过关闭碰撞绕过。
4. `UANS_CombatWindow` 的 Tag 必须来自当前 `EscapeGameplayTags`，不要手写旧命名 `State.Parrying`、`Window.Parry` 或 `Window.DodgeIFrame`。
5. `UAN_ExecutionHit` 只放在玩家处决 Montage；目标动画和 Combat Trace 不负责处决伤害。

## 当前待办

- [ ] 确认 `WBP_Yuno`/玩家 Blueprint 的 `CharacterAnimData` 和五个 GAS Ability Class 配置。
- [ ] 确认 `DodgeAction`、`ParryAction`、`LockOnAction`、`ExecutionAction` 的实际 Input Action 资产。
- [ ] 确认四段 Light、Power、Dodge、Parry、双 Execution、BossAttack Montage 的 Skeleton/Slot。
- [ ] 按表逐个放置 Window、Trace 和 Execution Hit Notify，并记录时间段。
- [ ] 在 BattleScene 中确认 Boss Blackboard、Behavior Tree、Director 数据和 Spawn 点。


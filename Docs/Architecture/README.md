# 架构与代码导读

整理日期：2026-12-11。按系统查阅当前源码职责、事件流、核心不变量与验证边界（全目录已同步至 `2026-12-11` 现行代码与资产实况，含 4 层 FSM、全 GAS 化被动反应、Boss 战术大脑、11 槽装备、UI v2 与亚坛高原阶段 B 玩法闭环）。旧方案沿革统一见 [项目技术迭代过程](../History/project_technical_evolution.md)。

[返回文档导航](../README.md) · [完整文档索引](../INDEX.md) · [项目架构记忆](../AI_Memory/architecture.md)

<a id="combat"></a>

## Combat

- [combat_runtime_overview](Combat/combat_runtime_overview.md)：战斗运行时职责、4 层 FSM、多部位判定、`F` 键独占处决与当前证据。
- [combat_camera_feedback](Combat/combat_camera_feedback.md)：战斗摄像机震动反馈（`DA_CombatCameraFeedback` 调参、接入链路与装配脚本）。

<a id="camera"></a>

## Camera

- [camera_system_overview](Camera/camera_system_overview.md)：第三人称摄像机全景（第一人称退役、`UEscapeSpringArmComponent` 防穿墙、中键锁定与近身抑制）。

<a id="gas"></a>

## GAS

- [README](GAS/README.md)：EscapeGame GAS 现行代码导读总览。
- [01-角色与ASC](GAS/01-角色与ASC.md)：01 角色组件树、4 层 FSM 入口、10 项主动 + 4 项被动能力与 ASC。
- [02-属性与GameplayEffect](GAS/02-属性与GameplayEffect.md)：02 10 维属性、四道回调分工、攻防暴击公式与全部 9 个 GameplayEffect。
- [03-Ability与动画事件](GAS/03-Ability与动画事件.md)：03 主动/被动双轨 Ability、异步预加载、动画窗口与 `AttackRuntime`。
- [04-敌人Boss与AI桥接](GAS/04-敌人Boss与AI桥接.md)：04 敌人、Boss 战术大脑与薄行为树到 GAS 的桥接。
- [05-特殊状态与处决](GAS/05-特殊状态与处决.md)：05 独立重击与 `L2` 架势、弹反、全 GAS 化被动反应与 `F` 键独占处决。
- [06-调试测试与常见误区](GAS/06-调试测试与常见误区.md)：06 `109/109` 自动化测试、三大调试工具（含 `F6` 调优台）、排查链与实战避坑。

<a id="ai"></a>

## AI

- [boss_and_enemy_ai_overview](AI/boss_and_enemy_ai_overview.md)：Boss AI 与敌人体系架构（战术大脑、薄行为树、多部位与 RootMotion 追踪、葛孚亚资产与自由刷怪）。

<a id="dialogue"></a>

## Dialogue

- [dialogue_system_overview](Dialogue/dialogue_system_overview.md)：对话与任务系统：多句线性播放、6/7 条件与 11/11 效果、世界事件桥接与倒序回溯。

<a id="inventory"></a>

## Inventory

- [inventory_equipment_interaction_overview](Inventory/inventory_equipment_interaction_overview.md)：背包异步预留事务、11 槽装备 GAS 聚合、统一世界交互、事务宝箱、防软锁 Boss 门与敌人掉落。

<a id="ui"></a>

## UI

- [ui_v2_and_tuner_overview](UI/ui_v2_and_tuner_overview.md)：《星月断章》UI v2（5 套 14 份 WBP）、编辑器 Builder 管线与 `F6` 实时参数调优台架构。

<a id="world"></a>

## World

- [altus_plateau_level_and_gameplay_loop](World/altus_plateau_level_and_gameplay_loop.md)：亚坛高原正式关卡（`L_AltusPlateau`）空间拓扑、PCG/VSM 性能闭环与阶段 B 完整玩法闭环。

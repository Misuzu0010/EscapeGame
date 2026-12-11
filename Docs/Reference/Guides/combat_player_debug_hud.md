# 玩家战斗调试 HUD

最后核对：2026-12-11（已同步 2026-12-08 旧 `UStateMachineComponent` 退役至 GAS 被动反应及 `F6` 实时调优台分工）。

> **与 `F6` 实时参数调优台的分工**：本页介绍的 `UCombatPlayerDebugWidget`（`ToggleCombatDebugHUD`）是**只读战斗遥测面板**，不修改任何战斗数值或状态；若需在 PIE 运行时**实时编辑**玩家/敌人/Boss 的 10 维 GAS 属性、摄像机参数或一键触发破架势/转阶段测试，请按 **`F6`**（或控制台 `TogglePropertyTuner`）打开原生 Slate 调优台，详见 [UI v2 与实时调优台架构](../../Architecture/UI/ui_v2_and_tuner_overview.md)。

## 使用

完成项目 C++ 编译后，使用继承 `AEscapeGamePlayerController` 的玩家控制器进入游戏。开发版本默认在左侧显示原生调试面板（`EscapeUIZOrder::DebugHUD = 100`），无需新建或配置 WBP。

- 在控制台执行 `ToggleCombatDebugHUD` 显示或隐藏面板。
- 在玩家控制器蓝图默认值的 `UI | Debug` 中，关闭“自动显示战斗调试 HUD”可以取消自动显示。
- 隐藏面板仍保留受击订阅；重新显示时可以查看期间发生的最近三次受击。
- Shipping 版本不创建面板，开关函数也不执行调试逻辑。

## 显示内容

数值每 0.1 秒（10Hz 定时器，不启用逐帧 Widget Tick）读取一次当前控制的 Pawn，包括：
- 10 维 GAS 属性：生命、耐力、架势及各自上限，以及攻击力、防御力、暴击率和暴击伤害；
- 动作仲裁器主状态（`UCombatActionArbiterComponent`）与交战/脱战模式；
- 角色绑定的受击与控制反应数据资产（`UCombatReactionProfileDataAsset` / `DA_Reaction_*`）配置摘要：架势反应开关、破势阈值、整合三段倒地蒙太奇状态及受击/倒地动画配置情况；
- 动画实例、当前活动蒙太奇及播放位置、当前 GAS GameplayTag。

最近三条记录通过直接订阅当前角色 **`UEscapeAbilitySystemComponent::OnDamageReactionSelected`** 事件保存（旧 `UStateMachineComponent` 已于 2026-12-08 退役删除），包含来源、反应类型、受击分档、方向、请求与实际生命/架势伤害、是否请求启动反应，以及所选蒙太奇在事件回调时是否正在播放。记录中的播放状态是当时的快照；实时状态看上方“当前蒙太奇”。

受击选择、破势启动请求、倒地启动请求的计数只覆盖面板订阅期间。切换控制的 Pawn 时清空历史并重新订阅；销毁面板时停止计时器并解除委托。此面板采用只读观察方式，不回写战斗属性或状态。

## 排查受击与破势

| 观察结果 | 可以继续检查的方向 |
| --- | --- |
| 生命或架势下降，但受击选择计数没有增加 | 结算入口（`FEscapeAttackHitResolver` / `RequestDamageReaction`）是否调用了 `ASC::DispatchDamageReaction` |
| 收到普通受击选择，所选蒙太奇为空 | 角色绑定的 `ReactionProfile`（`DA_Reaction_*`）对应分档与方向的蒙太奇配置 |
| 所选蒙太奇存在，但回调时未播放 | 动画实例、骨架兼容性、播放失败日志和更高优先级被动反应打断 |
| 蒙太奇播放中，角色仍看不到受击动作 | AnimGraph 中的 Slot（如 `DefaultSlot`/`AdditiveSlot`）、混合权重和最终姿势输出 |
| 架势伤害请求或实际值为零 | 攻击动作配置（`PostureDamage`）以及伤害结算入口 |
| 架势下降，但架势反应为关闭 | 当前角色 `ReactionProfile` 的“启用架势受击反应”（`bPostureReactionEnabled`）配置 |
| 破势或倒地启动请求增加，但动画异常/循环 | `HitBreakMontage` / `KnockDownMontage` 配置及三段 `CompositeSections` 是否严格升序（`Start < Loop < End`） |

当前源码中的破势与倒地由 GAS 被动反应能力（`UEscapeHitReactAbility` / `UEscapeKnockDownAbility`）与 `UCombatPostureRecoveryComponent` 滞回协同执行：启用架势反应后，一次实际架势伤害满足 `PreviousPosture >= HitBreakThreshold && CurrentPosture < HitBreakThreshold` 且尚未触发过本轮破势时进入 `HitBreak`（授予 `State.Debuff.HitBreak`）；从正值扣至零则优先进入 `KnockDown`（授予 `State.Debuff.Knockdown`，起身自动回满架势解除 `Executable`）。上述条件受死亡、已有更高优先级控制状态及重臂阈值规则影响，面板直接展示原系统结果，不重新实现规则。

若“属性”或“ASC/反应配置”显示未找到，表示当前 Pawn 缺少对应接口、属性集或 `ReactionProfile`，不将缺失数据伪装为零值。源码入口：[CombatPlayerDebugWidget.h](../../../Source/EscapeGame/Combat/Debug/CombatPlayerDebugWidget.h)、[CombatPlayerDebugWidget.cpp](../../../Source/EscapeGame/Combat/Debug/CombatPlayerDebugWidget.cpp)。

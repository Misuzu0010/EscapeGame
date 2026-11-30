# 战斗系统完善清单（历史入口）

原清单日期：2026-05-25。整理日期：2026-11-13。

本页保留早期战斗路线的出处，不再作为当前实施步骤。旧清单的勾选状态只表示当时记录；旧未勾选项不等于今天仍待完成，也不能据后续演进将旧计划全部改为完成。

- [项目技术迭代过程：战斗与输入](../../History/project_technical_evolution.md#combat-input)
- [GAS 迁移演变](../../History/project_technical_evolution.md#gas-migration)
- [当前战斗运行时职责与证据](../../Architecture/Combat/combat_runtime_overview.md)

## 当时已勾选的工作

- 将运行字段收拢到 `FCombatRuntimeState`，保持轻击、连击、蓄力与重击释放流程。
- 精准管理 Action Tag 生命周期，统一 Tag 修改入口，避免 `ActiveTags.Reset()` 清空无关状态。
- 攻击开始同步 `UStateMachineComponent` 的 `Attacking`，结束恢复 `Idle/Moving`。
- 将长按阈值 `0.55f` 改为配置，将 Montage Section 名称 `"Attack"` 改为数据配置或常量。
- 建立 `CanStartCombatAction(ActionTag)` 统一判断入口。

## 当时尚未勾选的路线

原目标包括输入优先级与缓存、空中攻击和闪避、正式攻击 Notify、`DamageContext` 与命中确认、受击和死亡、训练假人与敌人、打击反馈、数据资产校验及调试设施。目标细节和后续职责变化统一见[历史记录](../../History/project_technical_evolution.md#combat-input)。

早期验收关注轻击起手、缓存连段、蓄力释放、Montage 结束可重新起手，以及当前动作 Tag 与攻击会话 Tag 的成对管理：切段移除旧动作 Tag，连击期间保留 `Action.State.Attacking`，动作彻底结束后清理。

原清单给出了上述验收目标，没有附编译结果、PIE 日志或逐项运行证据；本轮仅整理文档，没有执行编译或运行验收。当前完成范围与证据缺口以[当前架构入口](../../Architecture/Combat/combat_runtime_overview.md)为准。

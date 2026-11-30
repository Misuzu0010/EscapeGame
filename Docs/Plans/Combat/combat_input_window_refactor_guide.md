# 战斗输入缓冲与动画窗口：历史方案入口

整理日期：2026-11-13。原方案未注明形成日期，面向旧 `UEscapeCombatComponent`，不再作为当前 GAS 战斗的实施步骤。

方案的动机、旧接口和演变统一见 [项目技术迭代过程：战斗输入](../../History/project_technical_evolution.md#combat-input)。
当前职责和验证边界见 [战斗运行时总览](../../Architecture/Combat/combat_runtime_overview.md)。

## 当时解决的问题

轻击连段、长按重击和轻击转重击共用 Attack 输入，原先依赖 `bHasSavedComboInput`、`bComboWindowActive` 和专用窗口函数。
继续增加取消动作会扩大字段与 `Begin/Tick/End` 函数数量，并让 `CanStartCombatAction` 混合通用门禁、连段链路和重击例外。

旧方案提出 `BufferedInput + ActiveWindows + TryConsumeBufferedInput()`：输入记录意图，动画报告允许时机，组件集中决定消费。
`Combo` 用于下一段轻击，`HeavyCancel` 用于轻击中转入 `Heavy.Charge`；达到长按阈值后松手不再补发轻击。
旧攻击中门禁仅允许 `NextComboTag`，方案另加 `HeavyCancel` 窗口内请求 `Action.Combat.Heavy.Charge` 的例外。

## 仍可参考的思想及边界

| 历史思想 | 今天阅读时的边界 |
| --- | --- |
| 输入意图与动画时机分离 | 保留职责分离，不照搬旧组件中的状态所有权 |
| 输入发生和窗口打开时尝试消费，减少逐帧检查 | 当前消费时点以 Ability 的实际实现为准 |
| 旧接口先转调、再逐步清理 | 现存兼容代码不代表新功能仍应接入旧组件 |

当前轻击由 [LightCombo Ability](../../../Source/EscapeGame/Combat/GAS/Abilities/EscapeLightComboAbility.cpp) 管理：只在 Combo 窗口内缓存，前三段在窗口自然结束时推进；强制结束只清理。
这与旧方案“窗口前可缓存、窗口打开即消费”的契约不同。第四段循环和重击资格也应直接查当前源码。

原文的 Montage 摆放比例、兼容迁移顺序和测试清单均属历史建议，不能据此判定当前资产已配置或运行验收通过。
原文没有编译或 PIE 实测记录；本轮仅维护文档，未执行编译和运行验证。

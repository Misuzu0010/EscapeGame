# 统一角色属性组件迁移设计（历史入口）

原方案日期：2026-07-26。整理日期：2026-11-13。

本方案曾计划以 `UAttributeComponent` 统一生命、体力和基础战斗属性；2026-11-13 的属性迁移已改用 `UEscapeAttributeSet`。旧组件、Sprint 体力镜像及兼容转播不再作为当前实现入口。

- [项目技术迭代过程：属性数据源演进](../../History/project_technical_evolution.md#attributes)
- [当前属性默认值配置与迁移记录](../../Reference/Guides/character_attribute_defaults.md)
- [对应旧实施计划](../../Plans/Character/2026-07-26-unified-character-attributes.md)

## 这次旧方案解决了什么问题

原先生命属于 AttributeComponent，体力属于 SprintComponent。七月方案希望将数值归属统一，并让冲刺组件集中处理输入、速度、消耗与恢复规则，避免 HUD、道具和战斗读取不同体力真值。

当时为缩小迁移范围，设计了 Sprint 查询接口与 `OnStaminaChanged` 的临时转发层；最大体力蓝图配置需要人工记录和迁移。这些是旧阶段的过渡措施，详细沿革统一收录在迭代过程文档中。

## 仍值得保留的设计经验

- 一项运行时属性只有一个权威数据源，兼容层不保存第二份当前值或最大值。
- 属性存储、冲刺行为、UI 展示和伤害结算各自维护职责边界。
- 数据归属迁移、伤害公式和属性面板分步处理，避免一次变更多个核心规则。
- 修改属性最大值、初始化蓝图默认值时，显式处理当前值范围与原配置迁移。
- 数值变化通过事件通知消费者，委托绑定与解绑成对维护。

这些经验不表示旧 `ApplyHealthChange`、Sprint 转播或旧数值约束接口仍然存在。当前属性字段与行为以 AttributeSet、ASC 及对应源码为准。

## 证据与验证边界

本次对照了 [AttributeSet 声明](../../../Source/EscapeGame/Combat/GAS/EscapeAttributeSet.h)、[玩家属性集引用](../../../Source/EscapeGame/Character/EscapeGameCharacter.h) 和当前配置指南。它们能确认源码中的属性归属；本次文档维护没有调用编译、编辑器或 PIE，不能据此认定所有运行行为已验收。

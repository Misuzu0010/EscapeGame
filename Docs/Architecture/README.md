# 架构与代码导读

按系统阅读职责和事件流。战斗运行时、Dialogue 总览与架构记忆已在 2026-11-13 按源码整理；GAS 分篇仍是九月阶段导读，具体证据范围见各篇。旧方案沿革统一见[项目技术迭代过程](../History/project_technical_evolution.md)。

[返回文档导航](../README.md)

## Combat

- [战斗运行时职责与证据](Combat/combat_runtime_overview.md)：Ability、攻击身份、检测与结算的当前分工。

<a id="dialogue"></a>

## Dialogue

- [dialogue_system_overview](Dialogue/dialogue_system_overview.md)：Dialogue 文件夹架构梳理

<a id="gas"></a>

## GAS

- [01-角色与ASC](GAS/01-角色与ASC.md)：01 角色、ActorInfo 与 ASC
- [02-属性与GameplayEffect](GAS/02-属性与GameplayEffect.md)：02 属性、GameplayEffect 与 Execution
- [03-Ability与动画事件](GAS/03-Ability与动画事件.md)：03 GameplayAbility、Montage 与动画事件
- [04-敌人Boss与AI桥接](GAS/04-敌人Boss与AI桥接.md)：04 敌人、Boss 与 Behavior Tree 到 GAS
- [05-特殊状态与处决](GAS/05-特殊状态与处决.md)：05 PowerAttack、Parry 与 Execution
- [06-调试测试与常见误区](GAS/06-调试测试与常见误区.md)：06 调试、测试与常见误区

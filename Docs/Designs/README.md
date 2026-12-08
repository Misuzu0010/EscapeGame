# 设计文档

按系统归类的设计与约束，包含原 `superpowers/specs` 和误放在计划目录的设计。设计目标不等于已实现行为；状态以原文及相关日志为准。

七月属性设计、七月 Journal 设计与八月 Journal 静态装配已收为历史入口；取舍及后续替代见[项目技术迭代过程](../History/project_technical_evolution.md)。其余设计仍保留各自适用日期，不自动成为当前接口规范。

[返回文档导航](../README.md)

<a id="character"></a>

## Character

- [2026-07-26-unified-character-attributes-design](Character/2026-07-26-unified-character-attributes-design.md)：统一角色属性组件迁移设计

<a id="combat"></a>

## Combat

- [2026-08-31-advanced-combat-boss-demo-design](Combat/2026-08-31-advanced-combat-boss-demo-design.md)：Advanced Combat System / Boss 战斗 Demo 设计
- [2026-10-22-animation-notify-and-reaction-state-design](Combat/2026-10-22-animation-notify-and-reaction-state-design.md)：动画通知与受击状态设计
- [2026-10-23-attack-detection-decoupling-design](Combat/2026-10-23-attack-detection-decoupling-design.md)：攻击检测与命中结算解耦设计
- [2026-11-27-elden-ring-fsm-overhaul-design](Combat/2026-11-27-elden-ring-fsm-overhaul-design.md)：参照《艾尔登法环》重构角色/战斗状态机架构分析与移植设计

<a id="dialogue"></a>

## Dialogue

- [2026-07-13-quest-hud-design](Dialogue/2026-07-13-quest-hud-design.md)：Quest HUD 原型设计文档
- [2026-07-26-quest-journal-design](Dialogue/2026-07-26-quest-journal-design.md)：Quest Journal 设计文档
- [2026-07-28-dialogue-ui-design](Dialogue/2026-07-28-dialogue-ui-design.md)：Dialogue UI 设计方案
- [2026-07-30-quest-tracker-reference-reassembly-design](Dialogue/2026-07-30-quest-tracker-reference-reassembly-design.md)：Quest Tracker Reference 严格重装配设计
- [2026-08-02-quest-journal-static-assembly-design](Dialogue/2026-08-02-quest-journal-static-assembly-design.md)：Quest Journal 静态 UMG 装配设计
- [2026-08-03-quest-journal-dynamic-ready-assembly-design](Dialogue/2026-08-03-quest-journal-dynamic-ready-assembly-design.md)：Quest Journal 动态容器装配设计
- [2026-08-29-quest-journal-runtime-design](Dialogue/2026-08-29-quest-journal-runtime-design.md)：Quest Journal 运行时设计

<a id="rendering"></a>

## Rendering

- [2026-07-11-disable-hardware-ray-tracing-design](Rendering/2026-07-11-disable-hardware-ray-tracing-design.md)：Disable Hardware Ray Tracing for GPU Crash Isolation

<a id="tools"></a>

## Tools

- [2026-06-03-weapon-importer-design](Tools/2026-06-03-weapon-importer-design.md)：一键武器导入工具设计
- [2026-07-23-resource-importer-design](Tools/2026-07-23-resource-importer-design.md)：资源导入器设计
- [2026-07-23-resource-importer-euw-builder-design](Tools/2026-07-23-resource-importer-euw-builder-design.md)：资源导入器 EUW 构建器设计
- [2026-07-26-resource-importer-plugin-migration-design](Tools/2026-07-26-resource-importer-plugin-migration-design.md)：ResourceImporter Editor Plugin 迁移设计
- [2026-07-26-resource-importer-recursive-folder-import-design](Tools/2026-07-26-resource-importer-recursive-folder-import-design.md)：资源导入器：递归文件夹导入与稳定布局设计

<a id="ui"></a>

## UI

- [2026-07-28-character-attributes-menu-design](UI/2026-07-28-character-attributes-menu-design.md)：角色属性面板（Character Attributes Menu）UI 设计
- [2026-07-28-inventory-umg-builder-design](UI/2026-07-28-inventory-umg-builder-design.md)：全屏背包 UMG Builder 设计
- [2026-08-03-wbp-native-parent-placeholders-design](UI/2026-08-03-wbp-native-parent-placeholders-design.md)：WBP 原生父类占位设计
- [2026-11-30-astral-elden-ui-style-guide](UI/2026-11-30-astral-elden-ui-style-guide.md)：EscapeGame UI v2 美术与素材规范：《星月断章》

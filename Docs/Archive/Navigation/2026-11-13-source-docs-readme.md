# EscapeGame 文档导航

本文档是 `Docs/` 的入口。先按“我现在需要什么信息”选目录，而不是按文件名猜用途。

## 推荐阅读顺序

1. 新对话或恢复项目上下文：`AI_Memory/architecture.md`、`AI_Memory/collaboration_rules.md`。
2. 理解 Dialogue / Quest 当前结构：`Architecture/Dialogue/dialogue_system_overview.md`。
3. 推进当前任务切片：先读 `Reference/Api/dialogue_quest_api_quick_reference.md` 与
   `Reference/Api/ue_automation_test_quick_reference.md`，再查看对应 `Plans/` 文档和源码。
4. 查 UE 概念或已有经验：从 `Reference/` 选择 API、模式、指南或调试资料。

## 目录职责

| 目录 | 放什么 | 不放什么 |
|---|---|---|
| `AI_Memory/` | 项目架构记忆、协作规则、历史 Review 问题 | 临时计划、API 速查 |
| `Architecture/` | 当前系统的事实、边界与数据流 | 一次性实施步骤 |
| `Plans/Combat/`、`Plans/Dialogue/` | 尚可执行的实施或验证计划 | 已完成计划、经验总结 |
| `Plans/Archive/` | 已完成、过时或仅保留历史价值的计划 | 当前开发入口 |
| `Reference/Api/` | 可查的 UE / 项目 API、测试速查 | 完整功能方案 |
| `Reference/Patterns/` | 可复用设计模式与运行时模式 | 单次操作教程 |
| `Reference/Guides/` | 工具、编辑器和资产配置步骤 | API 索引 |
| `Reference/Debugging/` | 调试过程、错误定位与修复记录 | 当前架构事实 |
| `DevelopmentLogs/` | 按日期记录的开发过程与验证结果 | 重写后的知识总结 |
| `superpowers/` | 工具生成的历史 specs / plans | 手动归类的项目资料 |

## 当前目录树

```text
Docs/
  AI_Memory/
  Architecture/
    Dialogue/
  DevelopmentLogs/
  Plans/
    Archive/
      Dialogue/
    Combat/
    Dialogue/
  Reference/
    Api/
    Debugging/
    Guides/
    Patterns/
  superpowers/
```

## 命名规范

- 非日期型文档统一使用英文 `lower_snake_case.md`。
- 日期型开发日志保持 `YYYY-MM-DD.md`。
- 文件名表达主题，不表达“新版”“最终版”“临时版”等状态；状态由所在目录决定。
- 当前可执行计划放 `Plans/<System>/`；完成后移动到 `Plans/Archive/<System>/`。
- 新增资料前先判断它是架构事实、计划、API、模式、指南、调试记录还是开发日志。

## 旧路径迁移表

历史开发日志和 `superpowers` 计划保留了旧路径文字，查找旧链接时按下表定位。

| 旧位置 | 新位置 |
|---|---|
| `Docs/Plan/combat_*.md` | `Docs/Plans/Combat/` |
| `Docs/Plans/Dialogue/dialogue_prototype_verification_plan.md` | `Docs/Plans/Dialogue/dialogue_prototype_verification_plan.md` |
| `Docs/Archive/Plans/Dialogue/dialogue_select_option_execution_plan.md` | `Docs/Archive/Plans/Dialogue/dialogue_select_option_execution_plan.md` |
| `Docs/Archive/Plans/Dialogue/mission_and_dialogue.md` | `Docs/Archive/Plans/Dialogue/mission_and_dialogue.md` |
| `Docs/Archive/Architecture/Dialogue/2026-06-24-dialogue-folder-architecture-overview.md` | `Docs/Architecture/Dialogue/dialogue_system_overview.md` |
| `Docs/Useful_Exp/*quick_reference.md` | `Docs/Reference/Api/` |
| `Docs/Useful_Exp/*patterns.md` | `Docs/Reference/Patterns/` |
| `Docs/Reference/Guides/weapon_importer_euw_setup.md` | `Docs/Reference/Guides/weapon_importer_euw_setup.md` |
| `Docs/Reference/Debugging/combat_refactor_notes.md` | `Docs/Reference/Debugging/combat_refactor_notes.md` |
| `Docs/Reference/Debugging/hud_sprint_combat_debug_lessons.md` | `Docs/Reference/Debugging/hud_sprint_combat_debug_lessons.md` |

`AI_Memory/`、`DevelopmentLogs/` 和 `superpowers/` 保留原路径，不参与目录迁移。

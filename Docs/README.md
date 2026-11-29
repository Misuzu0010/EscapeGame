# EscapeGame 文档导航

项目文档统一放在**项目根目录 `Docs/`**。整理日期：2026-11-13。

先按下面的主题找入口；查具体文件用[完整文档索引](INDEX.md)，查旧位置用[迁移记录](MIGRATION.md)。

## 按主题查找

| 想看什么 | 建议入口 |
| --- | --- |
| 战斗 / GAS 的对象、属性和事件流 | [当前战斗运行时](Architecture/Combat/combat_runtime_overview.md)、[阶段性 GAS 导读](Architecture/GAS/README.md) |
| 对话 / 任务系统的职责划分 | [Dialogue 架构](Architecture/Dialogue/dialogue_system_overview.md)、[任务 API](Reference/Api/dialogue_quest_api_quick_reference.md) |
| 战斗方案和后续工作 | [设计索引](Designs/README.md#combat)、[计划索引](Plans/README.md#combat) |
| 任务日志、任务栏、背包和属性面板 | [UI 设计](Designs/README.md#ui)、[对话任务设计](Designs/README.md#dialogue)、[操作指南](Reference/README.md) |
| 角色属性、调试 HUD、动画工具 | [参考资料](Reference/README.md) |
| 资源导入器、武器导入器 | [工具设计](Designs/README.md#tools)、[工具计划](Plans/README.md#tools)、[使用指南](Reference/README.md#guides) |
| 最近改动、问题修复和实际验证范围 | [开发日志](DevelopmentLogs/README.md) |
| 自己的设计草稿、逐段代码理解 | [学习笔记](Notes/README.md) |
| 恢复项目上下文和协作约定 | [项目记忆](AI_Memory/README.md) |
| 旧方案为什么改变、各阶段解决了什么问题 | [项目技术迭代过程](History/project_technical_evolution.md) |

## 目录职责

| 目录 | 内容 |
| --- | --- |
| [Architecture](Architecture/README.md) | 系统职责、数据流和代码导读；注意原文的更新时间 |
| [Designs](Designs/README.md) | 功能设计与约束，按系统分类 |
| [Plans](Plans/README.md) | 实施步骤、续接事项与验收清单，按系统分类 |
| [Reference](Reference/README.md) | API、模式、操作指南、构建与调试资料 |
| [DevelopmentLogs](DevelopmentLogs/README.md) | 按日期保留的开发过程、审计及修复记录 |
| [Notes](Notes/README.md) | 学习理解、设计草稿和待推敲的想法 |
| [AI_Memory](AI_Memory/README.md) | 项目记忆、协作约定、Review 问题记录 |
| [History](History/README.md) | 统一的技术迭代过程：问题、取舍、修正与历史证据 |
| [Archive](Archive/README.md) | 原已归档计划、旧架构快照与旧导航 |

## 阅读边界与维护约定

- 2026-11-13 第二轮整理已收敛架构记忆与重点旧文档，直接相关的源码核对不等于重新验证整个项目。旧设计、阶段性导读和开发日志仍按各自记录时间理解。
- `Plans` 中的文档不等于当前都待执行，也不代表已经完成。保留原文状态和验证边界；确认被替代或完成后，再移到 `Archive/Plans/<系统>/`。
- 新文档先分用途，再选系统。设计写在 `Designs/<系统>/`，步骤写在 `Plans/<系统>/`，个人推演写在 `Notes/`；不再新建 `Plan/`、`thinking/` 或 `superpowers/`。
- 日期型文件保留 `YYYY-MM-DD-主题.md`，一天的综合日志用 `YYYY-MM-DD.md`。普通新文档用有含义的 `lower_snake_case.md`；已有日期文件和代码类型名不强制改名。
- 从根目录写项目路径时使用 `Docs/...`；Markdown 链接使用相对路径。新增或迁移文档时同步更新本目录索引。
- 当前会话与适用的 `AGENTS.md` 约束优先于历史协作记忆；本次文档整理不触发 UE 编译或运行验收。
- 历史入口只解释旧方案并指向 `History/project_technical_evolution.md`，不作为可执行任务。仍有效的计划保留契约和证据缺口；当前战斗状态统一维护在架构入口，不再向多份计划复制同一批快照。
- 文档描述矛盾时，以最新文档的明确结论为准；先后按实际更新及追加记录判断，不只看文件名日期。旧说法注明被替代，最新记录的“待验证”仍保留为待验证，不能擅自写成通过。

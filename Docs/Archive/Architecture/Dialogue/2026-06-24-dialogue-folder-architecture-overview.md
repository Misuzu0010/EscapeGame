# Dialogue 文件夹架构梳理（2026-06-24 历史入口）

原文最后更新：2026-06-24。历史入口整理：2026-11-13。

本文记录六月的“会话骨架阶段”，不再作为当前功能状态或实施步骤。原有架构说明、阶段差距和学习切片已整合至[项目技术迭代过程 · 对话与任务](../../../History/project_technical_evolution.md#dialogue)。

当前职责、接口支持范围和未完成边界请阅读[对话与任务系统：当前职责与状态快照](../../../Architecture/Dialogue/dialogue_system_overview.md)（最后核对：2026-11-13）。发生描述矛盾时，以较新的实际更新内容为准。

## 六月快照的历史意义

- 当时已从目标计划推进到“类型定义、DataAsset、参与者组件、NPC 交互入口、Subsystem 会话管理、SaveGame 容器”的骨架。
- 最小链路是 `StartConversation → GetCurrentNode / GetAvailableOptions → EndConversation`；当时选项直接返回，`SelectOption`、`EvaluateCondition`、`ApplyEffect` 仍是日志占位。
- 文档用“静态配置、活动会话、运行时进度、存档快照”区分数据职责；NPC 转发交互，组件提供身份与触发配置，Subsystem 管理运行时规则，UI 负责显示。
- 原计划曾把 Subsystem、任务定义和存档容器记为未创建；六月梳理已明确这些类型存在，因此更早计划中的状态不能沿用到六月。
- 六月建议首先补齐 `SelectOption` 的最小跳转，记录 `LastSelectedOptionID`、`VisitedOptionIDs`，处理 `NextNodeID` 与关闭标记，再逐步加入条件、效果、UI、任务进度、存档和 Boss。

## 已被替代的状态与证据边界

六月“选项、条件、效果尚未落地、UI 未接入”的说法仅是当时快照，已由较新的[当前架构](../../../Architecture/Dialogue/dialogue_system_overview.md)替代；不得再按六月顺序重复实施。

存档读写、完整条件与效果、中断策略自动执行、Boss / Encounter 等边界，应以当前架构逐项核对，不能凭六月的预留字段认定完成。

原文只有代码梳理和最小验证思路，没有编译日志、PIE 实测或独立报告路径；本轮也未执行编译或运行验证。

原始目标路线保留在[对话与任务计划](../../Plans/Dialogue/mission_and_dialogue.md)，其历史状态同样不能替代当前实现说明。

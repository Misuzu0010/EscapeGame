# Quest Journal 静态装配计划（历史入口）

本文记录 2026-08-02 的首版 Editor 装配方案，不再作为当前实施步骤。
技术演变统一见[任务日志迭代历史](../../History/project_technical_evolution.md#quest-journal)。

## 当时的目标与边界

- 通过 `Content/Python/create_quest_journal_widget.py` 薄入口调用 `UQuestJournalWidgetBuilderLibrary`，装配 `/Game/UI/Quest/QuestJournal/WBP_QuestJournal`。
- 首版使用 `1920×1080` 母版、左侧六行静态预览、右侧 `NamedSlot -> ScaleBox -> WBP_QuestTracker`；不接入任务子系统、选择、追踪、输入或菜单行为。
- 当时要求 Journal 的精确父类为 `UUserWidget`；已有资产父类不兼容时报告错误，不静默修改父类。
- 当时 Tracker 路径是 `/Game/UI/Quest/WBP_QuestTracker.WBP_QuestTracker`，其生成类必须继承 `UQuestTrackerWidget`；只替换和保存 Journal，不重建或保存 Tracker。
- Builder 提供 `BuildQuestJournalWidget()` 与可指定目录的 `BuildQuestJournalWidgetAtPath()`；Python 缺少反射入口时提示编译 Editor 并重启。

## 后续替代与查阅入口

- [2026-08-03 动态容器装配计划](2026-08-03-quest-journal-dynamic-ready-assembly.md)替代静态六行及旧尺寸，改用 `2048×1152`、动态空列表和独立 Row 模板；旧 NamedSlot/ScaleBox 预览结构也被移除。
- [Quest Journal 运行时计划](2026-08-29-quest-journal-runtime-plan.md)负责运行时接线；本计划不能证明该部分已经完成。
- 工具实现入口仍为 `Source/EscapeGameEditor/Public/QuestJournalWidgetBuilderLibrary.h`、对应 Private 实现及上述 Python 文件；历史中的旧路径、父类与保存范围应结合后续记录和当前源码判断。

## 原文证据边界

原文将 Task 1–3（宿主契约检查、Builder、Python 桥接）标为完成，并列出 Python 语法检查和差异检查；没有附命令输出或独立报告路径。Task 4 的 UE 编译、重启、执行脚本和 Designer 验收均未勾选，因此不能据此宣称生成资产或 UE 运行结果已验收。本轮仅整合文档，未执行这些步骤。

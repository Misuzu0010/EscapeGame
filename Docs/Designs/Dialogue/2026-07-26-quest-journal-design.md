# Quest Journal：2026-07-26 历史设计入口

日期：2026-07-26；归档整理：2026-11-13。
性质：早期方案，原文当时记录为“设计已确认，尚未实现”；不再作为当前实施步骤。

原方案希望用 J 键打开全屏任务日志，支持任务列表、详情预览和显式追踪；HUD 独立显示全局追踪任务。其动机、接口设想及后续调整已归入[项目技术迭代过程](../../History/project_technical_evolution.md#quest-journal)。

当时有三项值得保留的设计判断：

- Subsystem 拥有任务与全局追踪状态，Journal 只保存本地 `SelectedQuestID`；单击任务行只切换详情，追踪按钮才请求修改全局追踪。
- 当时拟由核心层的 `FQuestListQuery` 筛选 `Active` / `ReadyToTurnIn`，按“追踪优先 → 接取时间降序 → QuestID 升序”排序，并补写首次接取时间。这是早期设想，不能视为当前排序契约。
- `SetTrackedQuest` 与 `OnTrackedQuestChanged` 分离追踪变化和任务进度变化；原文还设想由 `StartQuest` 复用追踪接口，具体实现应查当前入口。

2026-08-29 的后续方案改为 Journal 处理快照筛选、排序、缓存与 Dirty 刷新，右栏复用 Tracker 的预览模式。后续源码状态已由现行总览统一说明，本文不保留过期的待实现清单。

阅读入口：

- [当前对话与任务职责、接口及证据边界](../../Architecture/Dialogue/dialogue_system_overview.md)
- [当前 API 快速参考](../../Reference/Api/dialogue_quest_api_quick_reference.md)
- [2026-08-29 运行时设计出处](2026-08-29-quest-journal-runtime-design.md)
- [任务 UI 重装记录](../../DevelopmentLogs/2026-11-12-quest-ui-reassembly.md)

原文仅列出了未来的编译、Automation、Editor 与 PIE 验证计划，没有提供执行结果；这些条目不构成当前验证要求，也不能证明当时闭环已经运行。本次仅整理文档，没有编译或运行 UE。

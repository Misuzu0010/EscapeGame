# 任务日志初版计划（历史入口，2026-07-26）

本文保留初版方案的职责与接口线索，不再作为当前实施步骤；旧 Task 1–7 的复选框和验收预期不代表今天的待办或完成状态。
完整演进见[项目技术迭代：任务日志](../../History/project_technical_evolution.md#quest-journal)，当前行为以[对话任务系统概览](../../Architecture/Dialogue/dialogue_system_overview.md)和源码为准。

## 当时的目标与职责

- J 键打开任务日志；左侧列出 `Active` / `ReadyToTurnIn`，选择任务后显示详情，追踪按钮切换右上角 HUD。
- Subsystem 管理任务与全局追踪；Journal 的 `SelectedQuestID` 只是本地预览，点击行不等于追踪。
- 初版还计划让 Subsystem 统一承担筛选、稳定排序；UI 只读 `FQuestDisplayData`，不能直接读写任务 Map。
- Controller 负责 Journal 实例、输入模式及与背包互斥；任务行和目标行动态生成。

## 初版独特契约与后续差异

| 2026-07-26 的拟议契约 | 历史含义与当前边界 |
| --- | --- |
| `FQuestListQuery.IncludedStates` | 空数组表示不按状态筛选；初版 Journal 固定查询 Active / ReadyToTurnIn。 |
| `TrackedFirstThenStartedTime` | 追踪优先、开始时间降序、QuestID 升序；并预留开始时间新/旧优先及标题升序模式。 |
| `StartedTimeSeconds` | 计划首次接取时写 World 时间，无 World 写 0，重复接取不覆盖。不是当前实现承诺。 |
| `GetQuestDisplayDataListByQuery`、`bIsTracked` | 初版拟议查询与快照标记；不能据此认定现有 API 已实现。 |
| `SetTrackedQuest`、`OnTrackedQuestChanged` | 校验有效 ID、已有运行态、Active/ReadyToTurnIn 和完整显示定义；重复设置成功但不重复广播。 |
| 本地选择回退 | 保留仍有效的选择，否则选追踪任务，再选首项；空列表清空详情。 |

2026-11-13 核对源码：当前 Journal 从 `GetQuestDisplayDataList()` 取快照，自行筛选并按可交付优先、标题、QuestID 排序；已采用缓存与 Dirty 刷新。追踪入口已存在并由 Journal 调用。初版“Subsystem 负责筛选排序”和“按接取时间排序”不应恢复成实施要求。

## 验证与查阅

- 原计划只有预期，没有任务日志编译、Automation 或 PIE 通过的记录；本次仅核对文档和源码。
- 原测试名 `EscapeGame.QuestJournal.ListQuery.FiltersAndSorts`、`EscapeGame.QuestJournal.SetTrackedQuest.ValidatesState` 是当时拟议用例，不是通过证据，也不是本轮新增测试要求。
- 后续方案：[2026-08-29 运行时计划](2026-08-29-quest-journal-runtime-plan.md)；它同样需要结合当前源码辨别历史状态。
- 追踪规则源码：[Subsystem](../../../Source/EscapeGame/Dialogue/DialogueQuestSubsystem.cpp)；列表与选择源码：[Journal](../../../Source/EscapeGame/UI/QuestJournalWidget.cpp)。
- 初版曾要求把真实验证回填 [2026-07-26 开发日志](../../DevelopmentLogs/2026-07-26.md)；该日志里的资源导入器编译结果不能替代任务日志验证。

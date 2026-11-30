# Quest Journal 静态装配设计（历史入口）

日期：2026-08-02  
状态：旧设计，已被 2026-08-03 动态容器装配方案替代，不再作为当前实施步骤。

完整演变记录见[项目技术迭代：Quest Journal](../../History/project_technical_evolution.md#quest-journal)。

本方案曾计划在 `1920 × 1080` 参考画布中，用八张任务日志贴图装配左右双栏：左栏固定六条任务预览，右栏嵌入现有 `WBP_QuestTracker`。六条预览用于展示 Selected、Hover、Normal 素材效果，不持有 QuestID，也不读取任务状态。

当时计划使用 `T_Title` 作标题板、`T_Panel` 作右栏底图、`T_SideBar` / `T_SideBarSub` 作左栏主框与分类栏。这套素材职责已在后继设计中纠正，不能据此重建现有 UI。

2026-08-03 的直接后继方案改为：

- 使用 `2048 × 1152` 母版，按贴图原始尺寸和公式定位。
- 左栏采用 `T_Panel`，`VerticalBox_QuestList` 初始为空，另建 `WBP_QuestListRow` 视觉模板。
- `T_SideBar` / `T_SideBarSub` 分别承担滚动轨道与 Thumb，弃用 `T_Title`。
- 右栏按 `496 × 934` 原始尺寸嵌入 Tracker，不再附加右栏底图或缩放容器。

保留的历史边界：Builder 位于 `EscapeGameEditor`，Python 仅作入口；装配只处理 Designer 结构，不查询任务、不绑定运行时事件、不初始化 Tracker，也不修改现有 Tracker 资产。原文描述的是计划，未提供编译、Automation、Designer 或 PIE 已通过的证据。

后续资料：

- [动态容器装配设计](2026-08-03-quest-journal-dynamic-ready-assembly-design.md)：直接替代本方案的装配契约。
- [动态容器装配计划](../../Plans/Dialogue/2026-08-03-quest-journal-dynamic-ready-assembly.md)：对应实施切片。
- [Quest Journal 运行时设计](2026-08-29-quest-journal-runtime-design.md)：后续预览与全局追踪分离方案；其中的设计和验收目标不能作为运行成功证据。

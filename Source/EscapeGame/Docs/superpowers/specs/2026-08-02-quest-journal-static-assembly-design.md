# Quest Journal 静态 UMG 装配设计

日期：2026-08-02  
状态：设计已确认，等待规格复核后实施。

## 目标

使用 `/Game/UI/Quest/QuestJournal` 中现有的八张任务日志 UI 贴图，创建或重建：

```text
/Game/UI/Quest/QuestJournal/WBP_QuestJournal
```

目标是交付与参考图相同信息分区的静态 Widget Blueprint：左侧为带滚动条的任务列表预览，右侧是复用现有 `WBP_QuestTracker` 的任务详情区域。

本轮属于 Editor-only UI 装配胶水代码与工具脚本。它只创建 Designer `WidgetTree`、设置贴图、位置、大小、裁剪、默认预览文本和控件名称。

## 明确不在本轮范围

- 不新建或修改 `UDialogueQuestSubsystem`、任务数据、显示快照、追踪状态或任务列表查询。
- 不修改 `UQuestTrackerWidget`、`UQuestObjectiveRowWidget` 或已有 `WBP_QuestTracker`。
- 不执行 `InitializeQuestTracker`，不绑定 `OnQuestRuntimeChanged`。
- 不添加任务行点击、选中、Hover 事件、追踪切换、按钮事件、菜单开关、输入映射或输入模式切换。
- 不实现任务排序、筛选、分类、距离、奖励、历史页签或任务详情扩展。
- 不修改现有 `Content/UI/Quest/WBP_QuestTracker.uasset`、`WBP_QuestObjectiveRow.uasset`，也不触碰工作区中已有的 Quest 资源移动/删除改动。

## 现有架构与复用边界

`WBP_QuestTracker` 的原生父类 `UQuestTrackerWidget` 当前只读取 `UDialogueQuestSubsystem::GetTrackedQuestDisplayData`，并在初始化后显示当前追踪任务。它没有“传入指定 QuestID 并显示详情”的接口。

因此 `WBP_QuestJournal` 本轮仅把 `WBP_QuestTracker` 作为右栏的嵌入式、未初始化详情视觉容器。该控件实例保留在 `NamedSlot_QuestTrackerPreview` 内，供后续运行时切片调用其现有初始化接口，或在确定需求后新增“显示指定任务”接口。

左栏同样只生成静态预览行；它们不是 `UQuestListRowWidget`，不持有 QuestID，也不读取任务状态。

## 文件与职责

| 文件 | 职责 |
| --- | --- |
| `Source/EscapeGameEditor/Public/QuestJournalWidgetBuilderLibrary.h` | Editor Builder 公共入口。 |
| `Source/EscapeGameEditor/Private/QuestJournalWidgetBuilderLibrary.cpp` | 加载资源、创建/重建 `WBP_QuestJournal`、编译并保存。 |
| `Source/EscapeGameEditor/Private/Tests/QuestJournalWidgetBuilderLibraryTest.cpp` | 验证静态层级、贴图、滚动容器、预览行和嵌入 Tracker。 |
| `Content/Python/create_quest_journal_widget.py` | 一键调用 Builder 的 Unreal Python 入口。 |
| `Content/UI/Quest/QuestJournal/WBP_QuestJournal.uasset` | Builder 生成的最终 Widget Blueprint。 |

Builder 放在 `EscapeGameEditor`，与现有 Quest Tracker Builder 同模块，避免 Runtime 模块引入 Editor API。

## 资源映射

所有纹理均来自 `/Game/UI/Quest/QuestJournal`：

| 资源 | 静态用途 |
| --- | --- |
| `T_Menu` | 根层全屏菜单底图。 |
| `T_Title` | 顶部“任务日志”标题板。 |
| `T_Panel` | 右栏详情面板底图。 |
| `T_SideBar` | 左栏主框。 |
| `T_SideBarSub` | 左栏标题/分类子栏。 |
| `T_MissionNormal` | 普通预览任务行背景。 |
| `T_MissionHover` | 静态 Hover 状态预览行背景。 |
| `T_MissionSelected` | 静态 Selected 状态预览行背景。 |

不会生成或修改 PNG，也不会依赖旧的 `/Game/UI/Quest/QuestTrack` 贴图路径。

## WidgetTree 结构

根节点使用 `SafeZone -> ScaleBox -> SizeBox(1920 x 1080) -> CanvasPanel_Root`，使静态画布在不同 16:9 分辨率下等比缩放。

```text
SafeZone_Root
└─ ScaleBox_ReferenceCanvas (ScaleToFit)
   └─ SizeBox_ReferenceCanvas (1920 x 1080)
      └─ CanvasPanel_Root
         ├─ Image_MenuBackground                 <- T_Menu
         ├─ Image_Title                           <- T_Title
         ├─ Image_LeftSidebar                     <- T_SideBar
         ├─ Image_LeftSidebarHeader               <- T_SideBarSub
         ├─ Text_QuestListHeader                  <- “任务列表（静态预览）”
         ├─ ScrollBox_QuestList                   <- 左栏裁剪与滚动条
         │  └─ VerticalBox_QuestPreviewRows
         │     ├─ PreviewQuestRow_01_Selected
         │     ├─ PreviewQuestRow_02_Hover
         │     ├─ PreviewQuestRow_03_Normal
         │     ├─ PreviewQuestRow_04_Normal
         │     ├─ PreviewQuestRow_05_Normal
         │     └─ PreviewQuestRow_06_Normal
         ├─ Image_RightPanel                      <- T_Panel
         ├─ Text_RightPanelHeader                 <- “任务详情”
         └─ NamedSlot_QuestTrackerPreview
            └─ QuestTracker                       <- WBP_QuestTracker 的生成类
```

每个 `PreviewQuestRow_*` 是固定高度的 `SizeBox -> Overlay`：底层 `Image_RowBackground` 使用上述 Mission 贴图，上层为任务标题与一行摘要。六行默认示例文字为“主线任务 / 寻找线索”“支线任务 / 前往旧城区”“委托任务 / 清理目标”“支线任务 / 与 NPC 会面”“探索任务 / 调查异常”“收集任务 / 寻找物品”。这些文字仅用于 Designer 预览。

`ScrollBox_QuestList` 使用 `ScrollBarVisibility=Visible`，且内容裁剪为 `ClipToBounds`；它不放 Button，也不绑定点击事件。

## 布局规则

- 整体沿用参考图的左右双栏比例：左栏约占可用宽度的 38%，右栏约占 56%，中间保留约 3% 的分隔空隙。
- 顶部标题居中；左右栏顶部对齐，主体区域从标题下方开始。
- 左栏预览行由 ScrollBox 垂直排列，固定高度且有统一间距；Selected / Hover / Normal 三种贴图都在初始 Designer 中可见，便于检查素材效果。
- 右栏 `QuestTracker` 放在 `NamedSlot_QuestTrackerPreview` 的内部安全边距中，通过 `ScaleBox` 等比缩放；其视觉层级由现有 `WBP_QuestTracker` 决定，Journal Builder 不复制它的内部控件。
- 右栏不额外创建目标行、标题或描述动态控件，避免与 `WBP_QuestTracker` 的既有职责重复。

## Builder 行为与错误处理

`BuildQuestJournalWidget()` 需要：

1. 验证全部八张 QuestJournal 贴图可加载。
2. 验证 `/Game/UI/Quest/WBP_QuestTracker.WBP_QuestTracker_C` 可加载且为 `UQuestTrackerWidget` 子类。
3. 创建或打开 `/Game/UI/Quest/QuestJournal/WBP_QuestJournal`；若目标已存在且父类不兼容，则失败并报告资产路径与实际父类。
4. 覆盖性重建该 WBP 的 `WidgetTree`，编译并保存 Package。
5. 在非 Editor 构建下返回 false 和明确错误；不让 Runtime Target 引用 UMGEditor、AssetTools 或 WidgetBlueprint API。

重建只覆盖 `WBP_QuestJournal` 自己的 Designer 树，不改写嵌入的 `WBP_QuestTracker`。Python 入口和 Builder 日志必须明确提示这一点。

## 静态验证

Automation Test 创建 GUID 测试目录下的临时 WBP，并在结束时强制删除。它验证：

1. WBP 原生父类为 `UUserWidget`。
2. 根层的 SafeZone、ScaleBox、`1920 x 1080` 参考画布存在，ScaleBox 为 `ScaleToFit`。
3. 八张贴图均被应用到对应图片控件。
4. `ScrollBox_QuestList`、`VerticalBox_QuestPreviewRows` 与六个预览行存在，滚动条可见。
5. 三种任务行贴图均至少出现一次。
6. `NamedSlot_QuestTrackerPreview` 中存在一个 `UQuestTrackerWidget` 子类实例，且其类来自 `WBP_QuestTracker`。
7. Builder 第二次执行后控件名称不重复，层级保持一致。

本轮不把 Editor 编译、Automation Test、Designer 视觉检查或 PIE 写成“已通过”。由开发者执行这些步骤。

## 后续扩展接口（仅记录，不实施）

后续将静态预览行替换为真实任务列表时，应先单独设计 `UQuestJournalWidget` / `UQuestListRowWidget`，并只通过 `UDialogueQuestSubsystem` 的公开显示快照读取任务。右栏若要显示“左栏当前选择的任务”而非“当前追踪任务”，需先为 `UQuestTrackerWidget` 增加显示指定 `FQuestDisplayData` 或 QuestID 的接口；不能让 UI 直接读取 `QuestRuntimeMap`。

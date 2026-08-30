# Quest Journal 动态容器装配设计

日期：2026-08-03  
状态：已确认，待脚本实现。

## 1. 目标

修正 Quest Journal 自动装配脚本，创建或重建：

```text
/Game/UI/Quest/QuestJournal/WBP_QuestJournal
/Game/UI/Quest/QuestJournal/WBP_QuestListRow
```

本轮只完成可供后续运行时逻辑使用的 Widget Blueprint 结构和视觉资源装配，不创建静态任务数据，不实现任务查询、任务选择或详情刷新逻辑。

本设计取代 `2026-08-02-quest-journal-static-assembly-design.md` 中关于静态预览行、`T_Title`、`T_Panel` 和滚动条资源职责的描述；旧文档保留为历史记录。

## 2. 代码类型与实现边界

本轮属于允许由 Agent 实现的 UI 装配胶水代码和 Editor 工具脚本：

- Python 只提供 Unreal Editor 一键入口；
- `EscapeGameEditor` 中的 Builder 负责创建 WidgetTree、设置资源、编译并保存 WBP；
- 不新增运行时任务状态或业务规则；
- 不修改 `UDialogueQuestSubsystem`、`UQuestTrackerWidget` 或任务数据结构；
- 不执行 UE 编译，不运行 Unreal Editor，不直接修改生成后的 `.uasset`。

## 3. 已确认的事实与限制

源 PNG 位于：

```text
E:/Data/GameArtData/stella_quest_journal_v2
```

导入后的资产位于：

```text
/Game/UI/Quest/QuestJournal
```

原始尺寸如下：

| 资源 | 尺寸 | 用途 |
| --- | ---: | --- |
| `T_Menu` | `2048 x 1152` | Quest Journal 全屏母版背景 |
| `T_Panel` | `650 x 827` | 左栏任务列表底图 |
| `T_SideBar` | `32 x 706` | ScrollBox 垂直滚动轨道 |
| `T_SideBarSub` | `41 x 220` | ScrollBox 可移动滚轮（Thumb） |
| `T_MissionNormal` | `816 x 159` | 普通任务行背景 |
| `T_MissionHover` | `816 x 160` | Hover 任务行背景 |
| `T_MissionSelected` | `861 x 161` | 选中任务行背景 |
| `T_Title` | `617 x 211` | 弃用，不加载、不装配 |

现有右栏控件固定复用：

```text
/Game/UI/Quest/WBP_QuestTracker
```

它当前拥有 `496 x 934` 母版，并由 `UQuestTrackerWidget` 在运行时读取当前追踪任务。Quest Journal Builder 只嵌入该控件，不调用 `InitializeQuestTracker`，也不修改它的资产。

独立 PNG 不包含它们在母版上的绝对 X/Y。为避免伪造“原图坐标”，本轮采用用户确认的公式派生布局。所有位置由画布尺寸和资源原始尺寸计算，不使用目测常量。

## 4. 公式派生布局

### 4.1 根画布

```text
SizeBox_QuestJournalDisplay
└─ ScaleBox_QuestJournalDisplay (ScaleToFit)
   └─ SizeBox_QuestJournalMaster (2048 x 1152)
      └─ CanvasPanel_QuestJournalMaster
```

`T_Menu` 以 `(0, 0)`、`2048 x 1152` 绘制。外层 ScaleBox 只整体等比缩放，不改变母版内部比例。

### 4.2 左右两栏

画布按宽度均分为两个 `1024 x 1152` 半区，各自放置原始尺寸控件并居中：

```text
LeftPanelX = (1024 - 650) / 2 = 187
LeftPanelY = (1152 - 827) / 2 = 162.5

TrackerX = 1024 + (1024 - 496) / 2 = 1288
TrackerY = (1152 - 934) / 2 = 109
```

最终位置和尺寸：

| 区域 | Position | Size |
| --- | --- | --- |
| 左栏 `T_Panel` | `(187, 162.5)` | `(650, 827)` |
| 左栏动态 ScrollBox | `(187, 162.5)` | `(650, 827)` |
| 右栏 `WBP_QuestTracker` | `(1288, 109)` | `(496, 934)` |

右栏不再使用 `T_Panel`，也不添加额外标题或静态详情文字。

## 5. 左栏动态容器

左栏 WidgetTree：

```text
Overlay_LeftQuestList
├─ Image_LeftPanel                         <- T_Panel
└─ ScrollBox_QuestList
   └─ VerticalBox_QuestList                <- 初始为空、设为变量
```

规则：

- `VerticalBox_QuestList` 初始无子节点；
- Builder 不创建任何示例任务、占位任务或静态预览文字；
- ScrollBox 使用 `ClipToBounds`；
- ScrollBox 始终显示滚动条，但滚轮位置和长度由 ScrollBox 根据内容动态管理；
- `T_SideBar` 写入垂直 Background/Track Brush；
- `T_SideBarSub` 写入 Normal、Hovered、Dragged Thumb Brush；
- 不再创建 `Image_LeftSidebar` 或 `Image_LeftSidebarHeader`；
- 未来运行时逻辑只向 `VerticalBox_QuestList` 添加 `WBP_QuestListRow` 实例。

## 6. WBP_QuestListRow 纯视觉模板

`WBP_QuestListRow` 本轮使用 `UUserWidget` 作为父类，只提供 Designer 结构和未来绑定插槽。

### 6.1 尺寸公式

以 Selected 背景恰好占满 `650` 宽为统一缩放比例：

```text
RowScale = 650 / 861
RowWidth = 650
RowHeight = 161 * RowScale
```

Normal、Hover 和 Selected 都使用 `RowScale` 等比缩放并在统一 `650 x RowHeight` 画布中居中。代码中保留公式，不写入人工四舍五入后的魔法数字。

### 6.2 公共文字区域

普通任务图是文字对齐基准。把 Normal 图左右各一个 `NormalHeight` 宽的区域视作端部装饰，中间区域作为公共文字列：

```text
NormalContentX = NormalHeight
NormalContentWidth = NormalWidth - 2 * NormalHeight
```

该矩形先乘 `RowScale`，再加上 Normal 背景在统一行画布中的水平居中偏移。Normal、Hover、Selected 三种状态始终复用同一个 `CanvasPanel_QuestTextContent` Slot，因此选中态只改变背景，不移动标题和描述。

### 6.3 WidgetTree

```text
SizeBox_QuestListRow
└─ CanvasPanel_QuestListRow
   ├─ Image_NormalBackground               <- 默认可见
   ├─ Image_HoverBackground                <- 默认 Collapsed
   ├─ Image_SelectedBackground             <- 默认 Collapsed
   ├─ Button_SelectQuest                   <- 透明交互层、设为变量
   └─ CanvasPanel_QuestTextContent
      └─ VerticalBox_QuestText
         ├─ Text_QuestTitle                <- 设为变量
         └─ Text_QuestDescription          <- 设为变量
```

本轮不自动切换 Hover/Selected 可见性，也不响应 Button。后续运行时父类负责更新这些状态。

## 7. 右栏复用

Journal 直接用现有生成类创建：

```text
QuestTracker <- /Game/UI/Quest/WBP_QuestTracker.WBP_QuestTracker_C
```

规则：

- 使用 `496 x 934` 原始母版尺寸；
- 不再放入会重新计算尺寸的右栏 ScaleBox；
- 不复制 Tracker 内部标题、描述、状态或目标列表；
- 不修改、不编译、不保存 Tracker Blueprint Package；
- `QuestTracker` 设为变量，供后续 Journal 原生类初始化。

## 8. Builder 与 Python 行为

`BuildQuestJournalWidget()` 按以下顺序执行：

1. 加载除 `T_Title` 外的七张 QuestJournal 贴图；
2. 验证现有 `WBP_QuestTracker` 的 GeneratedClass 是 `UQuestTrackerWidget` 子类；
3. 创建或重建 `WBP_QuestListRow`；
4. 编译 Row Blueprint；
5. 创建或重建 `WBP_QuestJournal`；
6. 编译 Journal Blueprint；
7. 只保存 Row 与 Journal 两个 Package。

Python 文件 `Content/Python/create_quest_journal_widget.py` 仍只调用反射 Builder。成功日志必须明确说明：

- 重建了 Journal 和 Row 两个 WBP；
- 左栏动态容器保持为空；
- 没有修改现有 `WBP_QuestTracker`；
- 没有接入任务运行时逻辑。

## 9. 错误处理

- 任一必需贴图缺失时，报告精确 ObjectPath 并停止；
- `WBP_QuestTracker` 缺失或父类不兼容时停止；
- 已有 Journal/Row 父类不兼容时停止，不自动改父类；
- Row 编译失败时不继续构建 Journal；
- Journal 编译失败时不保存成功状态；
- Python 找不到反射 Builder 时，提示关闭 UE 后冷编译 Editor Target 并重启。

## 10. 静态验证与开发者验收

Agent 只运行不启动 UE 的契约测试、Python 语法检查和 `git diff --check`。

契约测试验证：

- `T_Title` 不再出现在 Builder；
- 没有 `PreviewQuestRow`、示例标题或静态任务文本；
- 画布、Panel、Tracker 的尺寸和位置来自公式；
- Sidebar/SidebarSub 分别进入轨道和 Thumb Brush；
- `VerticalBox_QuestList` 初始为空；
- Row 三态背景和公共文字容器存在；
- Builder 只保存 Journal 与 Row，不保存 Tracker；
- Python 仍是薄入口且没有任务运行时符号。

开发者后续负责：

1. 完全关闭 UE 后冷编译 `EscapeGameEditor | Development | Win64`；
2. 重启 UE；
3. 执行 `Content/Python/create_quest_journal_widget.py`；
4. 检查两份生成的 WBP 和 Designer 对齐；
5. 后续另行实现任务列表刷新、选择状态和 Tracker 初始化。

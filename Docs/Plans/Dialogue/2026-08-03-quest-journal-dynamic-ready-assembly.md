# Quest Journal 动态容器装配实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 修正 Quest Journal 自动装配入口，使其生成空的动态任务列表、纯视觉任务行模板，并在右栏按原始尺寸复用现有 `WBP_QuestTracker`。

**Architecture:** Unreal Python 保持薄入口，所有 WidgetTree 构造继续由 `EscapeGameEditor` 中的 `UQuestJournalWidgetBuilderLibrary` 完成。Builder 以 `2048 x 1152` 为母版，用资源尺寸公式计算 Panel、Tracker 和任务行位置，同时把 Sidebar/SidebarSub 写入 ScrollBox 样式；不加入任务运行时逻辑。

**Tech Stack:** Unreal Engine 5.7、C++、UMG WidgetTree、Slate `FScrollBarStyle`、PythonScriptPlugin、系统 Python 静态契约测试。

---

## 文件职责

| 文件 | 职责 |
| --- | --- |
| `D:/unreal project/EscapeGame/Tools/Editor/test_create_quest_journal_widget.py` | 不启动 UE 的契约测试，约束资源职责、公式布局、动态空容器、Row 模板和 Python 桥接。 |
| `D:/unreal project/EscapeGame/Source/EscapeGameEditor/Private/QuestJournalWidgetBuilderLibrary.cpp` | 创建/重建 Row 与 Journal WidgetTree，编译并保存两份 WBP。 |
| `D:/unreal project/EscapeGame/Content/Python/create_quest_journal_widget.py` | 一键调用反射 Builder 并输出准确范围日志。 |
| `D:/unreal project/EscapeGame/Source/EscapeGameEditor/Public/QuestJournalWidgetBuilderLibrary.h` | 保持现有公开入口，不新增反射声明。 |

## Task 1：把静态预览契约改成动态容器契约

**Files:**

- Modify: `D:/unreal project/EscapeGame/Tools/Editor/test_create_quest_journal_widget.py`

- [x] **Step 1：修改 Python 成功日志测试**

成功路径继续断言只调用一次 `build_quest_journal_widget()`，并改为检查日志包含 `WBP_QuestListRow`、`dynamic list is empty` 和 `QuestTracker asset was not modified`。

- [x] **Step 2：替换 Builder 静态契约**

测试必须断言以下正向契约：

```python
for token in (
    "ReferenceWidth = 2048.0f",
    "ReferenceHeight = 1152.0f",
    "PanelWidth = 650.0f",
    "PanelHeight = 827.0f",
    "TrackerWidth = 496.0f",
    "TrackerHeight = 934.0f",
    "RowScale = PanelWidth / MissionSelectedWidth",
    "LeftPanelPosition",
    "TrackerPosition",
    "WBP_QuestListRow",
    "VerticalBox_QuestList",
    "Image_NormalBackground",
    "Image_HoverBackground",
    "Image_SelectedBackground",
    "CanvasPanel_QuestTextContent",
    "Button_SelectQuest",
    "SetWidgetBarStyle",
    "SetVerticalBackgroundImage",
    "SetNormalThumbImage",
    "SetHoveredThumbImage",
    "SetDraggedThumbImage",
):
    assert token in source
```

测试必须断言以下旧实现完全消失：

```python
for forbidden in (
    "TitleTexturePath",
    "T_Title.T_Title",
    "PreviewQuestRows",
    "PreviewQuestRow_",
    "VerticalBox_QuestPreviewRows",
    "Text_QuestListHeader",
    "Text_RightPanelHeader",
    "Image_RightPanel",
    "NamedSlot_QuestTrackerPreview",
    "ScaleBox_QuestTrackerPreview",
):
    assert forbidden not in source
```

保存契约改为精确两项：Row 与 Journal；同时断言没有保存 Tracker Package。

- [x] **Step 3：运行测试并确认先失败**

Run:

```bash
python Tools/Editor/test_create_quest_journal_widget.py
```

Expected: `FAIL`，第一个错误来自旧 `1920 x 1080`、旧静态预览行或旧 Python 日志。

## Task 2：重建动态就绪的 Row 与 Journal

**Files:**

- Modify: `D:/unreal project/EscapeGame/Source/EscapeGameEditor/Private/QuestJournalWidgetBuilderLibrary.cpp`

- [x] **Step 1：替换资源与尺寸常量**

保留七张必需资源并删除 `T_Title`：

```cpp
constexpr float ReferenceWidth = 2048.0f;
constexpr float ReferenceHeight = 1152.0f;
constexpr float HalfReferenceWidth = ReferenceWidth * 0.5f;
constexpr float PanelWidth = 650.0f;
constexpr float PanelHeight = 827.0f;
constexpr float TrackerWidth = 496.0f;
constexpr float TrackerHeight = 934.0f;
constexpr float MissionNormalWidth = 816.0f;
constexpr float MissionNormalHeight = 159.0f;
constexpr float MissionHoverWidth = 816.0f;
constexpr float MissionHoverHeight = 160.0f;
constexpr float MissionSelectedWidth = 861.0f;
constexpr float MissionSelectedHeight = 161.0f;
constexpr float RowScale = PanelWidth / MissionSelectedWidth;
constexpr float RowWidth = PanelWidth;
constexpr float RowHeight = MissionSelectedHeight * RowScale;

const FVector2D LeftPanelPosition(
    (HalfReferenceWidth - PanelWidth) * 0.5f,
    (ReferenceHeight - PanelHeight) * 0.5f);
const FVector2D TrackerPosition(
    HalfReferenceWidth + (HalfReferenceWidth - TrackerWidth) * 0.5f,
    (ReferenceHeight - TrackerHeight) * 0.5f);
```

`FQuestJournalTextures` 只含 `Menu`、`Panel`、`Sidebar`、`SidebarSub` 和三张 Mission 资源。

每张纹理加载后立即用 `GetSizeX/GetSizeY` 对照上述常量。任一尺寸不同都返回包含 ObjectPath、期望尺寸和实际尺寸的错误，禁止继续按旧尺寸装配。

- [x] **Step 2：增加 Brush 与透明 Button 帮助函数**

```cpp
FSlateBrush MakeTextureBrush(UTexture2D* Texture, const FVector2D ImageSize)
{
    FSlateBrush Brush;
    Brush.DrawAs = ESlateBrushDrawType::Image;
    Brush.SetResourceObject(Texture);
    Brush.SetImageSize(ImageSize);
    return Brush;
}

UButton* MakeTransparentButton(UWidgetTree* WidgetTree, const FName Name)
{
    UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
    Button->bIsVariable = true;
    FButtonStyle Style = Button->GetStyle();
    Style.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
    Style.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
    Style.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
    Style.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
    Button->SetStyle(Style);
    return Button;
}
```

- [x] **Step 3：实现 `BuildQuestListRowTree`**

创建 `650 x RowHeight` 的 `SizeBox -> CanvasPanel`。三张背景均使用 `RowScale` 等比缩放后居中；默认只显示 Normal。文字内容矩形必须由 Normal 图公式得出：

```cpp
const FVector2D NormalSize(
    MissionNormalWidth * RowScale,
    MissionNormalHeight * RowScale);
const FVector2D HoverSize(
    MissionHoverWidth * RowScale,
    MissionHoverHeight * RowScale);
const FVector2D SelectedSize(RowWidth, RowHeight);
const FVector2D NormalPosition(
    (RowWidth - NormalSize.X) * 0.5f,
    (RowHeight - NormalSize.Y) * 0.5f);
const FVector2D ContentPosition(
    NormalPosition.X + MissionNormalHeight * RowScale,
    NormalPosition.Y);
const FVector2D ContentSize(
    (MissionNormalWidth - 2.0f * MissionNormalHeight) * RowScale,
    NormalSize.Y);
```

创建并标记变量：`Image_NormalBackground`、`Image_HoverBackground`、`Image_SelectedBackground`、`Button_SelectQuest`、`Text_QuestTitle`、`Text_QuestDescription`。三态背景共用一个 `CanvasPanel_QuestTextContent`，不创建状态切换逻辑。

- [x] **Step 4：实现 ScrollBox 样式**

```cpp
FScrollBarStyle ScrollBarStyle = FScrollBarStyle::GetDefault();
FSlateBrush NoDrawBrush;
NoDrawBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
const FSlateBrush TrackBrush = MakeTextureBrush(
    Textures.Sidebar,
    FVector2D(Textures.Sidebar->GetSizeX(), Textures.Sidebar->GetSizeY()));
const FSlateBrush ThumbBrush = MakeTextureBrush(
    Textures.SidebarSub,
    FVector2D(Textures.SidebarSub->GetSizeX(), Textures.SidebarSub->GetSizeY()));
ScrollBarStyle
    .SetVerticalBackgroundImage(TrackBrush)
    .SetVerticalTopSlotImage(NoDrawBrush)
    .SetVerticalBottomSlotImage(NoDrawBrush)
    .SetNormalThumbImage(ThumbBrush)
    .SetHoveredThumbImage(ThumbBrush)
    .SetDraggedThumbImage(ThumbBrush)
    .SetThickness(static_cast<float>(Textures.SidebarSub->GetSizeX()));
QuestListScroll->SetWidgetBarStyle(ScrollBarStyle);
QuestListScroll->SetScrollbarThickness(
    FVector2D(Textures.SidebarSub->GetSizeX(), Textures.SidebarSub->GetSizeY()));
```

ScrollBox 与 `T_Panel` 共用 `(187, 162.5)` 起点。Panel 保持 `650 x 827`；ScrollBox 使用 `PanelWidth + ThumbImageSize.X = 691` 宽，使内部扣除 41 像素滚动条后任务内容仍完整保留 `650` 宽。唯一子节点为初始为空且 `bIsVariable = true` 的 `VerticalBox_QuestList`。

- [x] **Step 5：重写 `BuildQuestJournalTree`**

Journal 只包含：

```text
Image_MenuBackground
Image_LeftPanel
ScrollBox_QuestList
  VerticalBox_QuestList
QuestTracker
```

`QuestTracker` 直接以 `TrackerPosition`、`496 x 934` 加入母版 Canvas，不再经过 NamedSlot 或 ScaleBox，并设置 `bIsVariable = true`。

- [x] **Step 6：按 Row -> Journal 顺序编译和保存**

在 `BuildQuestJournalWidgetAtPath` 中先创建 `WBP_QuestListRow`，父类为 `UUserWidget`；编译成功后再创建 Journal。最终保存列表必须是：

```cpp
TArray<UPackage*> PackagesToSave;
PackagesToSave.Add(RowBlueprint->GetOutermost());
PackagesToSave.Add(JournalBlueprint->GetOutermost());
```

不得把 `TrackerBlueprint->GetOutermost()` 加入保存列表。

- [x] **Step 7：运行静态契约测试**

Run:

```bash
python Tools/Editor/test_create_quest_journal_widget.py
```

Expected: Python 日志断言暂时失败，Builder 结构断言通过。

## Task 3：更新 Python 薄入口

**Files:**

- Modify: `D:/unreal project/EscapeGame/Content/Python/create_quest_journal_widget.py`

- [x] **Step 1：更新模块说明、函数说明和成功日志**

成功日志使用以下语义，不声称运行时逻辑已完成：

```python
unreal.log(
    f"Rebuilt {TARGET_WIDGET_PATH} and "
    "/Game/UI/Quest/QuestJournal/WBP_QuestListRow. "
    "The dynamic list is empty, the existing QuestTracker asset was not "
    "modified, and no quest runtime logic was added."
)
```

Builder 缺失错误继续提示先冷编译 `EscapeGameEditor` 并重启 UE。

- [x] **Step 2：运行 Python 语法和静态契约测试**

Run:

```bash
python -m py_compile Content/Python/create_quest_journal_widget.py
python Tools/Editor/test_create_quest_journal_widget.py
```

Expected:

```text
PASS: QuestJournal Editor builder dynamic-ready contract
```

## Task 4：最终静态校验

**Files:**

- Verify: `D:/unreal project/EscapeGame/Content/Python/create_quest_journal_widget.py`
- Verify: `D:/unreal project/EscapeGame/Source/EscapeGameEditor/Private/QuestJournalWidgetBuilderLibrary.cpp`
- Verify: `D:/unreal project/EscapeGame/Tools/Editor/test_create_quest_journal_widget.py`

- [x] **Step 1：检查旧静态实现已移除**

Run:

```bash
git grep -n -E "T_Title|PreviewQuestRow|VerticalBox_QuestPreviewRows|Image_RightPanel|ScaleBox_QuestTrackerPreview" -- \
  Content/Python/create_quest_journal_widget.py \
  Source/EscapeGameEditor/Private/QuestJournalWidgetBuilderLibrary.cpp \
  Tools/Editor/test_create_quest_journal_widget.py
```

Expected: 只有测试中的 forbidden 字符串，没有 Builder 或 Python 实现命中。

- [x] **Step 2：检查范围和格式**

Run:

```bash
git diff --check -- \
  Content/Python/create_quest_journal_widget.py \
  Source/EscapeGameEditor/Private/QuestJournalWidgetBuilderLibrary.cpp \
  Tools/Editor/test_create_quest_journal_widget.py
```

Expected: 无输出，退出码 `0`。

- [x] **Step 3：保留 UE 侧验收边界**

Agent 不编译 UE、不执行 Editor Python、不修改生成的 `.uasset`。开发者随后关闭 UE、冷编译 Editor Target、重启并执行脚本，验收实际 Designer 结果。

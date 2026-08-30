# Quest Tracker Reference 严格重装配实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 `WBP_QuestTracker` 严格按照 `assembled_right_tracker.png` 的组件层级和母版布局生成，并在游戏 HUD 中以 `248×467` 等比显示。

**Architecture:** Editor-only Builder 在 `496×934` 的唯一母版 Canvas 中装配外框、标题、主卡片、动态目标列表、分隔线和底部折叠行，再通过最外层 `ScaleBox` 统一缩放到 `248×467`。运行时 `UQuestTrackerWidget` 和任务 Subsystem 不变；目标行仍由现有显示数据动态创建。

**Tech Stack:** Unreal Engine 5.7、C++、UMG、Widget Blueprint、EscapeGameEditor、Automation Test、Unreal Python。

---

## 文件与职责

| 文件 | 操作 | 职责 |
| --- | --- | --- |
| `Source/EscapeGameEditor/Private/Tests/QuestTrackerWidgetBuilderLibraryTest.cpp` | Modify | 固定根显示尺寸、母版尺寸、ScaleBox、母版组件坐标和动态目标行契约。 |
| `Source/EscapeGameEditor/Private/QuestTrackerWidgetBuilderLibrary.cpp` | Modify | 按 reference 重建 `WBP_QuestTracker` 与 `WBP_QuestObjectiveRow`。 |
| `Tools/Editor/create_quest_tracker_widgets.py` | Modify | 成功日志明确报告新的母版尺寸与显示尺寸。 |
| `Docs/superpowers/specs/2026-07-30-quest-tracker-reference-reassembly-design.md` | Read only | 已确认的设计输入。 |

本计划不修改 `UI/QuestTrackerWidget.*`、`DialogueQuestSubsystem.*`、根 HUD、背包、输入映射或任何 Texture 资产设置。

## 固定数值

```cpp
constexpr float TrackerDisplayWidth = 248.0f;
constexpr float TrackerDisplayHeight = 467.0f;
constexpr float TrackerMasterWidth = 496.0f;
constexpr float TrackerMasterHeight = 934.0f;
constexpr float ObjectiveRowWidth = 444.0f;
constexpr float ObjectiveRowHeight = 80.0f;
constexpr float ObjectiveBackgroundHeight = 64.0f;
```

Tracker 母版 Canvas 中的组件矩形：

```text
Image_TrackerRoot        (  0,   0, 496, 934)
Image_Header             (  8,   0, 480, 210)
Text_QuestTitle          ( 72,  84, 352,  30)
Text_QuestState          (168, 118, 160,  24)
Image_MainCard           ( 20, 228, 456, 290)
Text_QuestDescription    ( 45, 260, 406, 220)
ScrollBox_Objectives     ( 26, 526, 444, 240)
Image_Divider            ( 36, 766, 424,  34)
Image_FoldRow            ( 27, 814, 442,  69)
```

---

### Task 1：把旧 Builder 测试改成新母版合约

**Files:**

- Modify: `Source/EscapeGameEditor/Private/Tests/QuestTrackerWidgetBuilderLibraryTest.cpp`
- Test: `Source/EscapeGameEditor/Private/Tests/QuestTrackerWidgetBuilderLibraryTest.cpp`

- [ ] **Step 1：补齐测试所需 UMG 类型 include**

加入：

```cpp
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
```

- [ ] **Step 2：增加 Canvas 矩形断言 Helper**

在测试文件匿名 namespace 中增加：

```cpp
void TestCanvasRect(
    FAutomationTestBase& Test,
    UWidgetTree* WidgetTree,
    const FName WidgetName,
    const FVector2D ExpectedPosition,
    const FVector2D ExpectedSize)
{
    UWidget* Widget = WidgetTree ? WidgetTree->FindWidget(WidgetName) : nullptr;
    Test.TestNotNull(*FString::Printf(TEXT("%s exists"), *WidgetName.ToString()), Widget);
    UCanvasPanelSlot* Slot = Widget ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr;
    Test.TestNotNull(*FString::Printf(TEXT("%s uses CanvasPanelSlot"), *WidgetName.ToString()), Slot);
    if (Slot)
    {
        Test.TestTrue(
            *FString::Printf(TEXT("%s position matches reference"), *WidgetName.ToString()),
            Slot->GetPosition().Equals(ExpectedPosition));
        Test.TestTrue(
            *FString::Printf(TEXT("%s size matches reference"), *WidgetName.ToString()),
            Slot->GetSize().Equals(ExpectedSize));
    }
}
```

- [ ] **Step 3：把 Tracker 根尺寸断言从旧母版改成游戏显示尺寸**

将旧的 `496×934` 根断言替换为：

```cpp
TestTrue(TEXT("Tracker display width is 248"),
    FMath::IsNearlyEqual(TrackerRoot->GetWidthOverride(), 248.0f));
TestTrue(TEXT("Tracker display height is 467"),
    FMath::IsNearlyEqual(TrackerRoot->GetHeightOverride(), 467.0f));
```

- [ ] **Step 4：断言 ScaleBox 和内部母版尺寸**

检查：

```cpp
UScaleBox* DisplayScaleBox = Cast<UScaleBox>(
    TrackerBlueprint->WidgetTree->FindWidget(TEXT("ScaleBox_QuestTrackerDisplay")));
TestNotNull(TEXT("Tracker has display ScaleBox"), DisplayScaleBox);
if (DisplayScaleBox)
{
    TestTrue(TEXT("ScaleBox uses ScaleToFit"),
        DisplayScaleBox->GetStretch() == EStretch::ScaleToFit);
    TestTrue(TEXT("ScaleBox preserves aspect ratio"),
        DisplayScaleBox->GetStretchDirection() == EStretchDirection::Both);
}

USizeBox* MasterSizeBox = Cast<USizeBox>(
    TrackerBlueprint->WidgetTree->FindWidget(TEXT("SizeBox_QuestTrackerMaster")));
TestNotNull(TEXT("Tracker has 496x934 master SizeBox"), MasterSizeBox);
if (MasterSizeBox)
{
    TestTrue(TEXT("Master width is 496"),
        FMath::IsNearlyEqual(MasterSizeBox->GetWidthOverride(), 496.0f));
    TestTrue(TEXT("Master height is 934"),
        FMath::IsNearlyEqual(MasterSizeBox->GetHeightOverride(), 934.0f));
}
```

- [ ] **Step 5：逐项断言 reference 母版坐标**

调用 `TestCanvasRect`：

```cpp
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Image_TrackerRoot"), FVector2D(0.0f, 0.0f), FVector2D(496.0f, 934.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Image_Header"), FVector2D(8.0f, 0.0f), FVector2D(480.0f, 210.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Text_QuestTitle"), FVector2D(72.0f, 84.0f), FVector2D(352.0f, 30.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Text_QuestState"), FVector2D(168.0f, 118.0f), FVector2D(160.0f, 24.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Image_MainCard"), FVector2D(20.0f, 228.0f), FVector2D(456.0f, 290.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Text_QuestDescription"), FVector2D(45.0f, 260.0f), FVector2D(406.0f, 220.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("ScrollBox_Objectives"), FVector2D(26.0f, 526.0f), FVector2D(444.0f, 240.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Image_Divider"), FVector2D(36.0f, 766.0f), FVector2D(424.0f, 34.0f));
TestCanvasRect(*this, TrackerBlueprint->WidgetTree,
    TEXT("Image_FoldRow"), FVector2D(27.0f, 814.0f), FVector2D(442.0f, 69.0f));
```

- [ ] **Step 6：把目标行模板断言改为 `444×80`**

断言目标行根 `SizeBox_ObjectiveRow` 是 `444×80`，并增加：

```cpp
UImage* ObjectiveBackground = Cast<UImage>(
    RowBlueprint->WidgetTree->FindWidget(TEXT("Image_ObjectiveBackground")));
TestNotNull(TEXT("Objective background exists"), ObjectiveBackground);
UCanvasPanelSlot* BackgroundSlot = ObjectiveBackground
    ? Cast<UCanvasPanelSlot>(ObjectiveBackground->Slot)
    : nullptr;
TestNotNull(TEXT("Objective background uses CanvasPanelSlot"), BackgroundSlot);
if (BackgroundSlot)
{
    TestTrue(TEXT("Objective background position is 0,0"),
        BackgroundSlot->GetPosition().Equals(FVector2D::ZeroVector));
    TestTrue(TEXT("Objective background size is 444x64"),
        BackgroundSlot->GetSize().Equals(FVector2D(444.0f, 64.0f)));
}
```

- [ ] **Step 7：由开发者执行 RED 验证**

开发者编译并运行：

```text
EscapeGame.Editor.QuestTrackerWidgetBuilder.BuildsRequiredHierarchy
```

预期旧 Builder 下测试失败，首个行为差异应是 Tracker 根宽仍为 `496`，而新合约要求 `248`。
Agent 不编译、不运行 Automation Test。

---

### Task 2：重做目标行模板为母版目标区尺寸

**Files:**

- Modify: `Source/EscapeGameEditor/Private/QuestTrackerWidgetBuilderLibrary.cpp`
- Test: `Source/EscapeGameEditor/Private/Tests/QuestTrackerWidgetBuilderLibraryTest.cpp`

- [ ] **Step 1：替换目标行尺寸常量**

将旧 `594×85` 替换为：

```cpp
constexpr float ObjectiveRowWidth = 444.0f;
constexpr float ObjectiveRowHeight = 80.0f;
constexpr float ObjectiveBackgroundHeight = 64.0f;
```

- [ ] **Step 2：把目标行内部容器改为 Canvas**

`BuildObjectiveRowTree` 使用：

```text
SizeBox_ObjectiveRow (444×80)
  CanvasPanel_ObjectiveRow
    Image_ObjectiveBackground (0,0,444,64)
    HorizontalBox_ObjectiveContent (34,8,376,48)
```

生产代码核心为：

```cpp
UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(
    UCanvasPanel::StaticClass(), TEXT("CanvasPanel_ObjectiveRow"));
Root->SetContent(Canvas);

AddToCanvas(
    Canvas,
    MakeImage(WidgetTree, TEXT("Image_ObjectiveBackground"), ObjectiveRowTexture),
    FVector2D::ZeroVector,
    FVector2D(ObjectiveRowWidth, ObjectiveBackgroundHeight),
    0);

UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>(
    UHorizontalBox::StaticClass(), TEXT("HorizontalBox_ObjectiveContent"));
AddToCanvas(
    Canvas,
    Content,
    FVector2D(34.0f, 8.0f),
    FVector2D(376.0f, 48.0f),
    1);
```

- [ ] **Step 3：调整目标行文字字号与间距**

在 `496×934` 母版空间中保持可读字号：

```text
Text_ObjectiveCompletion: 18 px，右侧 Padding 8
Text_ObjectiveDescription: 18 px，Fill
Text_ObjectiveProgress: 18 px，左侧 Padding 12
```

外层缩到 50% 后等效约 9 px；若 Designer 预览确认过小，只允许整体调整三者字号，禁止改变行背景矩形。

- [ ] **Step 4：由开发者执行目标行 PASS 验证**

重新运行同一 Automation Test。预期目标行根尺寸和背景矩形断言通过；Tracker 新合约仍保持 RED，直到 Task 3 完成。

---

### Task 3：重做 Tracker 的两层缩放结构

**Files:**

- Modify: `Source/EscapeGameEditor/Private/QuestTrackerWidgetBuilderLibrary.cpp`
- Test: `Source/EscapeGameEditor/Private/Tests/QuestTrackerWidgetBuilderLibraryTest.cpp`

- [ ] **Step 1：增加 ScaleBox 类型和显示／母版常量**

加入：

```cpp
#include "Components/ScaleBox.h"
```

替换旧 Tracker 尺寸常量：

```cpp
constexpr float TrackerDisplayWidth = 248.0f;
constexpr float TrackerDisplayHeight = 467.0f;
constexpr float TrackerMasterWidth = 496.0f;
constexpr float TrackerMasterHeight = 934.0f;
```

- [ ] **Step 2：加载底部折叠行纹理**

增加路径：

```cpp
const TCHAR* FoldRowTexturePath =
    TEXT("/Game/UI/Quest/objective_rows/T_side_quest_fold_row.T_side_quest_fold_row");
```

在 `FQuestTrackerTextures` 增加：

```cpp
TObjectPtr<UTexture2D> FoldRow;
```

`LoadRequiredTextures` 必须加载并校验它；缺失时返回 `false`，错误信息包含完整 Object Path。

- [ ] **Step 3：建立显示根、ScaleBox 和母版 SizeBox**

`BuildTrackerTree` 的根结构改为：

```cpp
USizeBox* DisplayRoot = WidgetTree->ConstructWidget<USizeBox>(
    USizeBox::StaticClass(), TEXT("SizeBox_QuestTrackerDisplay"));
DisplayRoot->SetWidthOverride(TrackerDisplayWidth);
DisplayRoot->SetHeightOverride(TrackerDisplayHeight);
WidgetTree->RootWidget = DisplayRoot;

UScaleBox* DisplayScaleBox = WidgetTree->ConstructWidget<UScaleBox>(
    UScaleBox::StaticClass(), TEXT("ScaleBox_QuestTrackerDisplay"));
DisplayScaleBox->SetStretch(EStretch::ScaleToFit);
DisplayScaleBox->SetStretchDirection(EStretchDirection::Both);
DisplayRoot->SetContent(DisplayScaleBox);

USizeBox* MasterRoot = WidgetTree->ConstructWidget<USizeBox>(
    USizeBox::StaticClass(), TEXT("SizeBox_QuestTrackerMaster"));
MasterRoot->SetWidthOverride(TrackerMasterWidth);
MasterRoot->SetHeightOverride(TrackerMasterHeight);
DisplayScaleBox->AddChild(MasterRoot);

UCanvasPanel* MasterCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
    UCanvasPanel::StaticClass(), TEXT("CanvasPanel_QuestTrackerMaster"));
MasterRoot->SetContent(MasterCanvas);
```

- [ ] **Step 4：删除旧 Overlay 和旧 Canvas 装配路径**

删除 `Overlay_QuestTracker`、`CanvasPanel_TrackerContent` 以及把根外框铺满 Overlay 的旧逻辑。
后续所有组件都直接加入 `CanvasPanel_QuestTrackerMaster`，从而让测试能够读取唯一母版坐标。

- [ ] **Step 5：按 reference 固定矩形装配全部组件**

依次调用 `AddToCanvas`：

```cpp
AddToCanvas(MasterCanvas,
    MakeImage(WidgetTree, TEXT("Image_TrackerRoot"), Textures.TrackerRoot),
    FVector2D(0.0f, 0.0f), FVector2D(496.0f, 934.0f), 0);
AddToCanvas(MasterCanvas,
    MakeImage(WidgetTree, TEXT("Image_Header"), Textures.Header),
    FVector2D(8.0f, 0.0f), FVector2D(480.0f, 210.0f), 1);
AddToCanvas(MasterCanvas,
    MakeImage(WidgetTree, TEXT("Image_MainCard"), Textures.MainCard),
    FVector2D(20.0f, 228.0f), FVector2D(456.0f, 290.0f), 1);
AddToCanvas(MasterCanvas,
    MakeImage(WidgetTree, TEXT("Image_Divider"), Textures.Divider),
    FVector2D(36.0f, 766.0f), FVector2D(424.0f, 34.0f), 1);
AddToCanvas(MasterCanvas,
    MakeImage(WidgetTree, TEXT("Image_FoldRow"), Textures.FoldRow),
    FVector2D(27.0f, 814.0f), FVector2D(442.0f, 69.0f), 1);
```

- [ ] **Step 6：按 reference 安全区装配运行时文字**

保持现有四个 BindWidget 名称。使用：

```text
Text_QuestTitle       (72,84,352,30), Font 24, Center, no wrap, Z=2
Text_QuestState       (168,118,160,24), Font 16, Center, no wrap, Z=2
Text_QuestDescription (45,260,406,220), Font 18, Left, auto wrap, Z=2
```

文字颜色继续使用现有浅金色，不在本切片引入字体资产或材质。

- [ ] **Step 7：装配动态目标滚动区**

创建 `ScrollBox_Objectives` 并放置到 `(26,526,444,240)`；滚动条保持折叠。其唯一静态子控件是空的：

```cpp
UVerticalBox* ObjectiveList = WidgetTree->ConstructWidget<UVerticalBox>(
    UVerticalBox::StaticClass(), TEXT("VerticalBox_ObjectiveList"));
ObjectiveList->bIsVariable = true;
ObjectiveScroll->AddChild(ObjectiveList);
```

禁止在 Builder 中创建三条固定 `UQuestObjectiveRowWidget`；reference 的三行仅代表可视容量。

- [ ] **Step 8：保留底部折叠行为纯视觉**

`Image_FoldRow` 只创建 `UImage`，不创建 `Button`，不绑定点击事件，不打开 Quest Journal。

- [ ] **Step 9：由开发者执行 Tracker PASS 验证**

开发者编译并运行：

```text
EscapeGame.Editor.QuestTrackerWidgetBuilder.BuildsRequiredHierarchy
```

预期新根、ScaleBox、母版、全部 reference 坐标、动态容器与 RowClass 断言通过。

---

### Task 4：更新 Python 交付日志并生成资产

**Files:**

- Modify: `Tools/Editor/create_quest_tracker_widgets.py`

- [ ] **Step 1：保留现有 Builder 可用性检查和失败处理**

不得删除：

```python
builder = getattr(unreal, "QuestTrackerWidgetBuilderLibrary", None)
if builder is None:
    raise RuntimeError(...)

if not builder.build_quest_tracker_widgets():
    raise RuntimeError(...)
```

- [ ] **Step 2：更新成功日志**

成功后输出：

```python
unreal.log("Generated /Game/UI/Quest/WBP_QuestObjectiveRow (444x80 master row)")
unreal.log("Generated /Game/UI/Quest/WBP_QuestTracker (496x934 master -> 248x467 display)")
```

- [ ] **Step 3：由开发者在 UE Editor 执行脚本**

运行：

```text
D:/unreal project/EscapeGame/Tools/Editor/create_quest_tracker_widgets.py
```

预期覆盖重建以下已有 Widget Blueprint 的 WidgetTree：

```text
/Game/UI/Quest/WBP_QuestObjectiveRow
/Game/UI/Quest/WBP_QuestTracker
```

若失败，只根据 Output Log 中第一个完整错误定位，不继续处理后续派生错误。

---

### Task 5：Designer 静态视觉验收

**Files:**

- Inspect: `Content/UI/Quest/WBP_QuestObjectiveRow.uasset`
- Inspect: `Content/UI/Quest/WBP_QuestTracker.uasset`
- Reference: `E:/Data/GameArtData/stella_quest_components_v1/reference/assembled_right_tracker.png`

- [ ] **Step 1：核对 WidgetTree 层级**

在 Designer 中确认：

```text
SizeBox_QuestTrackerDisplay
  ScaleBox_QuestTrackerDisplay
    SizeBox_QuestTrackerMaster
      CanvasPanel_QuestTrackerMaster
```

- [ ] **Step 2：核对整体尺寸**

确认 Designer 中母版保持 `496×934`，最终 Desired Size 为 `248×467`，没有非等比拉伸。

- [ ] **Step 3：与 reference 并排检查组件关系**

逐项确认：

- 标题板覆盖根外框顶部，不漂到左上角。
- 主卡片横跨主体上半区，不缩成小描述框。
- 目标区恰好容纳三条 `444×80` 动态行。
- 分隔线位于目标区之后。
- 底部折叠行位于外框内部下方。
- 任何纹理都没有超出 `496×934` 母版。

- [ ] **Step 4：检查贴图背景接缝**

如果深蓝区域没有明显接缝，本阶段不修改 Texture。

如果出现接缝，记录具体组件、位置和截图，再创建独立的 UI 材质校色切片；禁止在本任务中直接抠图、改源 PNG 或使用色键透明。

- [ ] **Step 5：停止，不运行 PIE**

本切片完成于 Designer 静态验收。不要修改 HUD 根资产，不运行 PIE，不接入 J 键或底部行交互。

---

## 完成标准

- Builder 合约测试覆盖 `248×467` 显示根、`496×934` 母版、ScaleBox 和所有 reference 组件矩形。
- `WBP_QuestTracker` 不再出现旧截图中左上角小标题／小卡片、大面积空白画布的错误结构。
- 三条 reference 目标行对应动态列表的可视容量，不是三条静态假数据。
- `WBP_QuestObjectiveRow` 与目标区宽度一致，并保留行间距。
- 底部折叠行只完成视觉装配，不越权实现任务详情交互。
- 未修改任务核心逻辑、HUD 根资产和 Texture 资产设置。

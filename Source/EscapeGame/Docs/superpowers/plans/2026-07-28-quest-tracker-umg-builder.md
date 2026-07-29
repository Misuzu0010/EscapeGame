# Quest Tracker UMG Builder Implementation Plan

> **For agentic workers:** Execute this plan inline and stop after each task for developer verification. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 使用 Editor-only C++ Builder 和一个 Python 入口脚本，自动生成可嵌入 HUD 的 `WBP_QuestObjectiveRow` 与 `WBP_QuestTracker`。

**Architecture:** `EscapeGameEditor` 模块负责访问 UE 5.7 的 `UWidgetBlueprint` 和 `UWidgetTree` 内部编辑器 API；Python 只调用一个稳定的 `UBlueprintFunctionLibrary` 入口。运行时 Widget 继续通过已有 `UQuestTrackerWidget`、`UQuestObjectiveRowWidget` 读取显示快照，不在 Builder 中实现任何任务规则。

**Tech Stack:** Unreal Engine 5.7、C++、UMGEditor、Widget Blueprint、Unreal Python、Automation Test。

---

## 文件与职责

| 文件 | 职责 |
| --- | --- |
| `Source/EscapeGameEditor/Public/QuestTrackerWidgetBuilderLibrary.h` | 暴露 Python 可调用的构建入口，并提供测试用可变目标路径。 |
| `Source/EscapeGameEditor/Private/QuestTrackerWidgetBuilderLibrary.cpp` | 校验纹理与父类、创建/重建两个 Widget Blueprint、构造 WidgetTree、编译并保存。 |
| `Source/EscapeGameEditor/Private/Tests/QuestTrackerWidgetBuilderLibraryTest.cpp` | 验证生成资产父类、BindWidget 名称、动态容器和 RowClass 引用。 |
| `Tools/Editor/create_quest_tracker_widgets.py` | 在 UE Editor 中调用 Builder；失败时抛出明确错误。 |
| `Content/UI/Quest/WBP_QuestObjectiveRow.uasset` | 脚本运行后生成的动态目标行模板。 |
| `Content/UI/Quest/WBP_QuestTracker.uasset` | 脚本运行后生成的右上角任务追踪栏。 |

本切片不修改 `Content/UI/Inventory/WBP_HUD.uasset`、`UI/GameHUDWidget.*`、`DialogueQuestSubsystem.*` 或任何 Inventory 文件。

## 固定装配契约

设计空间为 `1920x1080`。`WBP_QuestTracker` 自身固定为 `496x934`，与 `T_assembled_right_tracker` 的原始尺寸和比例一致；根 HUD 在后续切片中把它锚定右上角。

### `WBP_QuestObjectiveRow`

```text
SizeBox_ObjectiveRow (594x85)
  Overlay_ObjectiveRow
    Image_ObjectiveBackground -> T_objective_row_normal
    HorizontalBox_ObjectiveContent
      Text_ObjectiveCompletion
      Text_ObjectiveDescription (Fill)
      Text_ObjectiveProgress
```

必须存在并设为变量的 BindWidget 名称：

```text
Text_ObjectiveDescription
Text_ObjectiveProgress
Text_ObjectiveCompletion
```

### `WBP_QuestTracker`

```text
SizeBox_QuestTracker (496x934)
  Overlay_QuestTracker
    Image_TrackerRoot -> T_tracker_root_frame
    CanvasPanel_TrackerContent
      Image_Header -> T_quest_header_plate
      Text_QuestTitle
      Text_QuestState
      Image_MainCard -> T_main_quest_card
      Text_QuestDescription
      ScrollBox_Objectives
        VerticalBox_ObjectiveList
      Image_Divider -> T_celestial_divider
```

必须存在并设为变量的 BindWidget 名称：

```text
Text_QuestTitle
Text_QuestDescription
Text_QuestState
VerticalBox_ObjectiveList
```

`QuestObjectiveRowClass` 必须指向生成的 `WBP_QuestObjectiveRow`。目标行只由 `UQuestTrackerWidget::ApplyQuestDisplayData` 动态创建，Builder 不预摆固定目标行。

## Task 1：先建立 Builder 合约测试

**Files:**

- Create: `Source/EscapeGameEditor/Private/Tests/QuestTrackerWidgetBuilderLibraryTest.cpp`
- Read: `Source/EscapeGameEditor/Private/Tests/ResourceImporterWidgetBuilderLibraryTest.cpp`

- [x] **Step 1：声明测试路径和构建调用**

新增 `EscapeGame.Editor.QuestTrackerWidgetBuilder.BuildsRequiredHierarchy`，使用 `/Game/Tests/Generated/QuestTrackerBuilder` 作为测试目录，调用：

```cpp
FString Error;
const bool bBuilt = UQuestTrackerWidgetBuilderLibrary::BuildQuestTrackerWidgetsAtPath(
    TEXT("/Game/Tests/Generated/QuestTrackerBuilder"),
    Error);
TestTrue(TEXT("Builder succeeds"), bBuilt);
TestTrue(TEXT("Builder error is empty"), Error.IsEmpty());
```

- [x] **Step 2：验证父类和必需控件**

加载两个生成的 `UWidgetBlueprint`，断言父类分别是 `UQuestObjectiveRowWidget` 与 `UQuestTrackerWidget`；用 `WidgetTree->FindWidget` 检查七个 BindWidget 名称，并断言 `VerticalBox_ObjectiveList` 是 `UVerticalBox`。

- [x] **Step 3：验证动态边界**

遍历 Tracker WidgetTree，断言不存在 `UQuestObjectiveRowWidget` 实例，证明 Builder 没有预摆固定目标行；通过 `FindFProperty<FClassProperty>` 读取生成类 CDO 的 `QuestObjectiveRowClass`，断言它指向测试目录的 Row Blueprint GeneratedClass。

- [x] **Step 4：由开发者确认 RED**

开发者编译 Editor Target。预期第一个完整错误是 `QuestTrackerWidgetBuilderLibrary.h` 不存在；Agent 不编译、不运行 Automation Test。

## Task 2：实现 Editor-only Builder

**Files:**

- Create: `Source/EscapeGameEditor/Public/QuestTrackerWidgetBuilderLibrary.h`
- Create: `Source/EscapeGameEditor/Private/QuestTrackerWidgetBuilderLibrary.cpp`
- Read: `Source/EscapeGameEditor/Private/ResourceImporterWidgetBuilderLibrary.cpp`

- [x] **Step 1：声明公开入口**

```cpp
UCLASS()
class ESCAPEGAMEEDITOR_API UQuestTrackerWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Editor|Quest UI")
    static bool BuildQuestTrackerWidgets();

    static bool BuildQuestTrackerWidgetsAtPath(
        const FString& AssetDirectory,
        FString& OutError);
};
```

公开入口固定写入 `/Game/UI/Quest`；测试入口允许替换目录，但仍要求有效 `/Game/` Long Package Name。

- [x] **Step 2：集中加载并校验纹理**

使用 `LoadObject<UTexture2D>` 加载：

```text
/Game/UI/Quest/frames/T_tracker_root_frame.T_tracker_root_frame
/Game/UI/Quest/panels/T_quest_header_plate.T_quest_header_plate
/Game/UI/Quest/panels/T_main_quest_card.T_main_quest_card
/Game/UI/Quest/objective_rows/T_objective_row_normal.T_objective_row_normal
/Game/UI/Quest/dividers/T_celestial_divider.T_celestial_divider
```

任何纹理缺失时立即返回 `false`，`OutError` 必须包含完整 Object Path；禁止生成使用空 Brush 的残缺 Widget。

- [x] **Step 3：创建或重建 Row Blueprint**

用 `UWidgetBlueprintFactory` 创建 `WBP_QuestObjectiveRow`，父类设为 `UQuestObjectiveRowWidget::StaticClass()`。资产已存在时保留 Package，但用新的 transactional `UWidgetTree` 替换旧树；创建固定契约中的 SizeBox、Overlay、Image 与 HorizontalBox，并把三个 TextBlock 的 `bIsVariable` 设为 `true`。

- [x] **Step 4：创建或重建 Tracker Blueprint**

用同一模式创建 `WBP_QuestTracker`，父类设为 `UQuestTrackerWidget::StaticClass()`。根 SizeBox 设置 `WidthOverride=496`、`HeightOverride=934`；所有运行时字段按固定 BindWidget 名称设置为变量。目标区使用 ScrollBox 包裹唯一的空 `VerticalBox_ObjectiveList`。

- [x] **Step 5：设置 RowClass**

先编译 Row Blueprint，再取得 `GeneratedClass`；编译 Tracker Blueprint 后，通过反射设置其 GeneratedClass CDO 的 protected 配置属性，不修改运行时类：

```cpp
FClassProperty* RowClassProperty = FindFProperty<FClassProperty>(
    UQuestTrackerWidget::StaticClass(),
    TEXT("QuestObjectiveRowClass"));
if (!RowClassProperty)
{
    OutError = TEXT("UQuestTrackerWidget.QuestObjectiveRowClass property was not found.");
    return false;
}
RowClassProperty->SetPropertyValue_InContainer(
    TrackerBlueprint->GeneratedClass->GetDefaultObject(),
    RowBlueprint->GeneratedClass);
```

随后将 Tracker Blueprint 标记为 Modified 并再次编译，确保 Class Default 被序列化。Builder 不修改 `UQuestTrackerWidget.h/.cpp`。

- [x] **Step 6：编译并原子保存两个 Package**

按 Row、Tracker 顺序调用 `FKismetEditorUtilities::CompileBlueprint`。两个 Blueprint 状态均非 Error 后，再调用 `UEditorLoadingAndSavingUtils::SavePackages`；任一失败时返回 `false` 并给出具体资产路径。

## Task 3：添加一键 Python 入口

**Files:**

- Create: `Tools/Editor/create_quest_tracker_widgets.py`

- [x] **Step 1：检查 Builder 类型**

```python
import unreal

builder = getattr(unreal, "QuestTrackerWidgetBuilderLibrary", None)
if builder is None:
    raise RuntimeError(
        "QuestTrackerWidgetBuilderLibrary is unavailable. "
        "Build the EscapeGameEditor target and restart Unreal Editor first."
    )
```

- [x] **Step 2：执行并报告结果**

调用 `builder.build_quest_tracker_widgets()`；返回 false 时抛出错误并要求查看 Output Log，成功时只输出两个生成资产的路径。

## Task 4：开发者验证生成结果

- [ ] **Step 1：编译 Editor Target**

由开发者编译。若失败，只提供第一个完整错误；Agent 不启动编译。

- [ ] **Step 2：执行 Python**

在 UE Editor 使用 `Tools -> Execute Python Script` 执行：

```text
D:/unreal project/EscapeGame/Tools/Editor/create_quest_tracker_widgets.py
```

预期生成：

```text
/Game/UI/Quest/WBP_QuestObjectiveRow
/Game/UI/Quest/WBP_QuestTracker
```

- [ ] **Step 3：Designer 静态检查**

打开两个 Widget Blueprint，检查父类、WidgetTree、七个 BindWidget、`QuestObjectiveRowClass` 和 `496x934` 根尺寸。Tracker 的目标列表必须为空。

- [ ] **Step 4：视觉检查**

在 `1920x1080` Preview 中临时把 Tracker 放到右上角，确认保持 `496:934` 比例、未越界、文字不遮挡边框、目标数量变化不改变根尺寸。该步骤不运行 PIE。

## 后续停止线

本计划完成后停止。只有在背包 AI 不再修改根 HUD 且开发者确认生成资产正确后，才创建下一切片：给 `UGameHUDWidget` 增加可选 `QuestTrackerWidget` 绑定，并通过单独 Builder 更新 `WBP_HUD` 的右上角子控件。

# Inventory UMG Builder Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use subagent-driven-development or executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 用完整参考底图稳定重建背包 Menu、动态 Slot 模板和独立 Hotbar，确保 PIE 不透出世界场景且静态美术不变形或重复叠加。

**Architecture:** `UInventoryWidgetBuilderLibrary` 是唯一的 WidgetTree 写入者；Python 只作一键入口。Menu 使用原始 `1518×881` 的 `T_inventory_kit` 作为唯一静态视觉层，外层全屏 `ScaleToFit` 保持比例；C++ 运行时仍是创建背包/快捷栏动态槽位的唯一位置。

**Tech Stack:** Unreal Engine 5.7、C++、UMG/UMGEditor、AssetTools、Widget Blueprint、PythonScriptPlugin、UE Automation Test。

---

## 文件与职责

| 文件 | 职责 |
| --- | --- |
| `Source/EscapeGameEditor/Public/InventoryWidgetBuilderLibrary.h` | C++/Python 可调用的 Builder API。 |
| `Source/EscapeGameEditor/Private/InventoryWidgetBuilderLibrary.cpp` | 完整底图导入、预检、三个 Tree 构建、类引用、保存。 |
| `Source/EscapeGameEditor/Private/Tests/InventoryWidgetBuilderLibraryTest.cpp` | Tree、尺寸、无重复静态层、幂等性与失败路径的 Automation Test。 |
| `Tools/Editor/create_inventory_widgets.py` | 只调用 C++ Builder 的一键入口。 |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-28-inventory-umg-builder-design.md` | 已确认的视觉和边界契约。 |

禁止修改 `InventoryComponent.*`、`WBP_HUD.uasset`、`GameHUDWidget.*`、Quest、Dialogue 与属性 UI。Agent 不运行编译、Automation Test 或 PIE；由开发者执行最小验证。

### Task 1: 为完整底图写 RED 约束

**Files:**

- Modify: `Source/EscapeGameEditor/Private/Tests/InventoryWidgetBuilderLibraryTest.cpp`

- [ ] **Step 1: 断言完整图和全屏等比容器**

```cpp
TestEqual(TEXT("Complete menu background keeps its native design width"),
    FrameDesignSizeBox->GetWidthOverride(), 1518.0f);
TestEqual(TEXT("Complete menu background keeps its native design height"),
    FrameDesignSizeBox->GetHeightOverride(), 881.0f);
TestEqual(TEXT("Decorated menu frame scales to fit"),
    FrameScaleBox->GetStretch(), EStretch::ScaleToFit);
TestTrue(TEXT("MenuFullBackgroundImage uses T_inventory_kit"),
    MenuFullBackgroundImage->GetBrush().GetResourceObject() == MenuFullBackgroundTexture);
```

使用 `UCanvasPanelSlot::GetAnchors()` 断言 `FrameScaleBox` 从 `(0,0)` 到 `(1,1)`，并断言背景 Canvas Size 为 `1518×881`。

- [ ] **Step 2: 断言动态网格与精确子控件尺寸**

```cpp
TestEqual(TEXT("Builder does not pre-create fixed inventory slots"),
    ItemGrid->GetChildrenCount(), 0);
TestEqual(TEXT("ItemGrid keeps the verified horizontal position"),
    ItemGridSlot->GetPosition().X, 436.0f);
TestEqual(TEXT("ItemGrid keeps six-slot design width"),
    ItemGridSlot->GetSize().X, 600.0f);
TestEqual(TEXT("Slot keeps the frame aspect-ratio height"),
    SlotSizeBox->GetHeightOverride(), 92.0f * 120.0f / 126.0f);
```

断言 `ItemGrid` 是可绑定的 `UWrapBox`、`HotbarGrid` 是可绑定的空 `UHorizontalBox`；断言 Slot 的三个 BindWidget 保持不变。

- [ ] **Step 3: 断言不会重复绘制旧静态层**

```cpp
TestNull(TEXT("Complete background replaces SidebarWeightBar"),
    MenuBlueprint->WidgetTree->FindWidget(TEXT("SidebarWeightBar")));
TestNull(TEXT("Complete background replaces DetailPanelVisual"),
    MenuBlueprint->WidgetTree->FindWidget(TEXT("DetailPanelVisual")));
TestNull(TEXT("FooterSortButton does not redraw a second static button texture"),
    FooterSortButton->GetStyle().Disabled.GetResourceObject());
```

覆盖所有旧侧栏、分类、搜索、筛选和详情 Widget 名称；五个 Footer 锚点都应禁用、无 `OnClicked`、无 Disabled Brush 资源，并逐一断言其确认后的坐标与尺寸。

- [ ] **Step 4: 开发者确认 RED**

开发者编译 `EscapeGameEditor` 后运行 `EscapeGame.Editor.InventoryWidgetBuilder.BuildsDynamicInventoryWidgets`。当前 Agent 不运行该操作；任何失败先报告第一个完整编译错误或断言。

### Task 2: 导入完整底图并重建 Menu Tree

**Files:**

- Modify: `Source/EscapeGameEditor/Public/InventoryWidgetBuilderLibrary.h`
- Modify: `Source/EscapeGameEditor/Private/InventoryWidgetBuilderLibrary.cpp`

- [ ] **Step 1: 实现有明确失败信息的完整图导入**

```cpp
const TCHAR* FullMenuTexturePath =
    TEXT("/Game/UI/Inventory/Components/T_inventory_kit.T_inventory_kit");
const TCHAR* FullMenuTextureSourcePath =
    TEXT("E:/Data/GameArtData/stella_inventory_components_v2/inventory_kit.png");

if (!IFileManager::Get().FileExists(FullMenuTextureSourcePath))
{
    OutError = FString::Printf(
        TEXT("Complete inventory background is missing. Expected imported asset %s or source PNG %s."),
        FullMenuTexturePath, FullMenuTextureSourcePath);
    return false;
}
```

使用 `UAssetImportTask` 和 `IAssetTools::ImportAssetTasks` 导入缺失的资产；公开 `EnsureInventoryFullBackground()`，并在两个 Builder 入口都预检它。

- [ ] **Step 2: 用唯一完整美术层构建 Menu**

```cpp
FrameScaleSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
FrameScaleBox->SetStretch(EStretch::ScaleToFit);
FrameDesignSizeBox->SetWidthOverride(1518.0f);
FrameDesignSizeBox->SetHeightOverride(881.0f);

AddToCanvas(FrameCanvas, MakeImage(WidgetTree,
    TEXT("MenuFullBackgroundImage"), Textures.FullMenu),
    FVector2D::ZeroVector, FVector2D(1518.0f, 881.0f), 0);
```

不得创建 `MenuFrameImage`、任何 `Sidebar*`、`Category*Visual`、`SearchFieldVisual`、`FilterButtonVisual` 或 `DetailPanelVisual`。

- [ ] **Step 3: 按完整图固定动态层和扩展锚点**

```cpp
AddToCanvas(FrameCanvas, ItemGrid,
    FVector2D(436.0f, 248.0f), FVector2D(600.0f, 480.0f), 3);

FSlateBrush TransparentBrush;
TransparentBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
Button->SetIsEnabled(false);
```

标题使用 `(521,69)`、`476×52`；Footer 坐标和尺寸必须是：Sort `(323,774)/200×56`、Split `(540,774)/192×56`、Discard `(756,774)/189×56`、Mark `(972,774)/191×56`、Close `(1188,774)/188×56`。不绑定任何业务事件。

### Task 3: 保持动态背包与快捷栏契约

**Files:**

- Modify: `Source/EscapeGameEditor/Private/InventoryWidgetBuilderLibrary.cpp`
- Verify: `Source/EscapeGame/Inventory/UI/InventoryMenuWidget.cpp`
- Verify: `Source/EscapeGame/Inventory/UI/InventoryHotbarWidget.cpp`

- [ ] **Step 1: 保留 Slot 的等比尺寸和 BindWidget**

保持 `SizeBox_InventorySlot=92×(92*120/126)`，`SlotButton` 全覆盖，`IconImage` 安全边距，`CountText` 右下固定。仅使用 `T_slot_frame_04_common` 的 Tint 状态。

- [ ] **Step 2: 保留动态容器为空**

```cpp
UWrapBox* ItemGrid = WidgetTree->ConstructWidget<UWrapBox>(
    UWrapBox::StaticClass(), TEXT("ItemGrid"));
ItemGrid->bIsVariable = true;
check(ItemGrid->GetChildrenCount() == 0);
```

Hotbar 同样只构建命名为 `HotbarGrid` 的空 `UHorizontalBox`；根 SizeBox 固定为 `460×(92*120/126)`，避免 HorizontalBox 在运行时把 Slot 边框纵向拉伸。仍通过反射把两个 `SlotWidgetClass` 指到 Slot Blueprint GeneratedClass；不修改 `RefreshInventory`、`RefreshHotbar` 或库存数组。

### Task 4: 开发者验收

**Files:**

- Run: `Tools/Editor/create_inventory_widgets.py`
- Verify: `/Game/UI/Inventory/WBP_InventorySlot`
- Verify: `/Game/UI/Inventory/WBP_InventoryMenu`
- Verify: `/Game/UI/Inventory/WBP_InventoryHotbar`

- [ ] **Step 1: 执行一键构建**

编译并重启 UE Editor 后，从 `Tools -> Execute Python Script` 执行 `Tools/Editor/create_inventory_widgets.py`。预期：如需要，自动导入 `T_inventory_kit`；三个目标 Widget Blueprint 保存成功。

- [ ] **Step 2: 检查 Designer**

预期：完整边框、侧栏、右侧详情和底部区域均由一张背景图显示；没有多层旧静态纹理；`ItemGrid`/`HotbarGrid` 在 Designer 中均为空；Slot 边框不变形。

- [ ] **Step 3: 检查 PIE**

预期：背景遮罩覆盖屏幕，完整图居中且等比，不露出旧底图透明孔洞；默认容量显示 30 个运行时槽；数量变化不改变槽位外部尺寸；底部按钮不触发任何功能。

若失败，只提交第一个完整错误或一张包含分辨率的 PIE 截图。Agent 不记录未经开发者实际执行确认的“通过”结论。

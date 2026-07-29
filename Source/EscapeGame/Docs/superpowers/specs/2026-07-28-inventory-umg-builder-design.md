# 全屏背包 UMG Builder 设计

**状态：已获确认**  
**更新：2026-07-29**

## 目标

在不修改背包业务系统、根 HUD、Quest 或 Dialogue UI 的前提下，提供可重复执行的 Editor-only Builder 与 Python 入口，重建：

- `/Game/UI/Inventory/WBP_InventorySlot`
- `/Game/UI/Inventory/WBP_InventoryMenu`
- `/Game/UI/Inventory/WBP_InventoryHotbar`

`WBP_InventoryMenu` 的唯一静态美术层是完整参考图 `inventory_kit.png`。它以原始 `1518×881` 设计尺寸放入居中的 `ScaleToFit` 容器：背景遮罩覆盖整个屏幕，外框在任意视口内尽可能占满且绝不发生非等比拉伸。

## 已核实的前提

- `T_stella_inventory_menu` 是 `1466×864` 的不完整外框：左侧栏、右侧详情和底部区域透明，因此不能再作为 Menu 静态底图。
- `inventory_kit.png` 是 `1518×881` 的完整画面，包含侧栏、分类、详情与底部按钮的静态美术。
- Builder 首先查找 `/Game/UI/Inventory/Components/T_inventory_kit.T_inventory_kit`；资产不存在时才从 `E:/Data/GameArtData/stella_inventory_components_v2/inventory_kit.png` 自动导入。源文件和导入均失败时必须输出明确错误，不能生成残缺 Menu。
- `T_slot_frame_04_common` 源比例为 `126:120`。Slot 以 `92×87.62` 等比显示，不能把装饰边框拉伸。
- `UInventoryMenuWidget` 只要求 `ItemGrid: UWrapBox` 与 `SlotWidgetClass`；`UInventoryHotbarWidget` 只要求 `HotbarGrid: UHorizontalBox`、`NumSlot` 与 `SlotWidgetClass`；`UInventorySlotWidget` 只要求 `IconImage`、`CountText`、`SlotButton`。

## Widget 结构

### WBP_InventorySlot

父类为 `UInventorySlotWidget`。

```text
SizeBox_InventorySlot (92 × 87.62)
└── Overlay_InventorySlot
    ├── SlotButton       BindWidget，覆盖整个格子
    ├── IconImage        BindWidget，内边距 9/8/9/8
    └── CountText        BindWidget，右下、内边距 0/0/8/5
```

- 正常、悬停、按下、禁用由同一普通框纹理的不同 Tint 表示；不把稀有度框误作输入状态，也不虚构 Selected 业务状态。
- 点击、拖拽、交换仍由现有 `UInventorySlotWidget` 和 `UInventoryComponent` 处理；Builder 不直接读写 `InventoryComponent::Items`。
- `TooltipClass` 显式指向已有 `WBP_ItemToolTip`，Builder 只校验和引用它，不重建它。

### WBP_InventoryMenu

父类为 `UInventoryMenuWidget`。

```text
FullScreenCanvas
├── Backdrop                         全屏半透明遮罩
└── FrameScaleBox                    全屏锚点、ScaleToFit、居中
    └── FrameDesignSizeBox           1518 × 881
        └── FrameCanvas
            ├── MenuFullBackgroundImage  T_inventory_kit，1518 × 881
            ├── TitleText                静态“背包”
            ├── ItemGrid                 BindWidget / UWrapBox / 初始为空
            └── Footer*Button            透明、禁用的未来扩展锚点
```

- `MenuFullBackgroundImage` 是唯一静态美术层；不得再创建旧的侧栏、分类、搜索、详情或底部图片 Widget，避免重复叠加、比例不一致和透明孔洞。
- `ItemGrid` 位于完整图验证后的设计坐标 `(436, 248)`，尺寸 `600×480`；六列五行的默认 30 格空间使用 `92×87.62` Slot、`8×8` 间距和水平居中。Builder/Designer 不创建任何固定 Slot，现有 `RefreshInventory` 仍按实际 `InventoryCapacity` 动态生成。
- `TitleText` 位于 `(521, 69)`、尺寸 `476×52`，随完整画面整体等比缩放。
- `FooterSortButton`、`FooterSplitButton`、`FooterDiscardButton`、`FooterMarkButton`、`FooterCloseButton` 分别保留与完整底图内按钮边界一致的透明锚点。它们默认禁用、无 `BindWidget`、无事件绑定、不显示第二层按钮纹理。

### WBP_InventoryHotbar

父类为 `UInventoryHotbarWidget`。

```text
HotbarRootSizeBox (460 × 87.62)
└── HotbarGrid                         BindWidget / UHorizontalBox / 初始为空
```

- `SlotWidgetClass` 指向生成的 `WBP_InventorySlot`；根高度与 Slot 的等比高度一致，避免运行时 `UHorizontalBox` 把装饰框纵向拉伸。
- 现有 Hotbar 只显示 `InventoryComponent` 提供的前 `NumSlot` 个槽位；不复制 `Items`，不保存第二套状态。

## Builder 与失败处理

1. 替换任一 WidgetTree 前，校验完整底图、Slot 边框、Tooltip、三个目标对象类型、原生父类/生成类继承关系，以及 `TooltipClass`/两个 `SlotWidgetClass` 反射属性。
2. 仅当所有预检通过、三个 Blueprint 均可加载或创建后，才统一规范化父类、替换本任务拥有的 Tree、编译并保存。
3. 重复执行重建相同 Tree，不追加控件；`ItemGrid` 与 `HotbarGrid` 始终无 Designer 子项。
4. Python 只调用 C++ Builder，不直接使用未公开 WidgetTree Python API。

## 验证设计

Automation Test 覆盖：

- 父类、必需 BindWidget、空动态容器和 `SlotWidgetClass` / `TooltipClass` 引用。
- `FrameDesignSizeBox` 与完整背景的 `1518×881` 原始尺寸、全屏锚点、`ScaleToFit` 和居中。
- Slot 等比尺寸、ItemGrid 的固定设计坐标/尺寸、五个 Footer 锚点的坐标/尺寸。
- 旧静态拼装 Widget 不存在，Footer 禁用、无业务事件且不绘制第二层纹理。
- 自动导入完整底图、错误路径拒绝和二次重建幂等性。

人工验收：开发者在编译并重启 Editor 后执行 `Tools/Editor/create_inventory_widgets.py`，确认 Menu 画面完整且不露出世界场景；在 PIE 中确认动态 30 格、使用、拖拽交换和 Hotbar 刷新仍走现有逻辑。

## 范围排除

- 不修改 `UInventoryComponent`、`FItemStack`、堆叠、冷却、使用、交换或快捷栏业务映射。
- 不修改 `WBP_HUD.uasset`、`UGameHUDWidget`、Quest、任务日志、Dialogue 或角色属性 UI。
- 不实现底部按钮、分类、筛选、搜索、详情展示或关闭行为；未来须先定义源码契约后才可启用这些锚点。

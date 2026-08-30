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
            ├── TopExtensionControls     顶部透明禁用扩展控件
            ├── CapacityProgressBar      已占用格 / InventoryCapacity
            ├── CapacityText             动态容量文字
            ├── SidebarOptionTexts       左栏四行静态占位文字
            ├── ItemGrid                 BindWidget / UWrapBox / 初始为空
            ├── DetailIconImage          悬停物品图标
            ├── DetailTextBlocks         悬停物品名称/类型/数量/描述
            └── Footer*Button            透明、禁用的未来扩展锚点
```

- `MenuFullBackgroundImage` 是唯一静态美术层；不得再创建旧的侧栏、分类、搜索、详情或底部图片 Widget，避免重复叠加、比例不一致和透明孔洞。
- `ItemGrid` 位于完整图验证后的设计坐标 `(436, 248)`，尺寸 `600×480`；六列五行的默认 30 格空间使用 `92×87.62` Slot、`8×8` 间距和水平居中。Builder/Designer 不创建任何固定 Slot，现有 `RefreshInventory` 仍按实际 `InventoryCapacity` 动态生成。
- `TitleText` 位于 `(521, 69)`、尺寸 `476×52`，随完整画面整体等比缩放。
- `FooterSortButton`、`FooterSplitButton`、`FooterDiscardButton`、`FooterMarkButton`、`FooterCloseButton` 分别保留与完整底图内按钮边界一致的透明锚点。它们默认禁用、无 `BindWidget`、无事件绑定、不显示第二层按钮纹理。

#### 顶部扩展控件

完整底图已经绘制按钮、搜索框和筛选图标，因此 Builder 只叠加透明、禁用且无事件绑定的未来扩展控件，不绘制第二层静态纹理：

| Widget 名称 | 设计坐标 | 尺寸 | 当前行为 |
| --- | ---: | ---: | --- |
| `CategoryWeaponsButton` | `(318, 173)` | `124×60` | 禁用，无事件 |
| `CategoryConsumablesButton` | `(446, 173)` | `125×60` | 禁用，无事件 |
| `CategoryMaterialsButton` | `(574, 173)` | `126×60` | 禁用，无事件 |
| `CategoryQuestButton` | `(704, 173)` | `126×60` | 禁用，无事件 |
| `CategoryMiscButton` | `(833, 173)` | `126×60` | 禁用，无事件 |
| `SearchFieldText` | `(1052, 181)` | `324×42` | 只读提示文字，不接搜索逻辑 |
| `FilterButton` | `(1401, 173)` | `66×60` | 禁用，无事件 |

分类、搜索和筛选在本阶段不读取或修改背包数据。后续必须先定义过滤/搜索规则和源码契约，才可启用。

#### 左侧容量与文字层

容量不表示负重，也不累加 `FItemStack::Count`。`UInventoryMenuWidget::RefreshInventory` 只读统计 `Items` 中 `Count > 0` 的槽位数：

```text
OccupiedSlots = Count(ItemStack.Count > 0)
CapacityText = "OccupiedSlots / InventoryCapacity"
CapacityPercent = InventoryCapacity > 0
    ? Clamp(OccupiedSlots / InventoryCapacity, 0, 1)
    : 0
```

这段逻辑只负责显示，不改变 `InventoryCapacity`、`Items`、添加、堆叠或移除规则。

| Widget 名称 | 设计坐标 | 尺寸 | 内容 |
| --- | ---: | ---: | --- |
| `CapacityProgressBar` | `(94, 294)` | `193×22` | 动态百分比，贴合底图容量条内槽 |
| `CapacityText` | `(136, 341)` | `142×30` | `0 / 30` 形式的动态文字 |
| `SortOptionText` | `(126, 416)` | `132×34` | `默认排序` |
| `RarityOptionText` | `(126, 468)` | `132×34` | `全部稀有度` |
| `RecentOptionText` | `(126, 519)` | `132×34` | `最近获得` |
| `LockedOptionText` | `(126, 570)` | `132×34` | `全部物品` |

四个选项文本均为 `HitTestInvisible` 的静态占位文字，不创建下拉业务逻辑，也不重复绘制底框。

#### 右侧悬停详情

`UInventorySlotWidget` 在鼠标进入有效物品格时只广播当前 `FItemStack`；它不直接持有 Menu，也不写入 `InventoryComponent::Items`。`UInventoryMenuWidget` 在创建动态 Slot 时订阅该 UI 委托，并更新：

| Widget 名称 | 设计坐标 | 尺寸 | 数据来源 |
| --- | ---: | ---: | --- |
| `DetailIconImage` | `(1246, 262)` | `140×130` | `FItemData::Icon`，保持比例并位于深色预览安全区 |
| `DetailNameText` | `(1200, 431)` | `232×36` | `FItemText::Name`，空时回退到 `ID` |
| `DetailTypeText` | `(1200, 480)` | `232×30` | `EItemType` 的 DisplayName |
| `DetailCountText` | `(1200, 523)` | `232×30` | 当前 Slot 的 `FItemStack::Count` |
| `DetailDescriptionText` | `(1200, 568)` | `232×112` | `FItemText::Description`，自动换行 |

- 仅 `Count > 0` 且 `ID` 有效的 Slot 广播详情。
- 鼠标移开后不清空，保留最后一次有效悬停的物品详情。
- 初始详情显示“悬停物品查看详情”，其余字段为空，图标隐藏。
- 单击仍沿用现有 `OnSlotClicked -> UseItem`；悬停详情不改变使用和拖拽语义。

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
- 顶部五个分类按钮和筛选按钮严格贴合完整底图，透明、禁用、无事件；搜索提示区只读。
- 容量条/文字和四个左栏文本的类型、BindWidget、坐标、尺寸与初始状态。
- Slot 悬停委托只在有效物品上广播；Menu 使用只读占用格统计更新容量，并保留最后一次详情。
- 右侧图标与四个详情文本的坐标、尺寸、换行和空状态。
- 旧静态拼装 Widget 不存在，Footer 禁用、无业务事件且不绘制第二层纹理。
- 自动导入完整底图、错误路径拒绝和二次重建幂等性。

人工验收：开发者在编译并重启 Editor 后执行 `Tools/Editor/create_inventory_widgets.py`，确认 Menu 画面完整且不露出世界场景；在 PIE 中确认动态 30 格、使用、拖拽交换和 Hotbar 刷新仍走现有逻辑。

## 范围排除

- 不修改 `UInventoryComponent`、`FItemStack`、堆叠、冷却、使用、交换或快捷栏业务映射。
- 不修改 `WBP_HUD.uasset`、`UGameHUDWidget`、Quest、任务日志、Dialogue 或角色属性 UI。
- 不实现底部按钮、分类、筛选、搜索、详情展示或关闭行为；未来须先定义源码契约后才可启用这些锚点。

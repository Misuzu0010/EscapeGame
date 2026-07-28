# 全屏背包 UMG Builder 设计

**状态：已获确认**  
**日期：2026-07-28**

## 目标

在不修改背包业务系统、根 HUD、任务或对话 UI 的前提下，提供可重复执行的 Editor-only Builder 与 Python 入口，重建三个背包 Widget Blueprint：

- `/Game/UI/Inventory/WBP_InventorySlot`
- `/Game/UI/Inventory/WBP_InventoryMenu`
- `/Game/UI/Inventory/WBP_InventoryHotbar`

`WBP_InventoryMenu` 的最终视觉以 `inventory_kit.png` 为参考：全屏覆盖层、居中、外框保持比例并在视口保留安全边距。它不是小型浮窗。

## 已核实的前提

- `T_stella_inventory_menu` 的原图尺寸为 1466×864，带装饰边框和透明的内容占位区；不得非等比拉伸。
- `T_slot_frame_04_common` 尺寸为 126×120，是普通槽位外框。
- 源码中 `UInventoryMenuWidget` 仅要求 `ItemGrid: UWrapBox` 与 `SlotWidgetClass`。
- 源码中 `UInventoryHotbarWidget` 仅要求 `HotbarGrid: UHorizontalBox`、`NumSlot` 与 `SlotWidgetClass`。
- 源码中 `UInventorySlotWidget` 仅要求 `IconImage`、`CountText`、`SlotButton` 三个 `BindWidget`。
- 当前槽位美术是稀有度外框组，而不是 Normal/Hover/Pressed/Selected 状态组；`UButton` 也没有原生 Selected 状态。

## 方案选择

采用“分层全屏装配”方案：

1. 菜单根使用全屏 Canvas 覆盖层与半透明背景遮罩。
2. 使用 `ScaleBox::Fit` 居中显示 `T_stella_inventory_menu`，按原始比例适配安全区域，不拉伸装饰边框。
3. 在纹理中央内容区放置空的动态 `ItemGrid`。运行时由既有 `RefreshInventory` 创建 30 个槽位；Designer 和 Builder 均不创建固定格子。
4. 顶部标签、左右区域和底部条只使用现有纹理组合成静态视觉层，不读取或复制 `InventoryComponent::Items`。
5. 快捷栏保持独立 Widget，供之后由根 HUD 嵌入；本期不修改 `WBP_HUD` 或 `UGameHUDWidget`。

未采用的方案：

- 仅放背景和网格：不能达到参考图的完整层级。
- 现在实现分类、搜索、排序、拆分、丢弃、标记或关闭行为：没有当前 C++ 契约，且超出背包 UI 装配范围。

## Widget 结构

### WBP_InventorySlot

父类为 `UInventorySlotWidget`。

```text
RootOverlay
├── SlotFrameImage                 T_slot_frame_04_common
├── SafeContentOverlay
│   ├── IconImage                  BindWidget，保留安全内边距
│   └── CountText                  BindWidget，右下、固定对齐
└── SlotButton                     BindWidget，覆盖整个槽位
```

- `SlotButton` 维持已有点击、拖拽与同背包交换调用路径；不直接写 `Items`。
- 正常、悬停、按下使用同一普通槽位纹理的不同 Tint，避免把稀有度颜色错误地表示为输入状态。
- 不创建 Selected 业务状态或物品真相缓存之外的状态。

### WBP_InventoryMenu

父类为 `UInventoryMenuWidget`。

```text
FullScreenCanvas
├── BackdropImage                  全屏半透明遮罩
└── FrameScaleBox                  Fit，居中，保持 1466×864 比例
    └── FrameCanvas
        ├── MenuFrameImage         T_stella_inventory_menu
        ├── TitleText              静态标题
        ├── StaticSidebarVisual    仅视觉
        ├── StaticCategoryVisuals  仅视觉
        ├── StaticDetailVisual     仅视觉
        ├── FooterExtensionButtons 默认禁用、无事件绑定
        └── ItemGrid               BindWidget，UWrapBox，初始为空
```

`ItemGrid` 只放在菜单背景的中央内容区。它以六列、五行的可视空间容纳默认 30 格；数量仍完全以 `InventoryCapacity` 为准，Builder 不假设容量恒为 30，也不预摆格子。

### WBP_InventoryHotbar

父类为 `UInventoryHotbarWidget`。

```text
HotbarRootSizeBox
└── HotbarGrid                     BindWidget，UHorizontalBox，初始为空
```

- 设置 `SlotWidgetClass = WBP_InventorySlot`。
- 固定槽位尺寸、边距与数量文本对齐，避免数量变化引起布局跳动。
- 运行时只显示现有组件提供的前 `NumSlot` 个槽位；不复制 `Items`，不维护第二套物品状态。

## 底部功能扩展预留

参考图中的排序、拆分、丢弃、标记和关闭区域会保留为命名明确的 `UButton` 锚点，但本期满足以下限制：

- 默认 `IsEnabled = false`。
- 不添加 `BindWidget` 字段，不添加 `OnClicked` 绑定，不添加 Blueprint 图表逻辑。
- 不改变库存、分类、筛选、搜索、Tooltip、关闭流程或任何 `UInventoryComponent` 行为。
- 后续必须先在源码中定义显式 UI 契约和权限边界，才可启用对应按钮；不能通过本期静态名称反推或暗中实现业务功能。

## Builder 与错误处理

新增 Editor-only `InventoryWidgetBuilderLibrary` 与 Python 一键入口，沿用已验证的 Resource Importer Builder 模式。

Builder 需要：

1. 校验原生父类、所有目标 Widget Blueprint 路径及关键纹理均可加载；任何一项缺失都返回失败并输出明确 `UE_LOG(Error)`，不保存残缺资产。
2. 创建或加载三个目标 Blueprint，修正父类，重建本任务拥有的 WidgetTree。
3. 明确设置所有源码所需的 `BindWidget` 名称与 `bIsVariable`，以及两个容器的 `SlotWidgetClass`。
4. 验证 `ItemGrid` 与 `HotbarGrid` 在 Designer 中没有子槽位。
5. `CompileBlueprint` 后保存三个 Package；重复执行后得到相同结构，不追加重复控件。

## 验证设计

Editor Automation Test 应覆盖：

- 每个 Blueprint 的父类、根树和必需 BindWidget。
- `ItemGrid` 类型为 `UWrapBox`、`HotbarGrid` 类型为 `UHorizontalBox`，且二者初始无子项。
- `SlotWidgetClass` 指向构建出的 `WBP_InventorySlot`。
- 菜单背景使用 `T_stella_inventory_menu`，槽位使用 `T_slot_frame_04_common`。
- 静态底部扩展按钮存在且默认禁用、没有业务绑定。
- 第二次执行 Builder 不增加 WidgetTree 子项或创建重复资产。

人工验收：在 Editor 中执行 Python 入口，打开三个 Blueprint 确认全屏比例、槽位安全区、数量右下固定、网格为空；随后在 PIE 中验证现有背包刷新、使用与同背包拖拽交换链路。

## 范围排除

- 不修改 `UInventoryComponent`、`FItemStack`、堆叠、冷却、使用或交换规则。
- 不修改 `WBP_HUD`、`UGameHUDWidget`、Quest、任务日志、对话或角色属性 UI。
- 不编写底部按钮功能、分类、筛选、搜索、详情展示或 Tooltip 新契约。

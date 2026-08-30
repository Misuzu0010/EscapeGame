# 角色属性面板（Character Attributes Menu）UI 设计

日期：2026-07-28  
状态：已确认设计；尚未创建 WBP、尚未修改 C++、尚未进行 UE 验证。

## 1. 目标与范围

新增一个独立的全屏角色属性菜单，视觉参考 `attri_kit.png` 的上半部分。它不是常驻战斗 HUD，也不嵌入既有背包菜单。

本菜单在未来承担以下展示职责：

- 中央显示一张 2D 像素风角色肖像；本期仅预留位置，不指定 Brush。
- 以环形固定布局显示 11 个可点击的装备槽位。
- 在右侧显示五项人物属性：暴击率、暴击伤害、生命、攻击、防御。
- 生命值在接入后显示 `CurrentHealth / MaxHealth`，例如 `80 / 100`。

本设计不包含：装备穿脱、属性计算、稀有度规则、任务详情菜单实现、肖像资源制作、C++/蓝图代码、输入配置、编译、PIE 或 UE 内人工验证。

## 2. 当前项目依据与约束

已有 UI：

- `UGameHUDWidget` 是常驻 HUD，已显示生命、耐力和快捷栏。
- `UInventoryMenuWidget` 是独立的交互式背包菜单。
- `UQuestTrackerWidget` 是常驻 HUD 的任务追踪条，不是全屏 `QuestMenu`。
- `UDialogueWidget` 是交互式对话界面。

已有数据：

- `UAttributeComponent` 当前只有 `CurrentHealth`、`MaxHealth` 与 `OnHealthChanged`。
- `USprintComponent` 有当前/最大耐力与 `OnStaminaChanged`，但本面板不显示耐力。
- 项目尚不存在装备槽运行时状态、稀有度、攻击、暴击率、暴击伤害或防御的数据来源。

因此，WBP 只显示当前人物已有的属性字段；不从背包、武器定义或其他对象自行推导属性，也不自行计算任何数值。当前不存在字段的属性行先显示占位值 `—`。

## 3. 菜单关系与唯一交互状态

未来由 `AEscapeGamePlayerController` 持有唯一的交互菜单状态。概念状态集合为：

```text
None
Dialogue
QuestMenu
Inventory
CharacterAttributes
```

规则：

1. 任意时刻只能有一个上述交互界面。
2. `QuestMenu`、`Inventory`、`CharacterAttributes` 之间切换时，先关闭当前菜单，再打开目标菜单。
3. `Dialogue` 优先级最高。对话开始时关闭其他交互菜单；对话激活期间拒绝打开任务、背包或属性菜单。
4. `UQuestTrackerWidget` 是非交互 HUD 信息，不进入此状态集合，可继续与 HUD 共存。
5. 只有 PlayerController 可以创建、显示、关闭交互菜单并切换输入模式。任何 WBP 不得直接 `AddToViewport`、设置鼠标状态或修改 `GameAndUI` / `GameOnly`。

角色输入以后只发送“请求切换角色属性菜单”。Controller 负责互斥检查、创建实例、显示鼠标、锁定/恢复移动与视角输入。具体 Input Action 名称暂定为 `IA_CharacterAttributes`，按键不在本设计中固定。

## 4. WBP 层级与布局

主 WBP 名称：`WBP_CharacterAttributesMenu`。

使用与 `T_stella_attributes` 完全一致的固定 `1536×1079` 设计画布配合 `ScaleBox` 等比缩放，保持参考图的环形装备布局；画布外区域由暗化层承接。不能为了填满 16:9、超宽屏或其他比例而拉伸主视觉。

```text
WBP_CharacterAttributesMenu
└─ Canvas_Root
   ├─ Border_Dimmer
   └─ ScaleBox_MenuScale
      └─ Canvas_DesignLayout
         ├─ Image_MenuBackground
         ├─ Canvas_EquipmentArea
         │  ├─ Image_CentralOrnament
         │  ├─ Image_CharacterPortrait
         │  ├─ WBP_EquipmentSlot Slot_Helmet
         │  ├─ WBP_EquipmentSlot Slot_MainWeapon
         │  ├─ WBP_EquipmentSlot Slot_Chest
         │  ├─ WBP_EquipmentSlot Slot_Gloves
         │  ├─ WBP_EquipmentSlot Slot_Legs
         │  ├─ WBP_EquipmentSlot Slot_Offhand
         │  ├─ WBP_EquipmentSlot Slot_Amulet
         │  ├─ WBP_EquipmentSlot Slot_RelicBelt
         │  ├─ WBP_EquipmentSlot Slot_Boots
         │  ├─ WBP_EquipmentSlot Slot_RingLeft
         │  └─ WBP_EquipmentSlot Slot_RingRight
         ├─ Canvas_AttributeArea
         │  ├─ WBP_AttributeRow Row_CriticalRate
         │  ├─ WBP_AttributeRow Row_CriticalDamage
         │  ├─ WBP_AttributeRow Row_Health
         │  ├─ WBP_AttributeRow Row_Attack
         │  └─ WBP_AttributeRow Row_Defense
         ├─ Panel_Identity
         └─ Button_Close
```

布局约定：

- `Canvas_EquipmentArea` 占左侧和中央区域。肖像在中心，11 个槽位按参考图分布于左右、上方和底部环形位置。
- `Canvas_AttributeArea` 固定在右侧羊皮纸面板上。它严格保留五行，且不增加耐力行。
- `Panel_Identity` 为名字/等级等未来信息预留装饰位置；本期不填入虚构数据。
- `Button_Close` 固定在右上角。

## 5. 复用子控件

### 5.1 WBP_EquipmentSlot

所有 11 个固定位置复用同一个 `WBP_EquipmentSlot`。它们由主 WBP 手工定位，不能用动态网格替代，因为参考图是非规则的环形布局。

```text
WBP_EquipmentSlot
└─ SizeBox_Slot
   └─ Button_Slot
      └─ Overlay_SlotContent
         ├─ Image_RarityFrame
         ├─ Image_SlotTypePlaceholder
         ├─ Image_ItemIcon
         └─ Image_SelectionHighlight
```

- `Button_Slot` 本期存在但不绑定装备、卸下或 Tooltip 事件。
- `Image_SlotTypePlaceholder` 显示部位类别图；`Image_ItemIcon` 初始为 `Collapsed`。
- `Image_RarityFrame` 初始使用 Common 外框；未来装备数据接入后按稀有度切换。
- `Image_SelectionHighlight` 初始为 `Collapsed`，为键盘/鼠标选中状态预留。

### 5.2 WBP_AttributeRow

```text
WBP_AttributeRow
└─ Overlay_AttributeRow
   ├─ Image_RowSkin
   ├─ Text_AttributeName
   └─ Text_AttributeValue
```

- 行底图负责图标、边框和装饰。
- `Text_AttributeName` 为固定属性名称。
- `Text_AttributeValue` 在没有对应人物字段前显示 `—`；生命行的未来格式为 `CurrentHealth / MaxHealth`。
- 不使用 Tick 轮询。生命行以后只监听 `UAttributeComponent::OnHealthChanged` 刷新。

## 6. 资源分配

| 资源 | WBP 使用位置 | 本期用途 |
|---|---|---|
| `T_stella_attributes` | `Image_MenuBackground` | 已确认的完整根底图。它的透明镂空区域容纳 11 个装备位、右侧属性面板、关闭按钮和身份面板；以原始 `1536×1079` 显示。 |
| `T_attribute_panel_00001_` | 右侧 `Canvas_AttributePanelChrome` | 羊皮纸面板的外框与非属性行区域。Builder 以 UV 裁切方式绘制，五个属性行的像素区域不再由此底图绘制。 |
| `T_equipment_slot_helmet_00001_` | `Slot_Helmet.Image_SlotTypePlaceholder` | 头盔空槽。 |
| `T_equipment_slot_main_weapon_00001_` | `Slot_MainWeapon.Image_SlotTypePlaceholder` | 主武器空槽。 |
| `T_equipment_slot_chest_00001_` | `Slot_Chest.Image_SlotTypePlaceholder` | 胸甲空槽。 |
| `T_equipment_slot_gloves_00001_` | `Slot_Gloves.Image_SlotTypePlaceholder` | 手套空槽。 |
| `T_equipment_slot_legs_00001_` | `Slot_Legs.Image_SlotTypePlaceholder` | 腿甲空槽。 |
| `T_equipment_slot_offhand_00001_` | `Slot_Offhand.Image_SlotTypePlaceholder` | 副手空槽。 |
| `T_equipment_slot_amulet_00001_` | `Slot_Amulet.Image_SlotTypePlaceholder` | 护符空槽。 |
| `T_equipment_slot_relic_belt_00001_` | `Slot_RelicBelt.Image_SlotTypePlaceholder` | 遗物腰带空槽。 |
| `T_equipment_slot_boots_00001_` | `Slot_Boots.Image_SlotTypePlaceholder` | 靴子空槽。 |
| `T_equipment_slot_ring_left_00001_` | `Slot_RingLeft.Image_SlotTypePlaceholder` | 左戒指空槽。 |
| `T_equipment_slot_ring_right_00001_` | `Slot_RingRight.Image_SlotTypePlaceholder` | 右戒指空槽。 |
| `T_rarity_common_00001_` | 每个 `Image_RarityFrame` | 默认外框。 |
| `T_rarity_uncommon/rare/epic/legendary_00001_` | 每个 `Image_RarityFrame` | 未来稀有度替换，当前不接数据。 |
| `T_attribute_row_critical_rate_00001_` | `Row_CriticalRate.Image_RowSkin` | 暴击率行；对应原面板的已拆出区域。 |
| `T_attribute_row_critical_damage_00001_` | `Row_CriticalDamage.Image_RowSkin` | 暴击伤害行。 |
| `T_attribute_row_health_00001_` | `Row_Health.Image_RowSkin` | 生命行。 |
| `T_attribute_row_attack_00001_` | `Row_Attack.Image_RowSkin` | 攻击行。 |
| `T_attribute_row_defense_00001_` | `Row_Defense.Image_RowSkin` | 防御行。 |
| `T_close_button_00001_` | `Button_Close` 内的 `Image_CloseIcon` | 关闭按钮视觉。 |
| 后续像素肖像贴图 | `Image_CharacterPortrait` | 当前不配置 Brush。 |

## 7. 人物属性与装备数据边界

WBP 的职责仅是显示当前人物字段：

- 生命：未来从 `UAttributeComponent` 读取 `CurrentHealth` 和 `MaxHealth`，并监听 `OnHealthChanged`。
- 攻击、暴击率、暴击伤害、防御：现阶段没有人物字段，先显示 `—`。以后由人物属性业务层提供字段后，WBP 只显示该字段的最终值。
- 耐力：即使已有 `USprintComponent` 数据，也明确不在本面板显示。
- 装备槽：本期只显示静态部位占位图。WBP 不读取 `InventoryComponent`、不读取 `CurrentWeaponDefinition`、不负责装备穿脱。

未来若增加装备系统或新的属性组件，应由业务层决定数值、装备状态、稀有度和存档；UI 只接收已确定的字段与刷新通知。属性计算和装备逻辑属于非胶水业务代码，不在本设计中实现。

## 8. 功能状态与后续验收

静态布局完成后，仍不能称为功能完成。下列内容必须在后续独立切片接入：

- `Button_Close` 的关闭请求与 Controller 处理。
- 装备槽点击事件、Tooltip、穿戴/卸下逻辑。
- 独立输入请求与 Controller 菜单状态机。
- 生命的实时绑定，以及未来四项人物属性字段的绑定。
- 像素肖像资源的 Brush 配置。
- 装备图标、稀有度边框和选中状态的实时更新。

开发者后续在 UE 中手动验证：

1. 16:9、16:10 和超宽屏下菜单等比缩放，关键槽位不被裁切。
2. 11 个槽位、5 条属性行与关闭按钮对齐视觉参考。
3. 无肖像、无装备、缺失攻击等字段时显示安全占位，不显示伪数据。
4. `Dialogue`、`QuestMenu`、`Inventory`、`CharacterAttributes` 任意时刻只有一个交互界面；`QuestTrackerWidget` 保持为可共存的 HUD。
5. 菜单关闭后鼠标、移动与视角输入正确恢复。

### 8.1 静态 WBP 的生成方式

静态 WBP 不手工搭建，改由项目 Runtime 模块中仅在 Editor 构建可用的 UI 装配工具重建：

- `UCharacterEquipmentSlotWidget`：`WBP_EquipmentSlot` 的原生父类，只在 `NativePreConstruct` 将静态空槽/稀有度 Brush 写入已绑定的 Image，不读取人物或背包。
- `UCharacterAttributeRowWidget`：`WBP_AttributeRow` 的原生父类，只在 `NativePreConstruct` 写入行底图和预览文本，不读取人物属性。
- `UCharacterAttributesWidgetBuilderLibrary`：创建或重建三份 WBP 的 WidgetTree，配置控件名称、原始底图坐标、静态贴图及默认占位状态；右侧面板以 UV 裁切的外框/羊皮纸区域和五个属性子控件拼合。
- `Content/Python/create_character_attributes_widgets.py`：UE Python 一键入口，只调用 Builder；它不直接操作 WidgetTree。

已保留既有 Builder API 契约测试；开发者本轮明确要求不再新增或执行后续 Automation Test。运行 Builder、编译项目、重启 UE、执行 Python 和 Designer 人工检查均由开发者完成。

## 9. 本轮变更记录

- 新增本设计文档。
- 已确认以 Editor-only C++ Builder 和 UE Python 入口重建静态 WBP；尚未写入该工具或任何 WBP。
- 未创建或修改 WBP。
- 未修改 C++、蓝图、资产、输入或项目配置。
- 未执行编译、启动 UE、PIE 或测试。
- 未提交 Git。
- 已确认使用 `T_stella_attributes` 作为根底图，并以其原始 `1536×1079` 尺寸装配。`T_attribute_panel_00001_` 的五条属性行由对应的五个子控件替换，而非与完整面板重复叠加。

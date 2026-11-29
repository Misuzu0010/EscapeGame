# WBP 原生父类占位设计

## 目标

为当前缺少专用 C++ 父类的 WBP 提供最小原生占位，使后续逻辑能够在独立类型中实现，同时保持现有蓝图资产和自动装配脚本不变。

## 审计结论

以下 WBP 已有专用原生父类，本轮不重复创建：

- `WBP_QuestObjectiveRow` -> `UQuestObjectiveRowWidget`
- `WBP_QuestTracker` -> `UQuestTrackerWidget`
- `WBP_InventoryMenu` -> `UInventoryMenuWidget`
- `WBP_InventorySlot` -> `UInventorySlotWidget`
- `WBP_ItemToolTip` -> `UItemToolTipWidget`
- `WBP_HotBar` -> `UInventoryHotbarWidget`
- `WBP_InventoryHotbar` -> `UInventoryHotbarWidget`
- `WBP_HUD` -> `UGameHUDWidget`
- `WBP_Dialogue` -> `UDialogueWidget`
- `WBP_DialogueOption` -> `UDialogueOptionWidget`
- `WBP_AttributeRow` -> `UCharacterAttributeRowWidget`
- `WBP_EquipmentSlot` -> `UCharacterEquipmentSlotWidget`

以下 WBP 缺少专用原生父类：

- `WBP_CharacterAttributesMenu` 当前父类为 `UUserWidget`。
- `WBP_QuestJournal` 当前父类为 `UUserWidget`。
- `WBP_QuestListRow` 由 QuestJournal 装配脚本规划生成，当前尚无资产和专用原生父类。

## 方案

新增三个彼此独立的运行时类：

- `UCharacterAttributesMenuWidget`，位于 `EditorTools/`，与现有属性界面子控件类放在一起。
- `UQuestJournalWidget`，位于 `UI/`。
- `UQuestListRowWidget`，位于 `UI/`。

三个类均直接继承 `UUserWidget`，仅包含 `UCLASS()`、模块导出宏和 `GENERATED_BODY()`。对应 `.cpp` 只包含自己的头文件，不声明控件绑定、生命周期函数、事件或业务接口。

## 资产与脚本边界

- 不修改任何 `.uasset`。
- 不修改 Character Attributes 或 QuestJournal Builder 的父类参数。
- 用户后续在 Unreal Editor 中手动执行 Reparent。
- 手动 Reparent 后若再次运行仍要求 `UUserWidget` 的 Builder，Builder 可能因父类不匹配而拒绝重建；届时应单独更新 Builder 契约，而不是在本轮隐式修改。

## 验证

新增静态契约测试，检查三个头文件和 `.cpp` 存在，类名、继承关系、模块导出宏及 `generated.h` 约定正确。先运行测试确认因文件缺失而失败，再创建最小类并确认测试通过。

按项目约束，本轮不调用 Unreal Build Tool、Unreal Editor 编译或 Live Coding。

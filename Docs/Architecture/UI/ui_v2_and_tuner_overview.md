# UI v2《星月断章》、编辑器 Builder 与 `F6` 实时调优台架构

整理日期：2026-12-11。

本文汇总 EscapeGame 运行时 UI 编排体系、《星月断章》UI v2（5 套界面 / 14 份规范 WBP）与 `EscapeGameEditor` 确定性构建器管线，以及非 Shipping 原生 Slate 通用实时参数调优台（`F6`）和只读战斗调试 HUD 的职责分工。

[返回架构索引](../README.md) · [美术与素材规范](../../Designs/UI/2026-11-30-astral-elden-ui-style-guide.md) · [UI v2 拼装日志](../../DevelopmentLogs/2026-12-07-ui-v2-astral-elden-assembly.md) · [F6 实时调优台日志](../../DevelopmentLogs/2026-12-07-camera-anticlip-and-runtime-property-tuner.md)

## 1. 视觉令牌单一真源与素材管线

- **规范与令牌**：美术视觉定调为“暖橄榄炭石底 × 氧化锡铜金属细轨 × 克制月雾灰青点睛”（八角「星月菱印」、25° 刀锋斜切三联条、不对称新月 Boss 血/架势双条），全部色板、字号与安全边距集中定义在 [design_tokens.json](../../../SourceArt/UI_v2/design_tokens.json) 与运行时/编辑器共用 C++ 头文件 [EscapeUIStyleTokens.h](../../../Source/EscapeGame/UI/EscapeUIStyleTokens.h)（内置精确 sRGB→Linear、`LuminousIvory`/`LuminousTeal`/`TitleGold` 高对比色与 2× 纹理 9-Slice 工厂）。
- **素材套件**：`114` 枚 2× 原生透明 PNG 已导入 `/Game/UI/UI_v2/`（配套 `SourceArt/UI_v2/PSD/` 下 5 份 1080p Photoshop 分层母版与 `Tools/Art/` 一键重出/双底质检脚本）。
- **UE 5.7 贴图与九宫格两项硬约束（2026-12-07 根治）**：
  1. 异步贴图编译完成前 `UTexture2D::GetSizeX()` 会返回 `32` 占位尺寸，导致归一化 `Margin > 1.0` 引发 UV 倒置。`EscapeUIStyleTokens.h` 与 `EscapeWidgetBlueprintBuilderUtils.cpp` 强制优先读取 `Texture->GetImportedSize()` 并钳制 `Margin ∈ [0.0, 0.49]`（由 `EscapeGame.Editor` 自动化测试守护）；
  2. UE 5.7 Slate `ElementBatcher::AddBoxElements` 计算九宫格护角尺寸时直接乘以 GPU 物理纹理尺寸，会使 2× 纹理护角翻倍变粗。所有 2× 装饰底图统一经 `MakeNineSlice2xBox` 包入 `UScaleBox(UserSpecified, 0.5f)` → `USizeBox(LogicalSize * 2.0f)`（保留原控件名兼容 `BindWidgetOptional`），兼得视网膜超采样锐度与精确 1× 纤细护角。

## 2. 控制器级 UI 编排与 ZOrder 协议

文件：[EscapeGamePlayerController.h](../../../Source/EscapeGame/Character/EscapeGamePlayerController.h)、[EscapeGamePlayerController.cpp](../../../Source/EscapeGame/Character/EscapeGamePlayerController.cpp)

```text
AEscapeGamePlayerController（本地玩家唯一 UI 协调者）
  ├─ EscapeUIZOrder 统一层级协议
  │    MainHUD = 0  <  GameplayMenu = 20  <  Dialogue = 30  <  DebugHUD = 100  <  PropertyTuner = 110
  ├─ 唯一主 HUD 生命周期（EnsureHUDForPawn）：支持换 Pawn 重绑，任意全屏菜单或对话打开时自动 Collapsed，关闭后恢复 SelfHitTestInvisible
  ├─ 三大探索菜单互斥零闪屏切换（I 行囊背包 / O 角色属性 / J 任务日志）
  │    · 战斗动作/硬控期间门禁禁开；入战或受击按策略自动关闭模态菜单并中断非强制对话
  │    · 通过解耦关闭/切换委托（如 QuestJournalWidget::OnCloseRequested、InventoryMenuWidget::OnRequestToggle*）通信，控件零硬耦合控制器
  └─ 输入接管与恢复：开启时清理按住键位与 ActionRequestComponent 缓冲；退出非锁定对话光标时刷新控制器按键状态
```

## 3. 五套界面（14 份规范 WBP）与构建器矩阵

所有 UMG 构建器均已收敛至独立编辑器模块 `Source/EscapeGameEditor/`，复用共享基座 [EscapeWidgetBlueprintBuilderUtils.h](../../../Source/EscapeGameEditor/Private/EscapeWidgetBlueprintBuilderUtils.h)（含 `MakeNineSlice2xBox` 与跨页水平严格零位移的 `1640×920` `BuildUnifiedMenuHeader`），由 `UGameHUDWidgetBuilderLibrary::BuildAllEscapeUIv2Widgets` 按依赖顺序一键确定性重建并落盘全部 6 组 14 份 WBP：

| UI 系统 | 规范 WBP 资产路径（共 14 份） | 编辑器构建器 | 运行时核心接线与亮点 |
| --- | --- | --- | --- |
| **战斗 HUD** | `/Game/UI/Inventory/WBP_HUD`<br>`/Game/UI/Inventory/WBP_HotBar` | [GameHUDWidgetBuilderLibrary.h](../../../Source/EscapeGameEditor/Public/GameHUDWidgetBuilderLibrary.h)<br>[InventoryWidgetBuilderLibrary.h](../../../Source/EscapeGameEditor/Public/InventoryWidgetBuilderLibrary.h) | [GameHUDWidget.h](../../../Source/EscapeGame/UI/GameHUDWidget.h)：血/耐/架势三联条 + 扣血延迟残影条、低频附近 Boss 自动探测与 Boss 血/架势双条、顶部罗盘方位刷新、底部 5 格快捷栏（`1..5`）、右上角一体化暗烟任务追踪卡、底部居中 `[E]` 交互提示；[CombatLockMarkerWidget.h](../../../Source/EscapeGame/UI/CombatLockMarkerWidget.h) 切换常规微星环 / 可处决古金八芒星 |
| **行囊背包** | `/Game/UI/Inventory/WBP_ItemToolTip`<br>`/Game/UI/Inventory/WBP_InventorySlot`<br>`/Game/UI/Inventory/WBP_InventoryMenu` | [InventoryWidgetBuilderLibrary.h](../../../Source/EscapeGameEditor/Public/InventoryWidgetBuilderLibrary.h) | `6×5 = 30` 格 `96×96` 对称网格、`UInventorySlotWidgetPool` 复用、`FInventoryFilterState` 纯 C++ 视图模型、可装备物品自动切换“装备物品”按钮并展示槽位/稀有度/`+属性`摘要 |
| **角色属性与 11 槽装备** | `/Game/UI/Attributes/WBP_EquipmentSlot`<br>`/Game/UI/Attributes/WBP_AttributeRow`<br>`/Game/UI/Attributes/WBP_CharacterAttributesMenu` | [CharacterAttributesWidgetBuilderLibrary.h](../../../Source/EscapeGameEditor/Public/CharacterAttributesWidgetBuilderLibrary.h) | [CharacterAttributesMenuWidget.h](../../../Source/EscapeGame/UI/CharacterAttributesMenuWidget.h)：通透尤诺立绘与星盘光环（空白立绘自动折叠）、11 枚 `86×86` 装备槽（经 `UEquipmentComponent` 展示图标/稀有度边框/悬浮说明，左/右键直接卸下）、`ComputeCombatPower()` 战力铭牌与实时 GAS 属性行 |
| **任务追踪与日志** | `/Game/UI/Quest/QuestTrack/WBP_QuestObjectiveRow`<br>`/Game/UI/Quest/QuestTrack/WBP_QuestTracker`<br>`/Game/UI/Quest/QuestJournal/WBP_QuestRow`<br>`/Game/UI/Quest/QuestJournal/WBP_QuestJournal` | [QuestTrackerWidgetBuilderLibrary.h](../../../Source/EscapeGameEditor/Public/QuestTrackerWidgetBuilderLibrary.h)<br>[QuestJournalWidgetBuilderLibrary.h](../../../Source/EscapeGameEditor/Public/QuestJournalWidgetBuilderLibrary.h) | `Collapsed` 关闭保缓存 + Dirty 刷新 + `QuestRows`/`ObjectiveRowPool` 对象池；`QuestTrackerWidget` 无损兼容 HUD 紧包暗烟卡与 Journal 右栏宽裕预览两种模式 |
| **叙事对话** | `/Game/UI/Dialogue/WBP_DialogueOption`<br>`/Game/UI/Dialogue/WBP_Dialogue` | [DialogueWidgetBuilderLibrary.h](../../../Source/EscapeGameEditor/Public/DialogueWidgetBuilderLibrary.h) | `OptionWidgetPool` 对象池、`GetDisplayOptions()` 灰显与 `FailureHint`、`Button_History` 滚动历史浮层；无立绘时自动折叠 `Overlay_Portrait` 并对称左扩正文、正文包入 `ClipToBounds` 的 `ScrollBox_SpeakerContext`、全屏透明左键承接层防点对白误挥刀 |

## 4. 非 Shipping `F6` 实时参数调优台与只读调试 HUD

项目内提供两套零 WBP 依赖的原生 Slate 开发辅助面板（Shipping 版本自动禁用）：

### 4.1 通用实时参数调优台（`F6` / `TogglePropertyTuner`，`ZOrder = 110`）
文件：[RuntimePropertyTunerModel.h](../../../Source/EscapeGame/UI/RuntimePropertyTunerModel.h)、[RuntimePropertyTunerWidget.h](../../../Source/EscapeGame/UI/RuntimePropertyTunerWidget.h)

- **MVC 分离**：纯反射模型后端（`TFieldIterator<FProperty>` + GC 安全属性名链，支持基础类型与递归 `USTRUCT`、原始值快照、单项/全量恢复、差异剪贴板导出及 `#if WITH_EDITOR` 同步回写蓝图 CDO / DataAsset，带 `!PkgName.StartsWith("/Script/")` 防护）与原生 Slate 毛玻璃悬浮窗（`SBackgroundBlur`，默认不锁底层角色移动与镜头，可一键切换 `可操作角色 / 输入已锁`）。
- **严格四层稳定排序（`ERuntimeTunerPropertyTier`）**：
  1. `ProjectCustom`（✦ 核心自研参数区，默认展开、永远置顶，匹配 `/Script/EscapeGame` 或 `/Game/`）；
  2. `CombatStats`（♥ 战斗数值区 · GAS，默认展开）：自动发现玩家、锁定敌人与 Boss 的 `UEscapeAttributeSet`，经 `IsASCReadyForAttributeSet()` 守卫走 `ASC->SetNumericAttributeBase` 实时修改 10 维属性（存在装备/Buff 加成时并排展示 `实 XX.X` 胶囊），顶部内置 **5 项战斗快捷测试按钮**（`♥ 满血满耐`、`⚡ 一键破架势`、`½ 半血转阶段`、`☠ 1 HP 残血`、`↺ 恢复满架势`）；
  3. `EngineCore`（⚙ 引擎基座核心参数，分组可折叠，面向 `USpringArmComponent`/`UCameraComponent`/`UCharacterMovementComponent` 等建立精选白名单）；
  4. `EngineExtended`（⚙ 引擎基座进阶参数，默认隐藏，按需手动展开）。
- 另内置 4 事件战斗镜头震动试播条、对象下钻导航栈与侧栏快捷工作台（`★ 摄像机全集`、`♥ 玩家数值与战斗`、`锁 / BOSS 敌人数值与 AI`）。

### 4.2 玩家战斗只读调试 HUD（`ToggleCombatDebugHUD`，`ZOrder = 100`）
文件：[CombatPlayerDebugWidget.h](../../../Source/EscapeGame/Combat/Debug/CombatPlayerDebugWidget.h)
- 以 10Hz 只读展示当前 Pawn 的 GAS 10 维属性、Arbiter 主态、`ReactionProfile` 摘要、当前 Montage 与最近 3 条 `ASC::OnDamageReactionSelected` 受击选择记录，绝不回写战斗数值；使用与排查步骤见 [玩家战斗调试 HUD 指南](../../Reference/Guides/combat_player_debug_hud.md)。

## 5. 验证边界

- **自动化回归**：`EscapeGame.UI`（`8/8`，含 `RuntimePropertyTunerReflection`、`RuntimePropertyTunerGASAndTiering`）与 `EscapeGame.Editor`（`12/12`，含 6 组 UI v2 Builder 与 9-Slice 守护断言）均纳入 `-NullRHI` **`109/109` 全部通过**。
- **PIE 视觉终审**：5 套 UI v2 界面（战斗 HUD、行囊背包、角色属性、任务日志、叙事对话）在 `BattleScene` 经两轮实机截图审查达成 **`5/5 PASS`**；`2026-12-11` 重建的 `WBP_Dialogue` 经用户多轮 `L_AltusPlateau` PIE 实机验收通过。
- **待补充项**：轻量化 UI 渲染动效（扫光/淡入淡出）与商人马洛商店界面留待阶段 C。

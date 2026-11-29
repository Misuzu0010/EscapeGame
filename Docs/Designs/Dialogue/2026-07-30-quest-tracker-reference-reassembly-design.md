# Quest Tracker Reference 严格重装配设计

**状态：** 2026-07-30 已确认布局方向，等待开发者复核本书面契约。

## 1. 目标

重做 `WBP_QuestTracker`，以
`E:/Data/GameArtData/stella_quest_components_v1/reference/assembled_right_tracker.png`
作为唯一视觉母版。

Widget 的内部设计空间固定为 `496×934`。游戏内显示尺寸固定为 `248×467`，即母版的
`0.5` 倍。缩放只能在最外层统一执行，禁止分别缩放后重新排版内部组件。

## 2. 职责边界

本任务属于 UI 装配胶水代码与 Editor Builder：

- `EscapeGameEditor` Builder 创建和重建 Widget Blueprint。
- `WBP_QuestTracker` 负责母版组件的层级、坐标、尺寸与文字容器。
- `WBP_QuestObjectiveRow` 是运行时动态目标行模板。
- `UQuestTrackerWidget` 继续读取现有只读显示数据并动态创建目标行。

本任务不修改任务状态、追踪规则、任务查询、进度推进或伤害等核心系统逻辑。

## 3. 两层尺寸模型

```text
SizeBox_QuestTrackerDisplay (248×467)
  ScaleBox_QuestTrackerDisplay (ScaleToFit)
    SizeBox_QuestTrackerMaster (496×934)
      CanvasPanel_QuestTrackerMaster
```

所有 reference 坐标都写在 `496×934` 母版 Canvas 中。`ScaleBox` 只负责把完整母版等比缩小
到 `248×467`，不裁切、不改变长宽比、不单独调整任何子控件。

## 4. 母版组件层级

```text
CanvasPanel_QuestTrackerMaster
  Image_TrackerRoot
  Image_Header
  Text_QuestTitle
  Text_QuestState
  Image_MainCard
  Text_QuestDescription
  ScrollBox_Objectives
    VerticalBox_ObjectiveList
  Image_Divider
  Image_FoldRow
```

层级顺序必须与 reference 一致：根外框在最底层，标题板、主任务卡、目标行、分隔线和底部
折叠行依次覆盖其上。每张组件纹理仍是独立 `UImage`，禁止把 reference 整张图直接当背景，
否则动态文字和目标列表无法交付。

## 5. 母版布局契约

首版按照 reference 中的实际可见区域建立以下 `496×934` 母版矩形：

| 控件 | X | Y | Width | Height | 说明 |
| --- | ---: | ---: | ---: | ---: | --- |
| `Image_TrackerRoot` | 0 | 0 | 496 | 934 | 完整竖向外框 |
| `Image_Header` | 8 | 0 | 480 | 210 | 顶部标题板与星盘装饰 |
| `Text_QuestTitle` | 72 | 84 | 352 | 30 | 居中任务标题 |
| `Text_QuestState` | 168 | 118 | 160 | 24 | 居中任务状态 |
| `Image_MainCard` | 20 | 228 | 456 | 290 | 主任务描述卡 |
| `Text_QuestDescription` | 45 | 260 | 406 | 220 | 描述文本安全区 |
| `ScrollBox_Objectives` | 26 | 526 | 444 | 240 | 最多同时显示三个目标行 |
| `Image_Divider` | 36 | 766 | 424 | 34 | 目标区与底部入口的分隔线 |
| `Image_FoldRow` | 27 | 814 | 442 | 69 | 底部详情／折叠入口视觉 |

这些数值是 Builder 与测试共同使用的固定契约。它们不会再乘 `0.5` 写入内部控件；整体缩放
只由外层 `ScaleBox` 完成。

## 6. 动态目标行

`WBP_QuestObjectiveRow` 的布局空间固定为 `444×80`：

- 目标行背景位于 `(0, 0)`，尺寸为 `444×64`。
- 文字和进度位于背景安全区内。
- 额外的 `16` 像素高度形成下一行前的垂直间隔。
- `VerticalBox_ObjectiveList` 仍为空；目标只能由
  `UQuestTrackerWidget::ApplyQuestDisplayData` 动态创建。

三行分别自然占据母版 `Y=526`、`606`、`686` 附近，与 reference 的三条目标行结构一致。
目标超过三条时由现有 `ScrollBox_Objectives` 滚动，禁止在 Builder 中预摆固定三条数据行。

## 7. 底部折叠行边界

本切片只装配 `side_quest_fold_row` 的视觉素材，不新增点击、展开、打开 Journal 或输入映射。
这些交互需要任务详情面板接口后再单独设计。Builder 不伪造当前不存在的任务系统行为。

## 8. 贴图与背景适配

首版保留原始 RGB 贴图，不抠透明、不重绘、不覆盖源素材。先通过统一母版缩放检查实际接缝。

若 UE 中仍出现深蓝底色不一致，后续独立切片采用非破坏方案：

- 纹理使用 UI 纹理组、`sRGB` 和无 MipMap 配置，避免缩小后颜色漂移。
- 必要时使用 `User Interface` 材质只校正暗色背景范围。
- 不对金色边框、蓝色高亮、阴影和辉光做色键透明。

本次 Builder 不自动修改 Texture 资产设置，避免在尚未确认接缝来源前改变美术资产。

## 9. Builder 验证契约

Editor Automation Test 只验证生成结构，不启动 PIE：

- 外层根尺寸为 `248×467`。
- 内部母版尺寸为 `496×934`。
- 存在 `ScaleBox_QuestTrackerDisplay`，并保持比例缩放。
- 所有母版组件使用本设计中的固定坐标与尺寸。
- 四个运行时绑定控件仍为变量：`Text_QuestTitle`、`Text_QuestState`、
  `Text_QuestDescription`、`VerticalBox_ObjectiveList`。
- `VerticalBox_ObjectiveList` 初始没有固定目标行。
- `QuestObjectiveRowClass` 指向生成的 `WBP_QuestObjectiveRow`。
- 目标行模板根尺寸为 `444×80`，背景尺寸为 `444×64`。

最终视觉效果由开发者在 UMG Designer 中与 reference 并排检查；Agent 不编译、不运行测试、
不启动 PIE。

## 10. 停止线

本切片只重做 `WBP_QuestTracker` 与 `WBP_QuestObjectiveRow` 的 Editor Builder、入口脚本说明和
对应结构测试。它不修改 HUD 根资产、不加入 J 键、不实现任务详情交互，也不处理背包 UI。

# Dialogue UI 设计方案

日期：2026-07-28  
状态：已确认；装配工具源码已写入，WBP 尚未在 UE 中重建或验证  
范围：仅 UMG 的 WBP 层级、布局、资源使用、控件命名与未来数据接入边界。

## 1. 已确认的目标与边界

- 主界面为现有 `WBP_Dialogue`，不新建、替换或实现任何 WBP。
- 对话开启后继续显示当前实时 3D 场景；参考图中的城堡海岸是构图与视觉风格参考，不是对话 UI 的全屏背景图。
- 以 PC 16:9 为主目标，使用锚点和 Safe Zone 适配相邻比例。
- 维持现有 C++ `BindWidget` 名称：`OptionsBox`、`SpeakerNameTextBlock`、`SpeakerContextTextBlock`。
- 对话布局：左下头像，中部名称铭牌，底部正文，右侧选项列表；选项可见最多三条，溢出滚动。
- 文字显示结束后才显示选项；未来 Enter 仅用于补全当前句的打字机显示。
- 历史记录是独立弹窗，仅显示说话人名称与对白文本。
- 点击跳过先显示“确认跳过当前对话？”；默认焦点为“继续对话”。
- 本设计不创建 WBP、不修改 C++、不导入资源、不运行 UE、PIE、编译或测试。

## 2. 主界面方案

采用“现有 `WBP_Dialogue` 直接装配”的方案。它与当前 `UDialogueWidget` 的三项绑定控件一致，避免为纯视觉布局额外增加一个中间 Widget。

```text
WBP_Dialogue
└─ SafeZone_Dialogue
   └─ ScaleBox_ReferenceCanvas
      └─ SizeBox_ReferenceCanvas (1920 x 1080)
         └─ CanvasPanel_Root
            ├─ Image_DialoguePanelBase
            ├─ Overlay_Portrait
            │  ├─ Image_PortraitFrame
            │  └─ Image_SpeakerPortrait
            ├─ Overlay_Nameplate
            │  ├─ Image_Nameplate
            │  └─ SpeakerNameTextBlock
            ├─ SizeBox_OptionsViewport
            │  └─ ScrollBox_Options
            │     └─ OptionsBox
            ├─ SpeakerContextTextBlock
            ├─ HorizontalBox_DialogueTools
            │  ├─ Button_History
            │  └─ Button_Skip
            ├─ Image_ContinueIndicator
            └─ Image_Divider
```

`CanvasPanel_Root` 全屏透明且不绘制背景，子控件继续接收鼠标或导航焦点。`ScaleBox_ReferenceCanvas` 将固定 `1920 x 1080` 参考画布整体缩放到可用区域，避免不同 16:9 分辨率只缩放位置而不缩放选项行。布局以参考图 `1536 x 2048` 为坐标模板，将各元素的 `X / 1536`、`Y / 2048`、`Width / 1536` 与 `Height / 2048` 映射到 16:9 画布，不再按横屏习惯重新编排。选项悬浮在正文框上方，头像与名称牌跨压正文框上缘；历史与跳过按钮位于选项列表下方，并跨压羊皮纸上缘。

### 2.1 参考图归一化坐标

| 元素 | X | Y | Width | Height |
| --- | ---: | ---: | ---: | ---: |
| 羊皮纸正文框 | 2.4% | 67.6% | 95.0% | 27.3% |
| 人物头像框 | 3.6% | 56.4% | 20.4% | 14.35% |
| 人物名称牌 | 26.6% | 63.4% | 20.2% | 3.5% |
| 三条选项整体 | 56.9% | 49.3% | 36.2% | 14.7% |
| 历史与跳过按钮整体 | 79.8% | 65.8% | 12.7% | 4.4% |

这些百分比直接作用于 16:9 根画布。所有框体贴图应使用九宫格或与目标槽位匹配的 Brush 绘制方式，避免边框因非等比目标槽位产生不可接受的形变。

### 2.2 区域布局

| 区域 | 位置与行为 |
| --- | --- |
| 底部面板 | 深蓝承托区覆盖下半部，羊皮纸框只覆盖下方正文区域。 |
| 头像 | 左下，跨压羊皮纸正文框上缘；头像本身裁进框内。 |
| 名称铭牌 | 头像右侧、羊皮纸框上方并跨压其上缘；显示当前 `SpeakerNameTextBlock`。 |
| 选项 | 右侧悬浮在羊皮纸正文框上方；外层固定三条选项高度，内部可滚动。 |
| 正文 | 羊皮纸正文区，位于头像右侧至右边距；长文本自动换行。 |
| 历史与跳过 | 选项列表下方、羊皮纸上边缘的右侧工具栏；不覆盖第三条选项或正文。 |
| 继续提示 | 正文右下；仅提示“本句显示结束”，不承担推进功能。 |

## 3. 资源映射

资源目录：`Content/UI/Dialogue/`。

| 用途 | 候选资源 |
| --- | --- |
| 羊皮纸对白框 | `T_DialogueUI_DialoguePanel` |
| 头像框 | `T_DialogueUI_PortraitFrame` |
| 名称牌 | `T_DialogueUI_Nameplate` |
| 选项按钮状态 | `T_DialogueUI_OptionVariant_01` 至 `04` |
| 历史、跳过、继续 | `T_DialogueUI_HistoryButton`、`T_DialogueUI_SkipButton`、`T_DialogueUI_ContinueIndicator` |
| 分隔与装饰 | `T_DialogueUI_CelestialDivider`、`T_DialogueUI_CornerOrnament_01` 至 `04` |

已核对原始 PNG：`T_dialogue_menu` 是不透明的整屏深蓝边框背景，因此首轮装配不使用它，避免遮挡实时 3D 场景；主对白框只使用 `T_DialogueUI_DialoguePanel`。该对白框自身已含四角装饰，首轮也不额外叠加独立 `T_DialogueUI_CornerOrnament_*`，避免重复装饰。四张选项变体依次作为 Normal、Hovered、Pressed、Disabled。

当前资源目录未发现专用字体资产。本轮不导入字体；后续使用项目中已有且能正确显示中文的 UI 字体，并保持正文、名称与选项的高对比度。

## 4. 选项 Widget

沿用现有 `WBP_DialogueOption` 与 `UDialogueOptionWidget`：

```text
WBP_DialogueOption
└─ SizeBox_OptionRow
   └─ OptionButton
      └─ Overlay_OptionContent
         └─ OptionTextBlock
```

- `OptionButton` 与 `OptionTextBlock` 保留现有绑定名。
- `OptionButton` 的 `FButtonStyle` 直接使用四张九宫格 Brush：`01` 为 Normal、`02` 为 Hovered、`03` 为 Pressed、`04` 为 Disabled，避免在 Button 内容层再叠一张背景导致状态图被遮住。
- 蓝色边框/辉光代表键盘、手柄或鼠标 Hover 的当前焦点。
- 选项文字允许换行，但单行 Widget 有最大高度；超过三条或产生溢出时由 `ScrollBox_Options` 滚动。
- `OptionsBox` 必须仍是现有 C++ 所需的 `VerticalBox`，由 `ScrollBox_Options` 包裹。
- 选项在打字机播放中为 `Collapsed`；文本完成后才展示并接收焦点。

## 5. 独立弹窗 Widget

以下为未来要创建的静态结构，本轮不创建资产。

```text
WBP_DialogueHistoryPopup
└─ CanvasPanel_HistoryModal
   ├─ Image_Dimmer
   └─ Image_HistoryPanel
      ├─ TextBlock_Title
      ├─ ScrollBox_History
      │  └─ VerticalBox_HistoryRows
      └─ Button_Close

WBP_DialogueHistoryRow
└─ VerticalBox
   ├─ TextBlock_SpeakerName
   └─ TextBlock_DialogueText

WBP_DialogueSkipConfirm
└─ CanvasPanel_ConfirmModal
   ├─ Image_Dimmer
   └─ Image_ConfirmPanel
      ├─ TextBlock_Prompt
      ├─ Button_ContinueDialogue
      └─ Button_ConfirmSkip
```

历史弹窗只列出“说话人名称 + 对白文本”，不显示选项、节点 ID 或调试信息。跳过确认框打开时，`Button_ContinueDialogue` 是默认焦点；确认按钮才执行结束对话。

## 6. 未来数据接入边界

### 6.1 可复用的现有接口

| 现有接口或状态 | UI 用途 |
| --- | --- |
| `OnConversationStarted` / `OnConversationEnded` | 创建显示与关闭对话 UI、恢复输入模式。 |
| `GetCurrentNode()` | 读取当前 `NodeID` 与 `SpeakerText`。 |
| `GetActiveParticipantComponent()` | 读取 `DisplayName` 与 `Portrait`。 |
| `GetAvailableOptions()` | 生成选项列表。 |
| `SelectOption(OptionID)` | 点击选项后提交选择并刷新。 |
| `ActiveSession.bCanSkip` | 控制跳过按钮的可见性与可用性。 |
| `EndConversation(...)` | 确认跳过后结束会话。 |

Widget 只通过这些公开入口取得展示数据；不得直接读取 `DialogueRuntimeMap`、`QuestRuntimeMap` 或 `GlobalFlagMap`。

### 6.2 未来 UI 装配逻辑

下列工作属于 UI 装配/展示胶水，当前仅定义边界，尚未实现：

- `UDialogueWidget` 接收当前参与者的软引用头像，先显示占位，再完成异步加载后更新 `Image_SpeakerPortrait`。
- 当前节点首次显示时，以 `NodeID` 去重，向本次会话的临时历史数组追加“显示名称 + 台词”。历史只保留至会话结束，不进入 `SaveGame`。
- 打字机驱动 `SpeakerContextTextBlock`；它完成时显示选项与继续提示。Enter 在未完成时直接展示完整文本。
- 历史与跳过按钮只开关各自弹窗；跳过确认前不得调用 `EndConversation`。
- 首个 UI 版本可将确认跳过映射为现有 `EndConversation(EInterruptReason::NormalEnd)`。如未来需要区分“自然结束”和“玩家跳过”的剧情或统计语义，应另行设计新的中断原因，而不是由 Widget 私自伪造状态。

### 6.3 明确尚不存在的功能接口

现有子系统没有 `AdvanceDialogue` 一类的推进当前台词接口。因此 `Image_ContinueIndicator` 在该接口被专门设计并接入前，只能是文本显示完成的视觉提示，不能声称具有推进对白的功能。

## 7. 实现完成的判定边界

仅完成静态 WBP 布局时，以下功能仍未完成：对话创建/关闭、头像加载、打字机、Enter 补全、选项延迟显示、滚动与导航焦点、历史会话记录、跳过确认与输入模式切换。它们全部需要后续的蓝图事件或 C++ UI 装配接入，并在 UE 中人工验证。

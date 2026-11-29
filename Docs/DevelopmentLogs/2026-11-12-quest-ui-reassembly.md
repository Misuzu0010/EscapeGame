# 2026-11-12 任务界面素材清理与重装

本次只改任务 UI 素材、Widget 资产和显示连接。任务状态、筛选、排序、追踪决策继续使用已有 C++ 实现；未修改 C++，未调用 C++ 构建，未启动 PIE 或运行自动化测试。

## 素材

- 清理 `/Game/UI/Quest` 下 47 张单体纹理，原位回导，保留资产路径和尺寸。图集、组装参考图未作为单体处理。
- 去除与外缘连通的底色，处理金边抗锯齿与边缘混色；保留面板内的深蓝底板。
- 对左上角饰单独选择外侧背景样本，避免四角中位数误把金边当背景；根目录和 QuestTrack 的两个副本均已修正。
- 使用 UI 纹理设置、RGBA、Clamp、NoMipmaps。图片处理仅在制作阶段执行。
- 源 PNG 和尺寸/透明像素清单：`SourceArt/UI/Quest/`、`manifest.json`。
- 双底色预览：`Saved/QuestUI/cleaned-materials.png`。

## 修改的控件

| 资产 | 改动 |
| --- | --- |
| `/Game/UI/Quest/QuestJournal/WBP_QuestJournal` | 全屏遮罩、1600×900 缩放母版、左右栏、列表滚动、关闭按钮与操作提示 |
| `/Game/UI/Quest/QuestJournal/WBP_QuestRow` | 标题/状态排版、选中高亮、标题省略、不显示无数据来源的距离 |
| `/Game/UI/Quest/QuestTrack/WBP_QuestTracker` | 496×840 缩放母版、标题/状态/描述/目标分区、长内容滚动、追踪按钮四态 |
| `/Game/UI/Quest/QuestTrack/WBP_QuestObjectiveRow` | 图文与进度对齐、说明换行、目标行按内容增高 |
| `/Game/UI/Inventory/WBP_HUD` | 追踪栏从固定 X 坐标改成右上角锚点，宽 300、高 508，距右 30、距上 72，ZOrder 5 |

Journal 保留原生绑定名称 `VerticalBox_QuestList`、`QuestTrackWidget`，Tracker 保留 `VerticalBox_ObjectiveList` 及标题、描述、状态、按钮绑定。动态行类已配置为上述对应资产。

任务选中事件 `BP_ApplySelectedState` 控制高亮图透明度。关闭按钮使用公开的 `HideQuestJournal`，随后恢复 GameOnly 输入、移动/视角输入和鼠标状态。未调用不可供蓝图调用的 `ToggleQuestJournalUI`。

根据用户截图再次修正了右下角：Journal 右栏改为位置 `(1040,112)`、大小 `(448,688)`，底部位于母版 Y=800，完整收在日志外框内。Tracker 按钮改为 `(30,734,436,60)`，与底框保留空间；目标区和分隔线同步调整，目标过多仍通过滚动查看。

## 验证与边界

- 五个修改过的 Widget 资产结构检查通过。
- 四个任务 Widget 蓝图编译诊断均为 0 错误、0 警告；最终布局微调后的 Journal、Tracker 也重新通过诊断。
- 当前编辑器会话中 `WBP_HUD` 仍有 6 个编译错误：原生 `GameHUDWidget.HotbarWidget`、`QuestTrackWidget` 引用旧 `HOTRELOAD_*` 类型，与现有控件生成类冲突。不能把结构检查通过理解为当前会话 HUD 编译通过。
- 原工程模块清单同时使用 `UnrealEditor-EscapeGame-2171.dll` 与 `UnrealEditor-EscapeGameEditor-0001.dll`；后者导入标准名 Runtime DLL，原工程直接冷加载出现重复原生类报错。证据：`Saved/QuestUI/cold-save.log`、`Saved/QuestUI/native-state.json`。
- 在 `Saved/QuestUI/ColdWorkspace` 中复制现有最新模块并统一为标准文件名，Content/Plugins 使用指向原工程的 junction，禁用桥接插件，只读冷加载六个相关 UI 包。最终退出码 0、0 错误、4 条环境警告，无 HOTRELOAD 类。原工程的 DLL、模块清单和用户编辑器进程均未修改。
- 冷加载只证明包和类能够加载，不能代替游戏运行验证。最终证据：`Saved/QuestUI/cold-load-final.log`、`Saved/QuestUI/Assembly/cold-save.json`。
- 当前运行中的 HUD 是否展示、按 J 开关、任务点击与追踪更新，尚未进行游戏内验证。应先处理工程已有的模块混装与热重载状态，再在正常编辑器会话中验收；本轮没有代替用户执行 C++ 构建。
- 设计器实际截图：`Saved/QuestUI/journal-designer-final.png`；裁切预览：`journal-layout-preview.png`、`alignment-after.png`。其中没有运行时生成的任务数据。

## 备份与工具

首次原始贴图备份：`Saved/QuestUI/Backups/20261112-173139/`。后续回导也分别备份，最近一次仅修正两张角饰。

控件装配前备份：`Saved/QuestUI/Assembly/Backup/Content/`。回滚时应先关闭持有这些资产的编辑器，再从对应备份恢复；不要在资产仍载入时直接替换磁盘文件。

工具入口（项目根目录运行，Node 使用本地已启动的 UE_MCP_Bridge）：

```text
python Tools/Art/clean_quest_alpha.py
node Tools/Editor/quest_ui_bridge.cjs Tools/Editor/reimport_quest_alpha.py
node Tools/Editor/assemble_quest_ui.cjs <阶段>
node Tools/Editor/connect_quest_ui.cjs <selected 或 close>
node Tools/Editor/finalize_quest_ui.cjs
node Tools/Editor/inspect_quest_compilation.cjs
```

清理脚本依赖最初导出的 `Saved/QuestUI/Before/assets.json` 和 TGA，请保留该目录，不要把已清理资产重新导出到原始输入目录。初次导出工具为 `Tools/Editor/inspect_quest_ui.py`。

装配阶段依次为 `backup / objective / tracker / row / journal / hud`；backup 拒绝覆盖已有备份。重装阶段会替换指定资产的 WidgetTree，使用前核对是否存在后续人工改动。连接工具只替换 `Saved/QuestUI/Assembly/*-nodes.json` 记录的本工具节点，保留其余事件图；请一并保留节点记录。图连接后执行 finalize 保存生成类和动态行配置。

本轮未提交 Git，未覆盖工程已有的战斗、敌人、动画和头文件修改。

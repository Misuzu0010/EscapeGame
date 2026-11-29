# 资源导入器递归导入：历史入口与契约导航

> 原计划日期：2026-07-26。原五项任务及 RED/GREEN 步骤已归档，不再作为当前实施清单。
> 迭代经过与证据边界见[项目技术演进：资源导入器](../../History/project_technical_evolution.md#resource-importer)。

当前创建、重建、控件绑定和使用方法，以[ResourceImporter EUW 使用与重建指南](../../Reference/Guides/resource_importer_euw_setup.md)为准。

## 从项目模块到插件

原计划将目录枚举、路径映射与目标路径记忆加入 `Source/EscapeGameEditor`，由后端独占资产导入与逐文件结果，EUW 只维护选择及提交设置，构建器负责 Designer 布局。
现行实现位于 `Plugins/ResourceImporter/Source/ResourceImporterEditor`；重建脚本已移到 `Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py`。
工具资产为 `/ResourceImporter/EditorTools/EUW_ResourceImporter`，用户资源的目标目录仍限定为合法 `/Game/...`。
插件化只迁走资源导入器；`EscapeGameEditor` 当前仍承载库存/任务 UI 构建器和属性面板定制，不能据此删除整个模块。

## 保留的行为契约

- 手动文件模式清空 `SourceRootDirectory`，直接使用目标根目录；文件夹模式递归收集当前类型的 PNG 或 FBX，并稳定排序。
- `BuildDestinationPathForSource` 保留相对父目录层级，逐段清洗目录名，拒绝来源根之外的文件与非法目标路径。
- 例如来源根 `E:/Art/Stella` 下的 `Panels/Main.png`，目标根 `/Game/UI/Stella`，类型前缀规则生成 `/Game/UI/Stella/Panels/T_Main`；同名时实际名称以结果为准。
- 文件清单与逐文件结果各最多显示 200 项；此限制只作用于文本显示，完整选择数组仍传给导入，后端结果数组不被截断。
- 目标路径使用 `GEditorPerProjectIni` 的 `ResourceImporter` section，分别保存 `UITextureDestinationPath`、`ItemStaticMeshDestinationPath`；非法输入不覆盖已有合法值。
- 切换类型先保存旧类型路径，再清空来源选择并加载新类型路径；提交路径、导入和关闭 EUW 时也保存合法路径。外部来源根不持久化。
- `CreateUniqueAssetName` 为同名资产生成唯一名称，`bReplaceExisting=false`；同名不是必然失败，不覆盖已有资产。
- 单文件失败允许其余文件继续；批次前置校验失败可没有逐文件结果，成功项记录实际资产名和对象路径。
- 文件清单/日志分别使用 `SelectedFilesContainer`（220）和 `ResultLogContainer`（240）；外层可滚动，避免大批文件挤走导入按钮。

## 原任务与验证边界

原任务依次是：Task 1 递归/映射/配置契约，Task 2 后端实现，Task 3 原生 EUW 接入，Task 4 稳定布局，Task 5 操作指南与手动验收。
原文仅安排用户编译、Automation 和真实导入验收，没有记录通过结果；未勾选步骤不等于今天仍待实现。
本轮只核对指南与现行源码，未运行 UE、编译、PIE 或 Automation；源码存在不能替代运行证据。
原 `EscapeGame.Editor.ResourceImport.*` 测试名属于旧模块计划；现行测试名及入口见使用指南。
重建已有 EUW 会替换 Designer WidgetTree，操作前应按现行指南备份资产或确认版本控制状态。

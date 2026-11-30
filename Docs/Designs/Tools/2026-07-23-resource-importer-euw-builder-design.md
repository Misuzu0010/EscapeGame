# 资源导入器 EUW 构建器设计

## 目标

通过 UE 编辑器菜单手动执行 Python 脚本时，可靠地重建 `/Game/EditorTools/EUW_ResourceImporter` 的 Designer 控件树，不再依赖 UE 5.7 未向 Python 暴露的 `WidgetTree` 属性。

## 原因

`EditorUtilityWidgetBlueprint.WidgetTree` 是 UE 5.7 的编辑器内部 C++ 字段，不是 Python 可读写的编辑属性。原 Python 脚本已成功创建蓝图资产，但在读取 `widget_tree` 时中断，因此生成空资产。

## 方案

在 `EscapeGame` 模块新增一个仅在编辑器环境执行的 C++ 构建器入口。该入口由 Python 调用，按以下顺序工作：

1. 若目标资产存在，替换其完整 `WidgetTree`；不存在时用 `UEditorUtilityWidgetBlueprintFactory` 创建新的 `EditorUtilityWidgetBlueprint`。
2. 原生访问新的 `WidgetTree`，创建根 `VerticalBox` 及资源类型、文件选择、目标目录、命名规则、自定义前缀、碰撞、导入与结果日志控件。
3. 将需要由蓝图图表绑定的控件标为变量，编译并保存资产。

Python 保留为用户入口，只负责调用 C++ 函数并将结果打印到 Output Log。不会导入资源、创建材质或更改导入器后端逻辑。

## 验证

用户编译并重启 Editor 后，通过 `Tools -> Execute Python Script` 执行脚本。成功标准是打开 `EUW_ResourceImporter` 后，Designer 层级中存在 Root 与各命名控件，且不是空白画布。

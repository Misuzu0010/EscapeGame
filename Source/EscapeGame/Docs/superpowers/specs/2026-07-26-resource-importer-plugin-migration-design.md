# ResourceImporter Editor Plugin 迁移设计

日期：2026-07-26

## 目标

将当前仅属于 EscapeGame 的 `EscapeGameEditor` 资源导入器模块迁移为可分发的项目 Editor Plugin。插件复制到任意 UE 5.7 项目的 `Plugins/ResourceImporter/` 后，应提供同样的资源导入 EUW、递归文件夹导入、路径记忆和 Automation Test，不再要求目标项目声明 `EscapeGameEditor` 模块。

当前 `EscapeGameEditor` 已由开发者重新编译成功；本迁移以该结果作为已验证基线。

## 命名与目录

插件标识统一为 `ResourceImporter`。UE 默认用插件标识作为 Content 挂载名，因此插件自身资产路径为已确认的：

```text
/ResourceImporter/EditorTools/EUW_ResourceImporter
```

目录结构：

```text
Plugins/ResourceImporter/
  ResourceImporter.uplugin
  Source/ResourceImporterEditor/
    ResourceImporterEditor.Build.cs
    Public/
    Private/
      Tests/
  Content/
    EditorTools/EUW_ResourceImporter.uasset
    Python/create_resource_importer_euw.py
  Docs/
```

`ResourceImporterEditor` 是 Editor-only C++ 模块；`ResourceImporter` 是插件名和 Content 挂载名。这样插件在项目 `Plugins/` 与引擎 `Engine/Plugins/Developer/` 中的路径语义保持一致。

## 模块迁移

以下资源导入器专属代码从 `Source/EscapeGameEditor/` 迁入插件：

- `ResourceImportToolLibrary`
- `ResourceImporterEditorWidget`
- `ResourceImporterWidgetBuilderLibrary`
- 两份 `ResourceImporter*Test.cpp`
- 模块实现与 `Build.cs`

迁移后 API 宏从 `ESCAPEGAMEEDITOR_API` 改为 `RESOURCEIMPORTEREDITOR_API`，模块实现改为：

```cpp
IMPLEMENT_MODULE(FDefaultModuleImpl, ResourceImporterEditor)
```

插件依赖保留当前实际使用的 `Core`、`CoreUObject`、`Engine`、`UMG`、`SlateCore`、`Blutility`、`AssetTools`、`DesktopPlatform`、`UnrealEd` 和 `UMGEditor`，不依赖 EscapeGame Runtime 模块。

## 插件描述与内容

`ResourceImporter.uplugin` 必须：

- 声明一个 `Type: Editor` 的 `ResourceImporterEditor` 模块。
- 设置 `CanContainContent: true`，使 EUW 和 Python 脚本作为插件内容分发。
- 声明 UE 5.7 兼容性元数据。
- 将 Python 视为“重建 EUW 时需要”的 Editor 前置条件：导入后端与已经打包的 EUW 不依赖 Python；需要重建 Designer 时，目标项目须启用 `PythonScriptPlugin`。

## EUW 与 Python 重建

### 默认资产目标

`UResourceImporterWidgetBuilderLibrary::BuildResourceImporterWidget()` 的默认目标从：

```text
/Game/EditorTools/EUW_ResourceImporter
```

迁移为：

```text
/ResourceImporter/EditorTools/EUW_ResourceImporter
```

构建器只允许插件自身挂载路径用于默认 EUW；测试仍可使用隔离的 `/Game/Automation/ResourceImporter` 临时路径。导入目标路径校验不改变：用户资源仍只能导入当前项目的 `/Game/...`。

### 二进制资产处理

`.uasset` 不能用文本补丁移动或创建。迁移代码并编译插件后，开发者在 UE 中手动运行插件内：

```text
Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py
```

脚本重建插件 Content 下的 EUW。生成后的 `.uasset` 是插件发行内容的一部分。

> 重建会替换该 EUW 的整个 Designer WidgetTree，并可能修正 ParentClass；不会自动备份。执行前应提交版本控制或复制备份。

## 项目脱钩与旧资产策略

插件通过 UE 的 Plugins 扫描发现，不应继续由 EscapeGame 的 `.uproject` 或 Editor Target 显式声明旧模块。插件首次完成编译、EUW 重建与人工验证后：

- 从 `EscapeGame.uproject` 移除 `EscapeGameEditor` 模块声明。
- 从 `EscapeGameEditor.Target.cs` 的 `ExtraModuleNames` 移除 `EscapeGameEditor`。
- 删除已经迁移的 `Source/EscapeGameEditor/` 模块文件，避免同一类/模块重复编译。

旧项目资产 `/Game/EditorTools/EUW_ResourceImporter` 不自动删除。它仅作为迁移前的回退资产；开发者在插件 EUW 通过人工验证后自行决定是否清理。

## 保留行为

- 手动多选文件与递归文件夹导入均保留。
- UI PNG 与道具 FBX 分别保存最近一次合法 `/Game/...` 目标路径；配置属于当前项目，不随插件复制。
- 外部来源目录不持久化。
- 递归文件夹导入保留相对目录层级；目录段按 UE 规则清洗。
- 文件清单与日志只显示前 200 项，但不截断实际导入数组。
- FBX 仍不自动导入/创建/分配材质；自动碰撞仅适用于 FBX。
- 同名资产仍生成唯一名称，不覆盖项目现有资源。

## Automation Test 与文档

迁移后的 Tests 保留原有行为覆盖：命名、非法目标路径、空自定义前缀、递归枚举、来源目录映射、路径记忆和 WidgetTree 构建。测试标签迁移为插件中立前缀：

```text
ResourceImporter.Editor.*
```

插件 Docs 应包含：安装到项目 Plugins 目录的步骤、Python 重建 EUW 的风险、目录导入规则、目标路径记忆、Automation Test 名称和人工验收步骤。

## 验收

以下均由开发者自行执行，Agent 不运行编译、Automation Test、PIE 或 UE：

1. 关闭 UE，编译含 `ResourceImporterEditor` 插件模块的目标项目。
2. 重启 UE，确认 Plugin Browser 中 `ResourceImporter` 已启用。
3. 运行插件内 Python 脚本，确认生成 `/ResourceImporter/EditorTools/EUW_ResourceImporter`。
4. 运行 `ResourceImporter.Editor.*` Automation Test。
5. 用多层 PNG 来源目录验证递归映射到项目 `/Game/...`；验证手动多选不创建外部目录层级。
6. 关闭/重开 EUW、重启 UE，并切换 UI PNG/FBX，确认两类目标路径分别恢复。
7. 将整个 `Plugins/ResourceImporter` 复制到另一个 UE 5.7 项目的 `Plugins/` 目录，重复第 1 至 6 步。

## 非目标

- 不把资源导入器做成脱离 Unreal Editor 的独立 EXE。
- 不自动删除旧 `/Game/EditorTools/EUW_ResourceImporter` 资产。
- 不支持 UE 5.7 以外版本的兼容性承诺。
- 不自动把插件安装到 Engine 目录；项目插件验证稳定后，开发者可自行复制为引擎插件。

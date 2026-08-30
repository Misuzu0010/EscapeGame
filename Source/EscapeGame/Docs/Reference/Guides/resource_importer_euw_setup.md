# ResourceImporter EUW 使用与重建指南

`UResourceImportToolLibrary` 和 `UResourceImporterEditorWidget` 是 `ResourceImporterEditor` 模块提供的 C++ 后端。本指南说明如何通过插件 Python 脚本创建并使用 Editor Utility Widget（EUW）；不要尝试用文本补丁创建 `.uasset`。

## 1. 安装、首次创建、重建与启动 EUW

将插件安装在项目根目录的：

```text
<项目根>/Plugins/ResourceImporter/
```

插件 Content 当前只包含 Python 脚本，不随插件分发已有的 EUW `.uasset`。首次安装插件或将插件复制到另一项目后，必须先执行脚本创建工具资产：

```text
/ResourceImporter/EditorTools/EUW_ResourceImporter
```

用户导入的目标目录仍且只能是 `/Game/...`；绝不能将用户文件导入到 `/ResourceImporter/...`。后者是插件内容路径，不是用户内容的导入目标。

> **警告：对已经存在的 EUW 执行脚本会替换其整个 Designer WidgetTree，并可能修正其 ParentClass；脚本不会创建备份。** 开发者必须先自行备份资产或提交/确认版本控制状态，再执行手动重建。

`PythonScriptPlugin` 只在首次创建 EUW 或手动重建 EUW 时必需，日常运行已创建的 EUW 并进行资源导入时不需要它。首次安装、复制到另一项目或需要手动重建时，请由开发者按以下顺序操作：

1. 关闭 Unreal Editor。
2. 由开发者编译包含该插件的项目 Editor target。
3. 重启 Unreal Editor。
4. 在 `Edit -> Plugins`（Plugin Browser）确认 `ResourceImporter` 与 `PythonScriptPlugin` 均已启用；如刚启用任一插件，请按 UE 提示重启后再次确认。
5. 在菜单选择 `Tools -> Execute Python Script`，运行：

   ```text
   Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py
   ```

6. 脚本创建 `/ResourceImporter/EditorTools/EUW_ResourceImporter` 后，在 Content Browser 中运行该 EUW。

该脚本通过 C++ 构建器重建 EUW 的 Designer 布局并保存资产；按钮行为由其 C++ 父类提供。脚本不负责保存外部来源目录，也不创建 Widget 内容装配逻辑。

## 2. 布局和控件

工具最外层是可滚动容器，因此在小窗口中也能滚动到“导入资源”按钮和结果日志。文件清单和结果日志各自为固定高度区域，并在区域内部滚动。

| 用途 | 推荐控件 | 变量名 |
| --- | --- | --- |
| 资源类型 | ComboBoxString | `ResourceTypeComboBox` |
| 选择文件 | Button | `SelectFilesButton` |
| 选择文件夹 | Button | `SelectFolderButton` |
| 已选文件显示 | MultiLineEditableTextBox | `SelectedFilesText` |
| 目标目录 | EditableTextBox | `DestinationPathTextBox` |
| 命名规则 | ComboBoxString | `NamingRuleComboBox` |
| 自定义前缀 | EditableTextBox | `CustomPrefixTextBox` |
| 生成缺失碰撞 | CheckBox | `GenerateCollisionCheckBox` |
| 导入 | Button | `ImportButton` |
| 结果日志 | MultiLineEditableTextBox | `ResultLogText` |

默认资源类型为 `UI PNG`，默认命名规则为“类型前缀”。目标目录没有已保存值时，仅显示提示文字 `/Game/...`，并非有效默认目录；导入前必须输入合法的 `/Game/...` 目标路径。

`ResourceTypeComboBox` 的映射如下：

| 显示文字 | 资源类型 |
| --- | --- |
| `UI PNG` | `EResourceImportType::UITexture` |
| `道具 FBX` | `EResourceImportType::ItemStaticMesh` |

`NamingRuleComboBox` 的映射如下：

| 显示文字 | 规则 | 示例 |
| --- | --- | --- |
| `保留源文件名` | `KeepSourceName` | `Quest_Background` |
| `类型前缀` | `TypePrefix` | `T_Quest_Background`、`SM_Rusty_Key` |
| `自定义前缀` | `CustomPrefix` | `UI_Quest_Background` |
| `类型 + 自定义前缀` | `TypeAndCustomPrefix` | `T_UI_Quest_Background` |

使用“自定义前缀”或“类型 + 自定义前缀”时，前缀会先经过 UE 资产名称规则清洗，清洗后的结果必须非空。否则会在导入前的整批校验阶段失败：日志只显示批次错误，不产生任何逐文件记录。

“生成缺失碰撞”只对 FBX 生效；UI PNG 模式下该选项不会参与导入。

## 3. 两种来源工作流

### 选择文件

点击 `SelectFilesButton`，文件选择框按当前资源类型只显示并允许多选 `.png` 或 `.fbx`。这些手动选择的文件直接导入到手填的目标根目录，不根据它们在磁盘中的父目录创建子目录。

### 选择文件夹

点击 `SelectFolderButton`，选择一个来源根目录。工具会递归收集当前类型匹配的文件：UI PNG 只收集 `.png`，道具 FBX 只收集 `.fbx`；不会递归导入其他格式。来源根目录下没有匹配文件会报告失败。

文件夹模式会保留来源根目录以下的相对层级，并映射到目标根目录，而不是逐字照搬外部目录名。每个目录段都会按 UE 资产路径规则清洗；若无法生成有效的目标目录，该文件会失败，其他文件仍可继续导入。例如，若选择的来源根目录为 `E:/Art/Stella`、目标根目录为 `/Game/UI/Stella`，其中的 `Panels/Main.png` 会导入到 `/Game/UI/Stella/Panels/`；采用“类型前缀”时，资产名为 `T_Main`，对象路径可为 `/Game/UI/Stella/Panels/T_Main`。

这个例子仅说明相对路径映射，`E:/Art/Stella` 和 `/Game/UI/Stella` 都不会被硬编码。外部来源目录只在本次 EUW 会话中用于收集和映射，不会保存到配置或在重开 EUW、重启 UE 后恢复。

无论来源模式如何，文件清单最多显示前 200 项；超出部分会提示已省略，但所有已选择或已收集的资源仍会传给导入流程，显示截断不等于导入截断。

## 4. 目标路径记忆

UI PNG 和道具 FBX 分别记住最近一次合法的 `/Game/...` 目标路径。切换资源类型时会恢复该类型的路径；关闭再打开 EUW、或重启 UE 后也会恢复。路径仍可随时手动修改。

非法路径不会被保存，也不会取代之前的合法值。若该类型尚无保存值，输入框只显示 `/Game/...` 提示，必须填写合法目标路径后才能导入。

## 5. 导入结果与部分成功

点击 `ImportButton` 后，工具会读取当前类型、目标目录、命名规则、自定义前缀和 FBX 碰撞选项，并导入当前来源清单。逐文件结果会给出：

- `SourceFilename`
- 状态（成功或失败）
- 消息

成功项还会给出 `AssetName` 和 `ImportedObjectPath`。目标路径、命名前缀等批次前置校验失败时，日志只显示批次消息，不会产生逐文件项。日志最多显示前 200 个逐文件结果；超出时会明确提示省略，完整文件集合仍已提交给后端导入。批次可以部分成功：某个文件失败并不表示同批其他文件没有成功，应以每个文件的状态和消息为准。

## 6. 范围与限制

- 不保存外部机器上的来源路径。
- 文件夹递归仅收集当前类型的 `.png` 或 `.fbx`，不会递归其他格式。
- 不切图，不装配 Widget 内容。
- 不覆盖已有资产。同名时，`CreateUniqueAssetName` 通常会自动生成唯一名称（例如追加 `_1`）并成功；请在成功日志中的 `AssetName` 与 `ImportedObjectPath` 核对实际名称，而不要将同名视为必然失败。
- 不导入、创建或分配材质。
- FBX 碰撞选项仅对 FBX 有效。

## 7. 手动验收

以下验收均应由开发者在本地 UE 中自行执行；Agent 未运行任一验证，包括 UE、编译、PIE 或 Automation 测试。

1. 用“选择文件夹”选择包含多层子目录的 PNG 来源，确认递归收集、相对子目录映射和 `T_` 命名。
2. 用“选择文件”手动多选多个 PNG 或 FBX，确认它们仍直接导入手填目标根目录，不附加外部父目录。
3. 为 UI PNG 和道具 FBX 分别输入不同的合法 `/Game/...` 目录，切换类型、关闭重开 EUW，并重启 UE 后确认各自路径恢复且可修改。
4. 分别验证无效来源目录、来源文件夹无匹配类型文件、非法目标目录的失败消息；也可验证错误类型文件不会被当前类型的文件夹扫描收集。
5. 在 Automation 窗口自行运行以下全部 7 项测试：
   - `ResourceImporter.Editor.ResourceImport.BuildAssetName`
   - `ResourceImporter.Editor.ResourceImport.CollectFilesRecursively`
   - `ResourceImporter.Editor.ResourceImport.BuildDestinationPathForSource`
   - `ResourceImporter.Editor.ResourceImport.RememberedDestinationPaths`
   - `ResourceImporter.Editor.ResourceImport.RejectsInvalidDestination`
   - `ResourceImporter.Editor.ResourceImport.RejectsEmptyCustomPrefix`
   - `ResourceImporter.Editor.ResourceImport.BuildsFunctionalResourceImporterWidget`
6. 选择 FBX 并启用碰撞选项，确认它不会自动导入同目录贴图，也不会创建或分配材质；再切换到 PNG，确认碰撞选项不生效。

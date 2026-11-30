# ResourceImporter Editor Plugin Migration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 将 EscapeGame 内的资源导入器迁移为可复制到任意 UE 5.7 项目 `Plugins/ResourceImporter/` 的自包含 Editor Plugin，同时保留当前导入能力与测试。

**Architecture:** 新增 `ResourceImporter` Content Plugin 和 `ResourceImporterEditor` Editor 模块，承接原 `EscapeGameEditor` 的全部导入器类、测试和 Python 重建入口。插件工具自身资产挂载在 `/ResourceImporter/...`，用户导入的 PNG/FBX 仍只写入当前项目 `/Game/...`；旧项目 EUW 资产保留为回退，不自动删除。

**Tech Stack:** Unreal Engine 5.7、C++ Editor Module、`.uplugin`、UMG/Blutility、AssetTools、DesktopPlatform、PythonScriptPlugin（仅重建 EUW）、Editor Automation Test。

**Verification constraint:** 用户已确认当前 `EscapeGameEditor` 编译成功并重新导入资源。以下实施期间 Agent 不运行编译、Automation Test、PIE 或 UE；每个验证步骤均由用户执行。

**Git note:** 工作区含用户未提交改动；不自动 stage、commit、push、reset、checkout 或删除无关文件。

---

## 文件结构

- Create: `Plugins/ResourceImporter/ResourceImporter.uplugin`
  - Plugin 描述、Editor 模块与 Content 支持。
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/ResourceImporterEditor.Build.cs`
  - 原 Editor 模块依赖，新的模块名。
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Public/*.h`
  - 三个资源导入器公开类，使用 `RESOURCEIMPORTEREDITOR_API`。
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/*.cpp`
  - 导入后端、EUW 控制器、WidgetTree 构建器、模块实现。
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/Tests/*.cpp`
  - 迁移后的 Automation Tests，测试标签采用 `ResourceImporter.Editor.*`。
- Create: `Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py`
  - 插件 Content 下的手动 EUW 重建入口。
- Modify: `EscapeGame.uproject`
  - 移除 `EscapeGameEditor` 项目模块；保留 PythonScriptPlugin 设置。
- Modify: `Source/EscapeGameEditor.Target.cs`
  - `ExtraModuleNames` 仅保留 `EscapeGame`。
- Modify: `Docs/Reference/Guides/resource_importer_euw_setup.md`
  - 改为插件安装、插件资产路径和插件脚本说明。
- Modify: `Docs/DevelopmentLogs/2026-07-26.md`
  - 回填插件迁移实现状态与待验证事项。

旧 `Source/EscapeGameEditor/` 在插件人工验收完成前保留为未参与构建的回退源码；本计划不自动删除它。

### Task 1: 创建插件骨架和迁移模块代码

**Files:**
- Create: `Plugins/ResourceImporter/ResourceImporter.uplugin`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/ResourceImporterEditor.Build.cs`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/ResourceImporterEditorModule.cpp`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Public/ResourceImportToolLibrary.h`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Public/ResourceImporterEditorWidget.h`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Public/ResourceImporterWidgetBuilderLibrary.h`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/ResourceImportToolLibrary.cpp`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/ResourceImporterEditorWidget.cpp`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/ResourceImporterWidgetBuilderLibrary.cpp`

- [ ] **Step 1: 用 plugin-creator 创建最小有效插件描述符**

创建 `ResourceImporter.uplugin`，其核心内容必须等价于：

```json
{
  "FileVersion": 3,
  "Version": 1,
  "VersionName": "1.0.0",
  "FriendlyName": "Resource Importer",
  "Description": "Batch UI PNG and static-mesh FBX importer for Unreal Editor.",
  "Category": "Editor",
  "CanContainContent": true,
  "EnabledByDefault": true,
  "Modules": [
    {
      "Name": "ResourceImporterEditor",
      "Type": "Editor",
      "LoadingPhase": "Default"
    }
  ]
}
```

不要在描述符中写入 EscapeGame 名称、用户路径或 `/Game/...` 目标路径。

- [ ] **Step 2: 从原 Editor 模块复制导入器实现到插件模块**

以 `Source/EscapeGameEditor/` 为唯一实现来源，将三个 public header、三个 private implementation 与模块实现复制到插件对应目录。所有 `ESCAPEGAMEEDITOR_API` 必须改为：

```cpp
RESOURCEIMPORTEREDITOR_API
```

模块实现必须为：

```cpp
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, ResourceImporterEditor)
```

不改变导入规则、递归目录逻辑、路径记忆、UI 状态或日志行为；本任务仅更换模块归属。

- [ ] **Step 3: 创建插件模块 Build.cs**

`ResourceImporterEditor.Build.cs` 使用新类名，并保留现有依赖：

```csharp
PublicDependencyModuleNames.AddRange(new string[] {
    "Core", "CoreUObject", "Engine", "UMG", "SlateCore", "Blutility"
});

PrivateDependencyModuleNames.AddRange(new string[] {
    "AssetTools", "DesktopPlatform", "UnrealEd", "UMGEditor"
});
```

不要添加 `EscapeGame` Runtime 依赖。

- [ ] **Step 4: 静态核对迁移模块不再引用旧 API 宏或 EscapeGame 类型**

检查插件 Source 目录：

```text
不应出现：ESCAPEGAMEEDITOR_API
不应出现：#include "EscapeGame..."
应存在：RESOURCEIMPORTEREDITOR_API
应存在：IMPLEMENT_MODULE(..., ResourceImporterEditor)
```

不编译；记录任何无法静态判断的 UE/UHT 问题，交由用户在 Task 4 编译时报告首个完整错误。

### Task 2: 迁移测试与插件 EUW/Python 入口

**Files:**
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/Tests/ResourceImportToolLibraryTest.cpp`
- Create: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/Tests/ResourceImporterWidgetBuilderLibraryTest.cpp`
- Create: `Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py`
- Modify: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Public/ResourceImporterWidgetBuilderLibrary.h`
- Modify: `Plugins/ResourceImporter/Source/ResourceImporterEditor/Private/ResourceImporterWidgetBuilderLibrary.cpp`

- [ ] **Step 1: 迁移现有 Automation Tests 并改为插件中立标签**

复制两份原测试，保留所有测试行为、临时目录 cleanup 和配置恢复。仅将测试注册路径从：

```text
EscapeGame.Editor.ResourceImport.*
```

改为：

```text
ResourceImporter.Editor.*
```

例如：

```cpp
"ResourceImporter.Editor.ResourceImport.CollectFilesRecursively"
"ResourceImporter.Editor.ResourceImport.BuildsFunctionalResourceImporterWidget"
```

测试中的隔离临时 Widget 仍使用 `/Game/Automation/ResourceImporter`，因为它只用于当前测试项目并在结束后删除。

- [ ] **Step 2: 将默认 EUW 构建目标改为插件挂载路径**

在 `BuildResourceImporterWidget()` 中设置：

```cpp
BuildResourceImporterWidgetAtPath(
    TEXT("/ResourceImporter/EditorTools"),
    TEXT("EUW_ResourceImporter"),
    Error);
```

`BuildResourceImporterWidgetAtPath` 的目录校验必须同时接受：

```text
/ResourceImporter/...  // 插件自身 EUW
/Game/...              // Automation Test 临时资产
```

但 `UResourceImportToolLibrary::ImportResources` 的用户资源目标路径校验不改，仍只接受 `/Game/...`。

- [ ] **Step 3: 创建插件 Content 下的 Python 脚本**

从当前 `Tools/Editor/create_resource_importer_euw.py` 复制脚本到：

```text
Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py
```

脚本继续调用：

```python
unreal.ResourceImporterWidgetBuilderLibrary.build_resource_importer_widget()
```

错误文案改为 `ResourceImporterEditor` 插件模块不可用；不要引用 EscapeGame 项目模块名或旧 `/Game/EditorTools` 资产路径。

### Task 3: 让项目使用插件而非旧项目模块

**Files:**
- Modify: `EscapeGame.uproject`
- Modify: `Source/EscapeGameEditor.Target.cs`

- [ ] **Step 1: 从 .uproject 移除旧 Editor 模块声明**

删除 `Modules` 数组中完整的：

```json
{
  "Name": "EscapeGameEditor",
  "Type": "Editor",
  "LoadingPhase": "Default"
}
```

保留 Runtime `EscapeGame` 模块和现有插件设置。`PythonScriptPlugin` 设置保持，供用户手动执行插件 Python 重建脚本。

- [ ] **Step 2: 从 Editor Target 移除旧模块名**

将：

```csharp
ExtraModuleNames.AddRange(new string[] { "EscapeGame", "EscapeGameEditor" });
```

改为：

```csharp
ExtraModuleNames.AddRange(new string[] { "EscapeGame" });
```

插件模块不加入 `ExtraModuleNames`；UE 会通过 `.uplugin` 自动发现并在 Editor target 中编译它。

- [ ] **Step 3: 静态检查没有双模块声明**

确认：

```text
EscapeGame.uproject 不再声明 EscapeGameEditor
EscapeGameEditor.Target.cs 不再列出 EscapeGameEditor
Plugins/ResourceImporter/ResourceImporter.uplugin 声明 ResourceImporterEditor
```

旧 `Source/EscapeGameEditor/` 保持原样且暂不删除，作为不参与构建的回退源码。

- [ ] **Step 4: 由用户编译插件模块并运行迁移后的 Automation Test**

用户关闭 UE 后，正常编译 `EscapeGameEditor` target（该 target 会发现项目 `Plugins/ResourceImporter` 内的 Editor 模块）。重启 UE 后，在 Automation 窗口运行：

```text
ResourceImporter.Editor.ResourceImport.BuildAssetName
ResourceImporter.Editor.ResourceImport.RejectsInvalidDestination
ResourceImporter.Editor.ResourceImport.RejectsEmptyCustomPrefix
ResourceImporter.Editor.ResourceImport.CollectFilesRecursively
ResourceImporter.Editor.ResourceImport.BuildDestinationPathForSource
ResourceImporter.Editor.ResourceImport.RememberedDestinationPaths
ResourceImporter.Editor.ResourceImport.BuildsFunctionalResourceImporterWidget
```

预期：测试通过；如失败，仅提交第一个完整错误或失败输出。

### Task 4: 生成插件 EUW、更新使用文档与用户人工验收

**Files:**
- Modify: `Docs/Reference/Guides/resource_importer_euw_setup.md`
- Modify: `Docs/DevelopmentLogs/2026-07-26.md`
- Create manually in Unreal Editor: `Plugins/ResourceImporter/Content/EditorTools/EUW_ResourceImporter.uasset`

- [ ] **Step 1: 更新指南为插件安装与路径语义**

将指南中的旧模块与旧 EUW 路径替换为：

```text
安装位置：<项目>/Plugins/ResourceImporter/
工具资产：/ResourceImporter/EditorTools/EUW_ResourceImporter
脚本位置：Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py
```

明确资源导入目标仍是用户填写的 `/Game/...`，插件路径绝不作为用户资源目标。

- [ ] **Step 2: 由用户创建插件 Content 内的二进制 EUW**

用户在编译并重启 UE 后，执行：

```text
Tools -> Execute Python Script
Plugins/ResourceImporter/Content/Python/create_resource_importer_euw.py
```

预期：创建或重建：

```text
/ResourceImporter/EditorTools/EUW_ResourceImporter
```

执行前必须备份或提交插件 EUW 资产，因为脚本替换其整个 WidgetTree。

- [ ] **Step 3: 由用户进行插件实际导入验收**

用户运行插件 EUW，验证：

```text
递归 PNG 文件夹导入到项目 /Game/...，保留相对子目录
手动多选 PNG/FBX 仍可用
UI PNG / FBX 分别恢复目标目录
文件清单很长时导入按钮仍可滚动到达
FBX 不导入/创建/分配材质
```

只有用户提供这些结果后，才可在开发日志中标记插件迁移验证通过。

- [ ] **Step 4: 回填迁移状态，保留旧资产和旧源码的清理决策**

在 `Docs/DevelopmentLogs/2026-07-26.md` 记录插件实际验证结果、Python 重建是否成功和已运行的测试。旧 `/Game/EditorTools/EUW_ResourceImporter` 与未参与构建的 `Source/EscapeGameEditor/` 不自动删除；由开发者在插件跨项目验证后显式决定是否清理。

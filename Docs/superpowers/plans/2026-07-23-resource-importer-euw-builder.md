# 资源导入器 EUW 构建器 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 Python 脚本通过 C++ 编辑器入口可靠重建资源导入器的 UMG Designer 布局。

**Architecture:** Python 不再直接读取 `WidgetTree`。新增 C++ 静态入口，使用 UE 的 UMGEditor API 原生创建蓝图资产与控件树；Python 仅调用该入口。

**Tech Stack:** Unreal Engine 5.7、C++、UMGEditor、Python Editor Script Plugin。

---

### Task 1: C++ 编辑器构建入口

**Files:**
- Modify: `Source/EscapeGame/EscapeGame.Build.cs`
- Create: `Source/EscapeGame/EditorTools/ResourceImporterWidgetBuilderLibrary.h`
- Create: `Source/EscapeGame/EditorTools/ResourceImporterWidgetBuilderLibrary.cpp`

- [x] 新增 `UMGEditor` 编辑器依赖。
- [x] 声明 `BuildResourceImporterWidget()`，它在非 Editor 构建中返回失败，在 Editor 构建中删除旧资产、创建 EUW、原生构建 WidgetTree、编译并保存。
- [x] 将需图表绑定的控件命名并设置为变量。

### Task 2: 布局构建 RED 验证

**Files:**
- Create: `Source/EscapeGame/Tests/ResourceImporterWidgetBuilderLibraryTest.cpp`

- [x] 写入 Editor Automation Test：在隔离的 `/Game/Automation/ResourceImporter` 路径构建临时 EUW，断言根控件、资源类型、文件选择、目标目录和导入按钮存在，结束时删除临时资产。
- [ ] 用户编译后运行该测试，确认先前空白资产问题不会回归。

### Task 3: Python 入口改造

**Files:**
- Modify: `Tools/Editor/create_resource_importer_euw.py`

- [x] 删除 Python 侧的 `WidgetTree` 操作代码。
- [x] 调用 C++ 构建函数，失败时抛出异常，成功时输出资产路径。

### Task 4: 手动验证

**Files:**
- Verify: `/Game/EditorTools/EUW_ResourceImporter`

- [ ] 用户自行编译并重启 Editor。
- [ ] 在 `Tools -> Execute Python Script` 运行脚本。
- [ ] 打开资产，确认 Designer 层级和画布含完整控件。

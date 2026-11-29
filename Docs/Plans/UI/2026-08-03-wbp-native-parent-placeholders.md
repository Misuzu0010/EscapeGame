# WBP 原生父类占位实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 为三个缺少专用原生父类的 WBP 创建无业务逻辑的 C++ 占位类。

**Architecture:** 每个 WBP 使用一个独立的 `UUserWidget` 子类。QuestJournal 相关类位于运行时模块的 `UI/` 目录，角色属性菜单类与现有属性子控件类共同位于 `EditorTools/` 目录；本轮不修改蓝图资产和 Builder。

**Tech Stack:** Unreal Engine 5 C++、UObject Reflection、UMG、Python 3 静态契约测试。

---

### Task 1: 建立失败的占位类静态契约测试

**Files:**
- Create: `Tools/Editor/test_wbp_native_parent_placeholders.py`
- Test: `Tools/Editor/test_wbp_native_parent_placeholders.py`

- [x] **Step 1: 编写静态契约测试**

```python
from pathlib import Path


PROJECT_ROOT = Path(__file__).resolve().parents[2]
CLASS_SPECS = (
    (
        PROJECT_ROOT / "Source/EscapeGame/EditorTools/CharacterAttributesMenuWidget.h",
        PROJECT_ROOT / "Source/EscapeGame/EditorTools/CharacterAttributesMenuWidget.cpp",
        "CharacterAttributesMenuWidget",
        "UCharacterAttributesMenuWidget",
        "EditorTools/CharacterAttributesMenuWidget.h",
    ),
    (
        PROJECT_ROOT / "Source/EscapeGame/UI/QuestJournalWidget.h",
        PROJECT_ROOT / "Source/EscapeGame/UI/QuestJournalWidget.cpp",
        "QuestJournalWidget",
        "UQuestJournalWidget",
        "UI/QuestJournalWidget.h",
    ),
    (
        PROJECT_ROOT / "Source/EscapeGame/UI/QuestListRowWidget.h",
        PROJECT_ROOT / "Source/EscapeGame/UI/QuestListRowWidget.cpp",
        "QuestListRowWidget",
        "UQuestListRowWidget",
        "UI/QuestListRowWidget.h",
    ),
)
PLAN_PATH = (
    PROJECT_ROOT
    / "Docs/Plans/UI"
    / "2026-08-03-wbp-native-parent-placeholders.md"
)


def test_native_parent_placeholders() -> None:
    for header_path, source_path, file_stem, class_name, include_path in CLASS_SPECS:
        assert header_path.is_file(), f"Missing native parent header: {header_path}"
        assert source_path.is_file(), f"Missing native parent source: {source_path}"

        header = header_path.read_text(encoding="utf-8")
        source = source_path.read_text(encoding="utf-8")

        expected_header = f'''#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "{file_stem}.generated.h"

UCLASS()
class ESCAPEGAME_API {class_name} : public UUserWidget
{{
\tGENERATED_BODY()
}};'''
        assert header.strip() == expected_header
        assert source.strip() == f'#include "{include_path}"'


def test_changed_text_files_have_clean_whitespace() -> None:
    paths = [Path(__file__), PLAN_PATH]
    for header_path, source_path, *_ in CLASS_SPECS:
        paths.extend((header_path, source_path))

    for path in paths:
        contents = path.read_text(encoding="utf-8")
        assert contents.endswith("\n"), f"Missing final newline: {path}"
        for line_number, line in enumerate(contents.splitlines(), start=1):
            assert line == line.rstrip(), (
                f"Trailing whitespace: {path}:{line_number}"
            )


def main() -> None:
    test_native_parent_placeholders()
    test_changed_text_files_have_clean_whitespace()
    print("PASS: WBP native parent placeholder contract")


if __name__ == "__main__":
    main()
```

- [x] **Step 2: 运行测试并确认 RED**

Run: `python Tools/Editor/test_wbp_native_parent_placeholders.py`

Expected: FAIL，首个错误指出 `CharacterAttributesMenuWidget.h` 缺失。

### Task 2: 创建三个最小原生父类

**Files:**
- Create: `Source/EscapeGame/EditorTools/CharacterAttributesMenuWidget.h`
- Create: `Source/EscapeGame/EditorTools/CharacterAttributesMenuWidget.cpp`
- Create: `Source/EscapeGame/UI/QuestJournalWidget.h`
- Create: `Source/EscapeGame/UI/QuestJournalWidget.cpp`
- Create: `Source/EscapeGame/UI/QuestListRowWidget.h`
- Create: `Source/EscapeGame/UI/QuestListRowWidget.cpp`
- Test: `Tools/Editor/test_wbp_native_parent_placeholders.py`

- [x] **Step 1: 创建头文件**

`CharacterAttributesMenuWidget.h`：

```cpp
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "CharacterAttributesMenuWidget.generated.h"

UCLASS()
class ESCAPEGAME_API UCharacterAttributesMenuWidget : public UUserWidget
{
	GENERATED_BODY()
};
```

`QuestJournalWidget.h`：

```cpp
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "QuestJournalWidget.generated.h"

UCLASS()
class ESCAPEGAME_API UQuestJournalWidget : public UUserWidget
{
	GENERATED_BODY()
};
```

`QuestListRowWidget.h`：

```cpp
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "QuestListRowWidget.generated.h"

UCLASS()
class ESCAPEGAME_API UQuestListRowWidget : public UUserWidget
{
	GENERATED_BODY()
};
```

- [x] **Step 2: 创建源文件**

`CharacterAttributesMenuWidget.cpp`：

```cpp
#include "EditorTools/CharacterAttributesMenuWidget.h"
```

`QuestJournalWidget.cpp`：

```cpp
#include "UI/QuestJournalWidget.h"
```

`QuestListRowWidget.cpp`：

```cpp
#include "UI/QuestListRowWidget.h"
```

- [x] **Step 3: 运行测试并确认 GREEN**

Run: `python Tools/Editor/test_wbp_native_parent_placeholders.py`

Expected: `PASS: WBP native parent placeholder contract`

- [x] **Step 4: 执行静态质量检查**

Run: `git diff --check`

Expected: 无输出并返回 0。按项目约束，不运行 UE 编译。

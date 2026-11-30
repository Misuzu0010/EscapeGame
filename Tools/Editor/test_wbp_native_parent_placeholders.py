"""Static contract checks for minimal native WBP parent placeholders."""

from pathlib import Path


PROJECT_ROOT = Path(__file__).resolve().parents[2]
CLASS_SPECS = (
    (
        PROJECT_ROOT
        / "Source/EscapeGame/EditorTools/CharacterAttributesMenuWidget.h",
        PROJECT_ROOT
        / "Source/EscapeGame/EditorTools/CharacterAttributesMenuWidget.cpp",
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

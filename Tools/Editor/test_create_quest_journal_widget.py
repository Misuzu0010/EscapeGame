"""Dynamic-ready and wrapper checks for the QuestJournal Editor builder.

Run with the system Python.  These checks deliberately do not start Unreal
Editor: Unreal Engine performs the final UMG-tree validation when the user
executes the Python entry point in UE 5.7.
"""

from __future__ import annotations

import importlib.util
import sys
import types
from pathlib import Path


PROJECT_ROOT = Path(__file__).resolve().parents[2]
SCRIPT_PATH = PROJECT_ROOT / "Content" / "Python" / "create_quest_journal_widget.py"
HEADER_PATH = (
    PROJECT_ROOT
    / "Source"
    / "EscapeGameEditor"
    / "Public"
    / "QuestJournalWidgetBuilderLibrary.h"
)
SOURCE_PATH = (
    PROJECT_ROOT
    / "Source"
    / "EscapeGameEditor"
    / "Private"
    / "QuestJournalWidgetBuilderLibrary.cpp"
)


def load_builder_module(unreal_module: types.ModuleType) -> types.ModuleType:
    assert SCRIPT_PATH.is_file(), "QuestJournal Python entry script is missing"

    previous_unreal = sys.modules.get("unreal")
    sys.modules["unreal"] = unreal_module
    try:
        specification = importlib.util.spec_from_file_location(
            "quest_journal_builder_contract", SCRIPT_PATH
        )
        assert specification is not None and specification.loader is not None

        module = importlib.util.module_from_spec(specification)
        specification.loader.exec_module(module)
        return module
    finally:
        if previous_unreal is None:
            del sys.modules["unreal"]
        else:
            sys.modules["unreal"] = previous_unreal


def test_python_entry_calls_editor_builder() -> None:
    calls: list[str] = []
    unreal_module = types.ModuleType("unreal")

    class BuilderLibrary:
        @staticmethod
        def build_quest_journal_widget() -> bool:
            calls.append("build")
            return True

    unreal_module.QuestJournalWidgetBuilderLibrary = BuilderLibrary
    unreal_module.log = lambda message: calls.append(message)
    module = load_builder_module(unreal_module)

    module.create_quest_journal_widget()

    assert calls[0] == "build"
    success_logs = calls[1:]
    assert any("WBP_QuestListRow" in call for call in success_logs)
    assert any("dynamic list is empty" in call for call in success_logs)
    assert any("QuestTracker asset was not modified" in call for call in success_logs)


def test_python_entry_reports_missing_editor_builder() -> None:
    module = load_builder_module(types.ModuleType("unreal"))

    try:
        module.create_quest_journal_widget()
    except RuntimeError as error:
        assert "QuestJournalWidgetBuilderLibrary" in str(error)
    else:
        raise AssertionError("Missing C++ Builder Library must produce a clear error")


def test_python_entry_reports_builder_failure() -> None:
    unreal_module = types.ModuleType("unreal")

    class BuilderLibrary:
        @staticmethod
        def build_quest_journal_widget() -> bool:
            return False

    unreal_module.QuestJournalWidgetBuilderLibrary = BuilderLibrary
    module = load_builder_module(unreal_module)

    try:
        module.create_quest_journal_widget()
    except RuntimeError as error:
        assert module.TARGET_WIDGET_PATH in str(error)
        assert "Output Log" in str(error)
    else:
        raise AssertionError("A failed C++ build must produce a clear error")


def test_editor_builder_dynamic_ready_contract() -> None:
    assert HEADER_PATH.is_file(), "QuestJournal Editor Builder header is missing"
    assert SOURCE_PATH.is_file(), "QuestJournal Editor Builder source is missing"

    header = HEADER_PATH.read_text(encoding="utf-8")
    source = SOURCE_PATH.read_text(encoding="utf-8")

    assert "BuildQuestJournalWidget" in header
    assert "BuildQuestJournalWidgetAtPath" in header
    assert "ConstructWidget<UUserWidget>" in source
    for layout_contract in (
        "ReferenceWidth = 2048.0f",
        "ReferenceHeight = 1152.0f",
        "PanelWidth = 650.0f",
        "PanelHeight = 827.0f",
        "TrackerWidth = 496.0f",
        "TrackerHeight = 934.0f",
        "RowScale = PanelWidth / MissionSelectedWidth",
        "LeftPanelPosition",
        "TrackerPosition",
        "ValidateTextureSize",
        "Texture->GetSizeX()",
        "Texture->GetSizeY()",
    ):
        assert layout_contract in source
    assert source.count("ValidateTextureSize(") == 8

    assert "SizeBox_QuestJournalDisplay" in source
    assert "ScaleBox_QuestJournalDisplay" in source
    assert "SizeBox_QuestJournalMaster" in source
    assert "CanvasPanel_QuestJournalMaster" in source
    assert "SetStretch(EStretch::ScaleToFit)" in source

    assert "ScrollBox_QuestList" in source
    assert "SetScrollBarVisibility(ESlateVisibility::Visible)" in source
    assert "SetAlwaysShowScrollbar(true)" in source
    assert "SetClipping(EWidgetClipping::ClipToBounds)" in source
    assert "VerticalBox_QuestList" in source
    assert "SetWidgetBarStyle" in source
    assert "SetVerticalBackgroundImage" in source
    assert "SetVerticalTopSlotImage(NoDrawBrush)" in source
    assert "SetVerticalBottomSlotImage(NoDrawBrush)" in source
    assert "SetNormalThumbImage" in source
    assert "SetHoveredThumbImage" in source
    assert "SetDraggedThumbImage" in source
    assert "PanelWidth + ThumbImageSize.X" in source
    assert "FMargin(0.0f)" in source
    assert "FMargin::ZeroMargin" not in source

    for row_contract in (
        "WBP_QuestListRow",
        "SizeBox_QuestListRow",
        "CanvasPanel_QuestListRow",
        "Image_NormalBackground",
        "Image_HoverBackground",
        "Image_SelectedBackground",
        "CanvasPanel_QuestTextContent",
        "Button_SelectQuest",
        "Text_QuestTitle",
        "Text_QuestDescription",
    ):
        assert row_contract in source

    assert "IsChildOf(UQuestTrackerWidget::StaticClass())" in source
    assert "incompatible parent class" in source
    assert "Blueprint->ParentClass = ParentClass" not in source

    assert source.count("PackagesToSave.Add(") == 2
    assert "PackagesToSave.Add(RowBlueprint->GetOutermost())" in source
    assert "PackagesToSave.Add(JournalBlueprint->GetOutermost())" in source
    assert "PackagesToSave.Add(TrackerBlueprint->GetOutermost())" not in source
    assert "FKismetEditorUtilities::CompileBlueprint(JournalBlueprint)" in source
    assert "JournalBlueprint->Status == BS_Error" in source
    assert "UEditorLoadingAndSavingUtils::SavePackages" in source

    assert (
        PROJECT_ROOT
        / "Content"
        / "UI"
        / "Quest"
        / "QuestTrack"
        / "WBP_QuestTracker.uasset"
    ).is_file()

    for asset_path in (
        "/Game/UI/Quest/QuestJournal/T_Menu.T_Menu",
        "/Game/UI/Quest/QuestJournal/T_Panel.T_Panel",
        "/Game/UI/Quest/QuestJournal/T_SideBar.T_SideBar",
        "/Game/UI/Quest/QuestJournal/T_SideBarSub.T_SideBarSub",
        "/Game/UI/Quest/QuestJournal/T_MissionNormal.T_MissionNormal",
        "/Game/UI/Quest/QuestJournal/T_MissionHover.T_MissionHover",
        "/Game/UI/Quest/QuestJournal/T_MissionSelected.T_MissionSelected",
        "/Game/UI/Quest/QuestTrack/WBP_QuestTracker.WBP_QuestTracker",
    ):
        assert asset_path in source

    quest_journal_asset_directory = (
        PROJECT_ROOT / "Content" / "UI" / "Quest" / "QuestJournal"
    )
    for texture_name in (
        "T_Menu",
        "T_Panel",
        "T_SideBar",
        "T_SideBarSub",
        "T_MissionNormal",
        "T_MissionHover",
        "T_MissionSelected",
    ):
        assert (quest_journal_asset_directory / f"{texture_name}.uasset").is_file()

    for forbidden_static_contract in (
        "TitleTexturePath",
        "T_Title.T_Title",
        "PreviewQuestRows",
        "PreviewQuestRow_",
        "VerticalBox_QuestPreviewRows",
        "Text_QuestListHeader",
        "Text_RightPanelHeader",
        "Image_RightPanel",
        "NamedSlot_QuestTrackerPreview",
        "ScaleBox_QuestTrackerPreview",
    ):
        assert forbidden_static_contract not in source

    for runtime_symbol in (
        "QuestRuntimeMap",
        "TrackedGameplayTag",
        "InitializeQuestTracker",
        "OnQuestRuntimeChanged",
    ):
        assert runtime_symbol not in source, (
            f"Static builder must not use runtime symbol: {runtime_symbol}"
        )


def test_python_runtime_isolation() -> None:
    source = SCRIPT_PATH.read_text(encoding="utf-8")
    for direct_umg_api in (
        "construct_widget",
        "WidgetBlueprintFactory",
        "WidgetBlueprintEditorUtils",
        "delete_asset",
    ):
        assert direct_umg_api not in source, (
            f"Python must delegate UMG construction to the C++ Builder: {direct_umg_api}"
        )


def main() -> None:
    test_python_entry_calls_editor_builder()
    test_python_entry_reports_missing_editor_builder()
    test_python_entry_reports_builder_failure()
    test_editor_builder_dynamic_ready_contract()
    test_python_runtime_isolation()
    print("PASS: QuestJournal Editor builder dynamic-ready contract")


if __name__ == "__main__":
    main()

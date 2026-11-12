"""Rebuild the dynamic-ready QuestJournal and its visual row template.

Run this file from Unreal Editor through Tools -> Execute Python Script after
building the EscapeGameEditor target.  The C++ Editor Builder owns all UMG
WidgetTree construction because that API is not reliably exposed to Python.
"""

import unreal


TARGET_WIDGET_PATH = "/Game/UI/Quest/QuestJournal/WBP_QuestJournal"


def create_quest_journal_widget() -> None:
    """Rebuild the Journal and row template without adding runtime logic."""

    builder_library = getattr(unreal, "QuestJournalWidgetBuilderLibrary", None)
    if builder_library is None:
        raise RuntimeError(
            "QuestJournalWidgetBuilderLibrary is unavailable. "
            "Build the EscapeGameEditor target and restart Unreal Editor first."
        )

    if not builder_library.build_quest_journal_widget():
        raise RuntimeError(
            f"Failed to rebuild {TARGET_WIDGET_PATH}. "
            "See the Unreal Output Log for the exact error."
        )

    unreal.log(
        f"Rebuilt {TARGET_WIDGET_PATH} and "
        "/Game/UI/Quest/QuestJournal/WBP_QuestListRow. "
        "The dynamic list is empty, the existing QuestTracker asset was not "
        "modified, and no quest runtime logic was added."
    )


if __name__ == "__main__":
    create_quest_journal_widget()

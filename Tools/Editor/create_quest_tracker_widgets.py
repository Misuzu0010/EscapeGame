"""Build the Quest Tracker Widget Blueprints from Unreal Editor.

Run from Unreal Editor with Tools -> Execute Python Script after compiling the
EscapeGameEditor target and restarting the editor.
"""

import unreal


def create_widgets():
    builder = getattr(unreal, "QuestTrackerWidgetBuilderLibrary", None)
    if builder is None:
        raise RuntimeError(
            "QuestTrackerWidgetBuilderLibrary is unavailable. "
            "Build the EscapeGameEditor target and restart Unreal Editor first."
        )

    if not builder.build_quest_tracker_widgets():
        raise RuntimeError(
            "Failed to build the Quest Tracker Widget Blueprints. "
            "See the Unreal Editor Output Log for the exact asset or compile error."
        )

    unreal.log("Generated /Game/UI/Quest/WBP_QuestObjectiveRow (444x80 master row)")
    unreal.log(
        "Generated /Game/UI/Quest/WBP_QuestTracker "
        "(496x934 master -> 248x467 display)"
    )


if __name__ == "__main__":
    create_widgets()

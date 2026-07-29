"""Rebuild the Designer trees for the two dialogue Widget Blueprints.

Run this from Unreal Editor with Tools -> Execute Python Script. The operation
replaces the existing Designer WidgetTrees in WBP_Dialogue and
WBP_DialogueOption; dialogue runtime behavior is not added by this script.
"""

import unreal


def create_dialogue_ui():
    builder_library = getattr(unreal, "DialogueWidgetBuilderLibrary", None)
    if builder_library is None:
        raise RuntimeError(
            "DialogueWidgetBuilderLibrary is unavailable. "
            "Compile the EscapeGame Editor target and restart Unreal Editor first."
        )

    if not builder_library.build_dialogue_widgets():
        raise RuntimeError(
            "Failed to rebuild the dialogue Widget Blueprints. "
            "See the Output Log for the C++ error message."
        )

    unreal.log(
        "Rebuilt /Game/UI/Dialogue/WBP_Dialogue and "
        "/Game/UI/Dialogue/WBP_DialogueOption."
    )


if __name__ == "__main__":
    create_dialogue_ui()

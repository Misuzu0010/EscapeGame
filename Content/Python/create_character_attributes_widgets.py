"""Rebuild the static Character Attributes Widget Blueprints.

Run this from Unreal Editor with Tools -> Execute Python Script after compiling the
EscapeGame Editor target. The script replaces only the Designer WidgetTrees for the
three WBP assets; it adds no input, menu-state, inventory, or live attribute logic.
"""

import unreal


def create_character_attributes_widgets():
    builder_library = getattr(unreal, "CharacterAttributesWidgetBuilderLibrary", None)
    if builder_library is None:
        raise RuntimeError(
            "CharacterAttributesWidgetBuilderLibrary is unavailable. "
            "Compile the EscapeGame Editor target and restart Unreal Editor first."
        )

    if not builder_library.build_character_attributes_widgets():
        raise RuntimeError(
            "Failed to rebuild the Character Attributes Widget Blueprints. "
            "See the Output Log for the C++ error message."
        )

    unreal.log(
        "Rebuilt /Game/UI/Attributes/WBP_EquipmentSlot, "
        "/Game/UI/Attributes/WBP_AttributeRow, and "
        "/Game/UI/Attributes/WBP_CharacterAttributesMenu."
    )


if __name__ == "__main__":
    create_character_attributes_widgets()

"""Rebuild the three inventory Widget Blueprint Designer trees.

Run from Unreal Editor: Tools -> Execute Python Script.
The UE 5.7 WidgetTree Designer API is implemented by the Editor-only C++ builder.
"""

import unreal


def create_inventory_widgets():
    builder_library = getattr(unreal, "InventoryWidgetBuilderLibrary", None)
    if builder_library is None:
        raise RuntimeError(
            "InventoryWidgetBuilderLibrary is unavailable. "
            "Build the EscapeGameEditor target and restart Unreal Editor first."
        )

    if not builder_library.build_inventory_widgets():
        raise RuntimeError(
            "Failed to rebuild inventory Widget Blueprints. "
            "See the Unreal Output Log for the C++ error message."
        )

    unreal.log(
        "Rebuilt WBP_InventorySlot, WBP_InventoryMenu, and "
        "WBP_InventoryHotbar Designer layouts."
    )


if __name__ == "__main__":
    create_inventory_widgets()

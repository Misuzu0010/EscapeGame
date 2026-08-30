"""Rebuild the Designer layout for /ResourceImporter/EditorTools/EUW_ResourceImporter.

Run this from Unreal Editor: Tools -> Execute Python Script.
The WidgetTree is editor-internal in UE 5.7, so its construction is implemented
in C++ and exposed here as a one-click Python entry point for the ResourceImporter plugin.
"""

import unreal


def create_widget():
    builder_library = getattr(unreal, "ResourceImporterWidgetBuilderLibrary", None)
    if builder_library is None:
        raise RuntimeError(
            "ResourceImporterWidgetBuilderLibrary is unavailable. "
            "Build the ResourceImporterEditor plugin and restart Unreal Editor first."
        )

    if not builder_library.build_resource_importer_widget():
        raise RuntimeError(
            "Failed to rebuild /ResourceImporter/EditorTools/EUW_ResourceImporter. "
            "See the Output Log for the C++ error message."
        )

    unreal.log("Rebuilt /ResourceImporter/EditorTools/EUW_ResourceImporter with its Designer layout.")


if __name__ == "__main__":
    create_widget()

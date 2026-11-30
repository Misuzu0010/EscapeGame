# Dialogue UI Assembly Implementation Plan

> **For agentic workers:** Execute this plan inline. Steps use checkbox (`- [ ]`) syntax for tracking. Do not compile, launch Unreal Editor, run PIE, run Automation Tests, or commit changes; those actions belong to the developer.

**Goal:** Rebuild the existing `WBP_Dialogue` and `WBP_DialogueOption` Designer trees from the approved reference-normalized 16:9 layout while preserving the current runtime `BindWidget` contract.

**Architecture:** An editor-only branch of the `EscapeGame` runtime module exposes one `UBlueprintFunctionLibrary` entry. It creates or rebuilds the two Widget Blueprints with `UWidgetBlueprint`/`UWidgetTree`, and a small Unreal Python script invokes that entry after the developer compiles and restarts UE. A `ScaleBox` fits a fixed `1920x1080` reference canvas to the available viewport so positions, sizes, and option rows scale together. The Builder owns static hierarchy, textures, sizing, and option style only; dialogue state, typewriter behavior, history, skip confirmation, input, and portrait loading remain outside this slice.

**Tech Stack:** Unreal Engine 5.7, C++, UMG, UMGEditor, Widget Blueprint, Unreal Python, Automation Test.

---

## File Responsibilities

| File | Responsibility |
| --- | --- |
| `EditorTools/DialogueWidgetBuilderLibrary.h` | Declares the Python-callable default build and a testable alternate-path build. |
| `EditorTools/DialogueWidgetBuilderLibrary.cpp` | Validates assets, builds both WidgetTrees, compiles Blueprints, sets `OptionWidgetClass`, and saves packages. |
| `Tests/DialogueWidgetBuilderLibraryTest.cpp` | Verifies parent classes, BindWidget names/types, normalized geometry, empty dynamic option container, and option-state brushes. |
| `Content/Python/create_dialogue_ui.py` | One-click UE Editor entry that reports missing module/build failures clearly. |
| `EscapeGame.Build.cs` | Adds `UMGEditor` to editor-only dependencies. |

The script updates these existing assets only when the developer runs it in UE:

```text
/Game/UI/Dialogue/WBP_Dialogue
/Game/UI/Dialogue/WBP_DialogueOption
```

It does not create history or skip-confirmation Widget Blueprints in this slice.

## Fixed Assembly Contract

The design canvas is `1920x1080`. Reference percentages map directly to this canvas:

| Element | Position | Size |
| --- | --- | --- |
| `Image_DialoguePanelBase` | `(46.08, 730.08)` | `(1824.00, 294.84)` |
| `Overlay_Portrait` | `(69.12, 609.12)` | `(391.68, 154.98)` |
| `Overlay_Nameplate` | `(510.72, 684.72)` | `(387.84, 37.80)` |
| `SizeBox_OptionsViewport` | `(1092.48, 532.44)` | `(695.04, 158.76)` |
| `HorizontalBox_DialogueTools` | `(1532.16, 710.64)` | `(243.84, 47.52)` |

`T_dialogue_menu` is not used because it is an opaque full-screen frame/background and would violate the live-scene requirement. `Image_DialoguePanelBase` uses only `T_DialogueUI_DialoguePanel`.

Required runtime names and types:

```text
WBP_Dialogue
  OptionsBox                  UVerticalBox
  SpeakerNameTextBlock       UTextBlock
  SpeakerContextTextBlock    UTextBlock

WBP_DialogueOption
  OptionButton               UButton
  OptionTextBlock            UTextBlock
```

`OptionsBox` starts empty and remains inside `ScrollBox_Options`; `UDialogueWidget::RefreshFromDialogue` is its only current child producer. The viewport is exactly three `52.92`-pixel rows tall. More than three rows can scroll, but wheel/navigation behavior must be verified later in UE.

## Task 1: Add the RED Builder Contract Test

**Files:**

- Create: `Tests/DialogueWidgetBuilderLibraryTest.cpp`

- [x] **Step 1: Declare a unique temporary build target**

Register `EscapeGame.Editor.DialogueUI.BuildsReferenceNormalizedWidgetTrees`. Build under a GUID-suffixed `/Game/Automation/DialogueUI/...` directory through:

```cpp
FString Error;
const bool bBuilt = UDialogueWidgetBuilderLibrary::BuildDialogueWidgetsAtPath(
    AssetDirectory,
    Error);
TestTrue(*FString::Printf(TEXT("Builder succeeds: %s"), *Error), bBuilt);
```

- [x] **Step 2: Verify class and BindWidget contracts**

Load both temporary `UWidgetBlueprint` assets and verify:

```text
WBP_Dialogue.ParentClass == UDialogueWidget
WBP_DialogueOption.ParentClass == UDialogueOptionWidget
OptionsBox is UVerticalBox and bIsVariable
SpeakerNameTextBlock is UTextBlock and bIsVariable
SpeakerContextTextBlock is UTextBlock and bIsVariable
OptionButton is UButton and bIsVariable
OptionTextBlock is UTextBlock and bIsVariable
```

- [x] **Step 3: Verify reference-normalized geometry and dynamic boundaries**

Read each named widget's `UCanvasPanelSlot` and compare position/size against the five fixed rows above with `FMath::IsNearlyEqual`. Verify `OptionsBox->GetChildrenCount() == 0` and that its parent is `ScrollBox_Options`.

- [x] **Step 4: Verify texture/state mapping**

Assert that the main panel, portrait frame, nameplate, history, skip, and continue images point to their named `/Game/UI/Dialogue` texture. Assert option button brushes use:

```text
Normal   -> T_DialogueUI_OptionVariant_01
Hovered  -> T_DialogueUI_OptionVariant_02
Pressed  -> T_DialogueUI_OptionVariant_03
Disabled -> T_DialogueUI_OptionVariant_04
```

- [x] **Step 5: Verify serialized defaults and clean temporary assets**

Reload both saved test packages non-interactively before asserting `OptionWidgetClass`, then delete the generated Dialogue asset followed by the Option asset with `ObjectTools::ForceDeleteObjects`. Assert the deleted count so repeated tests do not accumulate GUID-named `.uasset` files.

- [x] **Step 6: Record the unexecuted RED gate**

The test file was written before the Builder implementation, but the agent did not compile it because project policy reserves compilation and test execution for the developer. RED was therefore not observed and is not claimed. The developer's next useful action is to compile the completed slice and run the final test; recreating the earlier missing-header state is unnecessary.

## Task 2: Implement the Editor-only Builder

**Files:**

- Create: `EditorTools/DialogueWidgetBuilderLibrary.h`
- Create: `EditorTools/DialogueWidgetBuilderLibrary.cpp`
- Modify: `EscapeGame.Build.cs`

- [x] **Step 1: Expose default and alternate-path entry points**

Declare:

```cpp
UFUNCTION(BlueprintCallable, Category="Editor|Dialogue UI")
static bool BuildDialogueWidgets();

static bool BuildDialogueWidgetsAtPath(
    const FString& AssetDirectory,
    FString& OutError);
```

The default directory is `/Game/UI/Dialogue`. The alternate path accepts only valid `/Game/...` long package names.

- [x] **Step 2: Load all required texture assets before mutating Blueprints**

Load these exact object paths and return `false` with the missing path in `OutError` if any is unavailable:

```text
/Game/UI/Dialogue/T_DialogueUI_DialoguePanel.T_DialogueUI_DialoguePanel
/Game/UI/Dialogue/T_DialogueUI_PortraitFrame.T_DialogueUI_PortraitFrame
/Game/UI/Dialogue/T_DialogueUI_Nameplate.T_DialogueUI_Nameplate
/Game/UI/Dialogue/T_DialogueUI_OptionVariant_01.T_DialogueUI_OptionVariant_01
/Game/UI/Dialogue/T_DialogueUI_OptionVariant_02.T_DialogueUI_OptionVariant_02
/Game/UI/Dialogue/T_DialogueUI_OptionVariant_03.T_DialogueUI_OptionVariant_03
/Game/UI/Dialogue/T_DialogueUI_OptionVariant_04.T_DialogueUI_OptionVariant_04
/Game/UI/Dialogue/T_DialogueUI_HistoryButton.T_DialogueUI_HistoryButton
/Game/UI/Dialogue/T_DialogueUI_SkipButton.T_DialogueUI_SkipButton
/Game/UI/Dialogue/T_DialogueUI_ContinueIndicator.T_DialogueUI_ContinueIndicator
/Game/UI/Dialogue/T_DialogueUI_CelestialDivider.T_DialogueUI_CelestialDivider
```

- [x] **Step 3: Build `WBP_DialogueOption` first**

Create or reuse the asset, force its parent to `UDialogueOptionWidget`, and replace its Designer tree with:

```text
SizeBox_OptionRow (695.04 x 52.92)
  OptionButton
    Overlay_OptionContent
      OptionTextBlock
```

The four supplied option variants populate `FButtonStyle` state brushes. `OptionButton` and `OptionTextBlock` are variables. The text defaults to a short preview string, is centered, and wraps inside the row.

- [x] **Step 4: Build the main `WBP_Dialogue` hierarchy**

Create or reuse the asset, force its parent to `UDialogueWidget`, and replace its Designer tree with:

```text
SafeZone_Dialogue
  ScaleBox_ReferenceCanvas (ScaleToFit)
    SizeBox_ReferenceCanvas (1920 x 1080)
      CanvasPanel_Root
        Image_DialoguePanelBase
        Overlay_Portrait
          Image_PortraitFrame
          Image_SpeakerPortrait
        Overlay_Nameplate
          Image_Nameplate
          SpeakerNameTextBlock
        SizeBox_OptionsViewport
          ScrollBox_Options
            OptionsBox
        SpeakerContextTextBlock
        HorizontalBox_DialogueTools
          Button_History
          Button_Skip
        Image_ContinueIndicator
        Image_Divider
```

The five primary regions use the fixed contract coordinates. Secondary content is inset within its primary region so text stays off ornamental edges. Decorative images are hit-test invisible. The root remains transparent; no fullscreen image is added.

- [x] **Step 5: Set the dynamic option class without modifying runtime Widget code**

Compile both Widget Blueprints, obtain the option generated class, then set the `OptionWidgetClass` class property on the generated `WBP_Dialogue` CDO via reflection. Mark the CDO and package modified so the override serializes; do not recompile after assigning the generated-class default because recompilation would recreate the CDO.

- [x] **Step 6: Compile-status check and save**

Compile both Blueprints in dependency order before assigning `OptionWidgetClass`. If either reports `BS_Error`, return `false` with its object path. Save both packages only after compilation and the CDO override succeed.

- [x] **Step 7: Keep editor dependencies editor-only**

Add `UMGEditor` to `PrivateDependencyModuleNames` inside `if (Target.bBuildEditor == true)`. All editor-only includes and implementation code remain behind `#if WITH_EDITOR`; non-editor builds return a clear failure from the BlueprintCallable entry rather than depending on editor modules.

## Task 3: Add the One-click Python Entry

**Files:**

- Create: `Content/Python/create_dialogue_ui.py`

- [x] **Step 1: Validate the reflected Builder**

Use `getattr(unreal, "DialogueWidgetBuilderLibrary", None)` and raise a `RuntimeError` that tells the developer to compile the Editor target and restart UE if unavailable.

- [x] **Step 2: Rebuild and report exact asset paths**

Call `build_dialogue_widgets()`. Raise on `False`; on success log only:

```text
Rebuilt /Game/UI/Dialogue/WBP_Dialogue and /Game/UI/Dialogue/WBP_DialogueOption.
```

The script docstring must state that it replaces both Designer WidgetTrees.

## Task 4: Static Review Without UE Execution

- [x] **Step 1: Check source scope**

Confirm no changes were made to `DialogueQuestSubsystem.*`, `DialogueWidget.*`, `DialogueOptionWidget.*`, `.uasset` files, project settings, or unrelated systems.

- [x] **Step 2: Check naming and geometry**

Search the new Builder/test for every required BindWidget name and the five primary coordinate tuples. Confirm `T_dialogue_menu` is absent from implementation.

- [x] **Step 3: Do not claim runtime completion**

Report these items as still pending: Builder compilation, UE script execution, Blueprint compilation/save, 16:9 Designer visual check, option scrolling/navigation, dialogue creation/input mode, portrait loading, typewriter/Enter behavior, delayed option display, history popup, skip confirmation, and continue-line progression.

## Developer Verification

After receiving the source changes, the developer performs:

1. Compile the UE Editor target.
2. Restart Unreal Editor.
3. Run `D:/unreal project/EscapeGame/Content/Python/create_dialogue_ui.py` with `Tools -> Execute Python Script`.
4. Open both generated Widget Blueprints and confirm their parent classes and clean compile status.
5. Preview `WBP_Dialogue` at 1920x1080 over a scene and compare the five primary regions with the approved mockup/reference.
6. Run `EscapeGame.Editor.DialogueUI.BuildsReferenceNormalizedWidgetTrees` in Session Frontend.

No PIE claim is made by the Builder slice. Runtime behavior remains a separate follow-up implementation.

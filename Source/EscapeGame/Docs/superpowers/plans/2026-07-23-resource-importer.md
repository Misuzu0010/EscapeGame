# Resource Importer Implementation Plan

**Goal:** Build an Editor Utility Widget backend for batch UI PNG and item FBX imports with configurable destinations and naming rules.

**Architecture:** `UResourceImportToolLibrary` owns validation, file dialogs, name generation and `AssetTools` import tasks. The Editor Utility Widget is a manual Unreal asset that calls the library and renders its structured result.

**Tech Stack:** UE 5.6 C++, `UBlueprintFunctionLibrary`, `AssetTools`, `DesktopPlatform`, `UAssetImportTask`, `UFbxImportUI`, Automation Tests.

---

### Task 1: Name and validation contract

**Files:**
- Create: `Tests/ResourceImportToolLibraryTest.cpp`
- Create: `EditorTools/ResourceImportToolLibrary.h`
- Create: `EditorTools/ResourceImportToolLibrary.cpp`

- [x] Write the RED test for four naming rules and invalid settings.
- [ ] Implement `EResourceImportType`, `EResourceImportNamingRule`, `FResourceImportSettings`, and batch result structs.
- [ ] Implement `BuildAssetName` and input validation.
- [ ] Compile and run `EscapeGame.Editor.ResourceImport`.

### Task 2: Batch import backend

**Files:**
- Modify: `EditorTools/ResourceImportToolLibrary.cpp`
- Modify: `EscapeGame.Build.cs`

- [ ] Add `DesktopPlatform` as an editor-only private dependency.
- [ ] Add a multi-select file dialog filtered to PNG or FBX.
- [ ] Import PNG as `UTexture2D` and FBX as `UStaticMesh` using one `UAssetImportTask` per source file.
- [ ] Set FBX import options: static mesh only, no embedded textures/materials, generate missing collision, combine meshes.
- [ ] Use `CreateUniqueAssetName` before every import and return one result record per source file.
- [ ] Compile and manually import one PNG and one FBX.

### Task 3: Post-import boundary

**Files:**
- Modify: `EditorTools/ResourceImportToolLibrary.cpp`

- [ ] Add an isolated `PostProcessImportedStaticMesh` call after successful FBX import.
- [ ] Keep its first implementation diagnostic-only; it must not create or assign materials.
- [ ] Verify a successful FBX result reports the reserved post-import stage.

### Task 4: Editor Utility Widget

**Files:**
- Create manually in Unreal: `Content/EditorTools/EUW_ResourceImporter.uasset`
- Create: `Docs/Reference/Guides/resource_importer_euw_setup.md`

- [ ] Create the EUW with resource type selector, multi-select button, selected-file list, destination input, naming rule selector, custom prefix input, collision checkbox, import button and result log.
- [ ] Bind the file selector to `OpenResourceFileDialog` and the import button to `ImportResources`.
- [ ] Disable or hide the collision checkbox for PNG mode.
- [ ] Test valid PNG, valid FBX, invalid destination and empty custom prefix flows in the Editor.

No commit is included: the worktree contains unrelated user changes and a commit was not requested.

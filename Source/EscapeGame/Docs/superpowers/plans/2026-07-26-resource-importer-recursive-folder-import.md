# 资源导入器递归文件夹导入与稳定布局 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 `EUW_ResourceImporter` 保留手动多选文件能力，同时支持递归导入用户选定文件夹、保留子目录结构、按资源类型记忆目标路径，并在大量文件时保持导入控件可见。

**Architecture:** `UResourceImportToolLibrary` 新增目录选择、递归枚举、相对目录映射和本地 Editor 配置读写；它仍独占资产导入、名称生成和逐文件结果。`UResourceImporterEditorWidget` 只维护选择来源、读取/保存当前类型目标路径并调用后端。构建器为新增按钮及两个固定高度的滚动文本区域建立 WidgetTree。

**Tech Stack:** Unreal Engine 5.7、C++、`UAssetImportTask`、`AssetTools`、`DesktopPlatform`、`IFileManager`、`GConfig`、UMG/Blutility、Editor Automation Test。

**Git note:** 工作区含用户未提交改动，且用户未授权自动提交；本计划不包含 `git add`、`git commit` 或清理工作区的步骤。

---

## 文件结构与职责

- Modify: `Source/EscapeGameEditor/Public/ResourceImportToolLibrary.h`
  - 递归源目录设置、目录选择/枚举/目标路径映射接口，以及按类型保存目标路径的接口。
- Modify: `Source/EscapeGameEditor/Private/ResourceImportToolLibrary.cpp`
  - 路径合法化、递归文件收集、每文件有效目标目录推导、Editor 配置读写；保留现有导入分支。
- Modify: `Source/EscapeGameEditor/Public/ResourceImporterEditorWidget.h`
  - 新文件夹选择按钮绑定、当前源根目录、当前资源类型和目标路径持久化的声明。
- Modify: `Source/EscapeGameEditor/Private/ResourceImporterEditorWidget.cpp`
  - 文件夹选择事件、清单摘要/相对路径显示、切换类型时加载对应路径、关闭/提交/导入时保存路径。
- Modify: `Source/EscapeGameEditor/Private/ResourceImporterWidgetBuilderLibrary.cpp`
  - `SelectFolderButton`、来源按钮行、`SelectedFilesContainer` 与 `ResultLogContainer` 的固定高度包装。
- Modify: `Source/EscapeGameEditor/Private/Tests/ResourceImportToolLibraryTest.cpp`
  - 递归枚举、路径映射和每类型配置键的 Editor Automation Test。
- Modify: `Source/EscapeGameEditor/Private/Tests/ResourceImporterWidgetBuilderLibraryTest.cpp`
  - 新按钮和固定高度容器的 WidgetTree 测试。
- Modify: `Docs/Reference/Guides/resource_importer_euw_setup.md`
  - 更新文件夹模式、目录映射、路径记忆、重新执行构建脚本和手动验收说明。

`EscapeGameEditor.Build.cs` 不预期修改：`DesktopPlatform`、`UnrealEd`、`UMG` 和 `AssetTools` 已是现有依赖。

### Task 1: 为递归导入契约编写 RED 测试

**Files:**
- Modify: `Source/EscapeGameEditor/Private/Tests/ResourceImportToolLibraryTest.cpp`

- [ ] **Step 1: 添加递归文件枚举失败测试与临时目录夹具**

在测试文件的 `#if WITH_DEV_AUTOMATION_TESTS` 区域中加入 `HAL/FileManager.h`、`Misc/FileHelper.h`、`Misc/Paths.h` 和 `Misc/Guid.h`。先写入以下夹具，保证测试只创建和删除自己的精确临时目录：

```cpp
namespace ResourceImportToolLibraryTest
{
    FString MakeUniqueSourceDirectory()
    {
        return FPaths::Combine(
            FPaths::ProjectIntermediateDir(),
            TEXT("ResourceImporterAutomation"),
            FGuid::NewGuid().ToString(EGuidFormats::Digits));
    }

    void DeleteSourceDirectory(const FString& Directory)
    {
        IFileManager::Get().DeleteDirectory(*Directory, false, true);
    }
}
```

加入以下测试骨架：

```cpp
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FResourceImportCollectRecursiveFilesTest,
    "EscapeGame.Editor.ResourceImport.CollectsMatchingFilesRecursively",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FResourceImportCollectRecursiveFilesTest::RunTest(const FString& Parameters)
{
    const FString Root = ResourceImportToolLibraryTest::MakeUniqueSourceDirectory();
    IFileManager::Get().MakeDirectory(*FPaths::Combine(Root, TEXT("Panels")), true);
    FFileHelper::SaveStringToFile(TEXT("png"), *FPaths::Combine(Root, TEXT("Root.png")));
    FFileHelper::SaveStringToFile(TEXT("png"), *FPaths::Combine(Root, TEXT("Panels"), TEXT("Nested.PNG")));
    FFileHelper::SaveStringToFile(TEXT("fbx"), *FPaths::Combine(Root, TEXT("Panels"), TEXT("Ignored.fbx")));

    TArray<FString> Files;
    FString Error;
    const bool bCollected = UResourceImportToolLibrary::CollectFilesRecursively(
        Root, EResourceImportType::UITexture, Files, Error);

    TestTrue(*Error, bCollected);
    TestEqual(TEXT("PNG collection includes only matching files"), Files.Num(), 2);
    ResourceImportToolLibraryTest::DeleteSourceDirectory(Root);
    return true;
}
```

同时添加下列完整断言：

```cpp
TArray<FString> Files;
FString Error;
TestFalse(TEXT("Missing source directory is rejected"),
    UResourceImportToolLibrary::CollectFilesRecursively(
        TEXT("D:/This/Directory/Must/Not/Exist"), EResourceImportType::UITexture, Files, Error));
TestFalse(TEXT("Missing source directory returns an error"), Error.IsEmpty());

const FString EmptyRoot = ResourceImportToolLibraryTest::MakeUniqueSourceDirectory();
IFileManager::Get().MakeDirectory(*EmptyRoot, true);
FFileHelper::SaveStringToFile(TEXT("fbx"), *FPaths::Combine(EmptyRoot, TEXT("OnlyMesh.fbx")));
Error.Reset();
TestFalse(TEXT("Folder without matching PNG files is rejected"),
    UResourceImportToolLibrary::CollectFilesRecursively(
        EmptyRoot, EResourceImportType::UITexture, Files, Error));
TestFalse(TEXT("Empty matching set returns an error"), Error.IsEmpty());
ResourceImportToolLibraryTest::DeleteSourceDirectory(EmptyRoot);
```

- [ ] **Step 2: 添加目标目录映射与配置键隔离的 RED 测试**

在同一测试文件中加入以下断言，固定接口契约：

```cpp
FResourceImportSettings Settings;
Settings.DestinationPath = TEXT("/Game/Imported");
Settings.SourceRootDirectory = TEXT("D:/Art/Stella");

FString MappedDestination;
FString Error;
const bool bMapped = UResourceImportToolLibrary::BuildDestinationPathForSource(
    TEXT("D:/Art/Stella/Panels/Main.png"), Settings, MappedDestination, Error);
TestTrue(*Error, bMapped);
TestEqual(TEXT("Relative source folders are preserved"), MappedDestination, FString(TEXT("/Game/Imported/Panels")));

Settings.SourceRootDirectory.Empty();
const bool bManualMapped = UResourceImportToolLibrary::BuildDestinationPathForSource(
    TEXT("D:/Anywhere/Main.png"), Settings, MappedDestination, Error);
TestTrue(*Error, bManualMapped);
TestEqual(TEXT("Manual files use the configured root directly"), MappedDestination, FString(TEXT("/Game/Imported")));
```

为配置测试添加 `Misc/ConfigCacheIni.h`，并使用以下恢复逻辑，保证测试完成后不得残留测试路径：

```cpp
const FString PreviousUI = UResourceImportToolLibrary::LoadRememberedDestinationPath(
    EResourceImportType::UITexture);
const FString PreviousMesh = UResourceImportToolLibrary::LoadRememberedDestinationPath(
    EResourceImportType::ItemStaticMesh);

UResourceImportToolLibrary::SaveRememberedDestinationPath(
    EResourceImportType::UITexture, TEXT("/Game/UI/Test"));
UResourceImportToolLibrary::SaveRememberedDestinationPath(
    EResourceImportType::ItemStaticMesh, TEXT("/Game/Items/Test"));

TestEqual(TEXT("UI path uses its own config key"),
    UResourceImportToolLibrary::LoadRememberedDestinationPath(EResourceImportType::UITexture),
    FString(TEXT("/Game/UI/Test")));
TestEqual(TEXT("FBX path uses its own config key"),
    UResourceImportToolLibrary::LoadRememberedDestinationPath(EResourceImportType::ItemStaticMesh),
    FString(TEXT("/Game/Items/Test")));

const auto RestoreDestinationPath = [](const EResourceImportType ResourceType, const FString& PreviousPath)
{
    if (!PreviousPath.IsEmpty())
    {
        UResourceImportToolLibrary::SaveRememberedDestinationPath(ResourceType, PreviousPath);
        return;
    }

    const TCHAR* Key = ResourceType == EResourceImportType::UITexture
        ? TEXT("UITextureDestinationPath")
        : TEXT("ItemStaticMeshDestinationPath");
    GConfig->RemoveKey(TEXT("ResourceImporter"), Key, GEditorPerProjectIni);
    GConfig->Flush(false, GEditorPerProjectIni);
};

RestoreDestinationPath(EResourceImportType::UITexture, PreviousUI);
RestoreDestinationPath(EResourceImportType::ItemStaticMesh, PreviousMesh);
```

恢复使用的 section 和 key 与 Task 2 Step 4 必须完全相同。

- [ ] **Step 3: 由用户编译并运行新增测试，确认其因接口尚不存在而失败**

用户关闭 UE 后，在 IDE 编译 `EscapeGameEditor`，随后在 Automation 窗口运行：

```text
EscapeGame.Editor.ResourceImport.CollectsMatchingFilesRecursively
EscapeGame.Editor.ResourceImport.RejectsMissingSourceDirectory
EscapeGame.Editor.ResourceImport.RejectsFolderWithoutMatchingFiles
EscapeGame.Editor.ResourceImport.MapsRelativeSourceDirectories
EscapeGame.Editor.ResourceImport.RemembersDestinationPerResourceType
```

预期：此时先因新 API 尚未声明/实现而不能通过；记录第一个完整错误，不继续追加修改。

### Task 2: 实现目录枚举、路径映射与每类型路径记忆

**Files:**
- Modify: `Source/EscapeGameEditor/Public/ResourceImportToolLibrary.h`
- Modify: `Source/EscapeGameEditor/Private/ResourceImportToolLibrary.cpp`
- Test: `Source/EscapeGameEditor/Private/Tests/ResourceImportToolLibraryTest.cpp`

- [ ] **Step 1: 扩展设置结构和公开测试接口**

在 `FResourceImportSettings` 的 `DestinationPath` 后增加：

```cpp
UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import")
FString SourceRootDirectory;
```

在 `UResourceImportToolLibrary` 的 `public` 区域增加这些 C++ 接口；只有文件对话框接口需要 Blueprint 暴露：

```cpp
UFUNCTION(BlueprintCallable, Category="Editor|Resource Import", meta=(DevelopmentOnly))
static bool OpenResourceDirectoryDialog(FString& OutDirectory);

static bool CollectFilesRecursively(
    const FString& SourceDirectory,
    EResourceImportType ResourceType,
    TArray<FString>& OutFiles,
    FString& OutError);

static bool BuildDestinationPathForSource(
    const FString& SourceFilename,
    const FResourceImportSettings& Settings,
    FString& OutDestinationPath,
    FString& OutError);

static FString LoadRememberedDestinationPath(EResourceImportType ResourceType);
static void SaveRememberedDestinationPath(EResourceImportType ResourceType, const FString& DestinationPath);
```

- [ ] **Step 2: 实现目录选择和递归收集**

在 `.cpp` 的 `#if WITH_EDITOR` 分支中实现目录窗口：

```cpp
bool UResourceImportToolLibrary::OpenResourceDirectoryDialog(FString& OutDirectory)
{
    OutDirectory.Reset();
    IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
    return DesktopPlatform && DesktopPlatform->OpenDirectoryDialog(
        nullptr,
        TEXT("Select Resource Source Folder"),
        FPaths::ProjectDir(),
        OutDirectory);
}
```

`CollectFilesRecursively` 必须：重置输出；用 `IFileManager::Get().DirectoryExists` 拒绝不存在目录；用现有 `GetExpectedExtension` 构造 `*.png` 或 `*.fbx`；调用 `FindFilesRecursive`；使用不区分大小写的扩展名再次过滤；按字母序排序以保证结果与日志稳定；匹配数为零时返回 `false` 和明确错误。非 Editor 分支返回 `false` 和“只能在 Unreal Editor 中收集资源文件”的错误。

- [ ] **Step 3: 实现从源根目录到 `/Game/...` 的安全映射**

在 `ResourceImportTool` 命名空间新增辅助函数：规范化源根目录和文件路径、把源文件变成相对路径、把相对父目录按 `/` 切段、对每一段调用现有 `SanitizeAssetName`。随后按下列逻辑实现 `BuildDestinationPathForSource`：

```cpp
if (Settings.SourceRootDirectory.IsEmpty())
{
    OutDestinationPath = Settings.DestinationPath;
    if (IsValidGameDestinationPath(OutDestinationPath))
    {
        return true;
    }
    OutError = FString::Printf(TEXT("Invalid destination path: %s"), *OutDestinationPath);
    return false;
}

// SourceFilename 必须位于 SourceRootDirectory 中。
// 对每个相对父目录段执行 SanitizeAssetName；空段或非法段返回 false。
// 将合法段依次附加到 Settings.DestinationPath。
// 最终路径必须通过 FPackageName::IsValidLongPackageName。
```

失败时设置包含源文件或无效目录段的 `OutError`。不得从 `SourceRootDirectory` 以外的文件推导路径。

- [ ] **Step 4: 实现每资源类型的 Editor 配置读写**

包含 `Misc/ConfigCacheIni.h`。使用固定且与项目资源无关的配置 section：

```cpp
namespace ResourceImporterConfig
{
    const TCHAR* Section = TEXT("ResourceImporter");
    const TCHAR* UITextureDestinationKey = TEXT("UITextureDestinationPath");
    const TCHAR* ItemStaticMeshDestinationKey = TEXT("ItemStaticMeshDestinationPath");
}
```

`LoadRememberedDestinationPath` 从 `GEditorPerProjectIni` 读取对应 key；没有值或值不是合法 `/Game/...` 路径时返回空字符串。`SaveRememberedDestinationPath` 只在路径有效时调用 `GConfig->SetString`，随后 `GConfig->Flush(false, GEditorPerProjectIni)`。这两个 key 不能共享。

- [ ] **Step 5: 把映射接入每个真实导入任务**

在 `ImportResources` 的每个文件循环中、`CreateUniqueAssetName` 前调用：

```cpp
FString EffectiveDestinationPath;
FString DestinationError;
if (!BuildDestinationPathForSource(SourceFile, Settings, EffectiveDestinationPath, DestinationError))
{
    FileResult.AddMessage(DestinationError);
    ++Result.FailedFileCount;
    continue;
}
```

将后续 `CreateUniqueAssetName` 的前缀和 `ImportTask->DestinationPath` 从 `Settings.DestinationPath` 改为 `EffectiveDestinationPath`。手动文件模式因为 `SourceRootDirectory` 为空，行为必须与改动前完全相同。

- [ ] **Step 6: 由用户编译并运行 Task 1 的 Automation Test**

用户执行 Task 1 列出的五项测试。预期：递归 PNG 枚举只得到 `.png`；无源目录/空匹配返回消息；`Panels/Main.png` 映射到 `/Game/Imported/Panels`；两个资源类型读回不同路径。

### Task 3: 将文件夹选择和路径记忆接入原生 EUW

**Files:**
- Modify: `Source/EscapeGameEditor/Public/ResourceImporterEditorWidget.h`
- Modify: `Source/EscapeGameEditor/Private/ResourceImporterEditorWidget.cpp`

- [ ] **Step 1: 先扩展原生 Widget 的绑定和状态声明**

在头文件增加：

```cpp
class UButton;
class UEditableTextBox;

UPROPERTY(meta=(BindWidget))
TObjectPtr<UButton> SelectFolderButton;

virtual void NativeDestruct() override;

UFUNCTION()
void HandleSelectFolderClicked();

UFUNCTION()
void HandleDestinationPathCommitted(const FText& Text, ETextCommit::Type CommitMethod);

TArray<FString> SelectedSourceFiles;
FString SelectedSourceRootDirectory;
EResourceImportType ActiveResourceType = EResourceImportType::UITexture;

EResourceImportType GetSelectedResourceType() const;
void LoadDestinationPathForActiveType();
void SaveCurrentDestinationPath() const;
void ClearSelection();
```

`SelectedSourceFiles` 只保留一份，删除旧的重复私有声明（若插入位置不同）。

- [ ] **Step 2: 绑定选择文件夹和目标路径提交事件**

在 `NativeConstruct` 中，对 `SelectFolderButton->OnClicked` 与 `DestinationPathTextBox->OnTextCommitted` 使用与既有按钮一致的 `RemoveDynamic` 后 `AddDynamic` 方式。初始化时将 `ActiveResourceType` 设置为当前下拉对应枚举，再调用 `LoadDestinationPathForActiveType`；不能把另一个类型的默认路径保存到错误 key。

`NativeDestruct` 在 `Super::NativeDestruct()` 前调用 `SaveCurrentDestinationPath()`，保证用户编辑后直接关闭窗口也会保留路径。

- [ ] **Step 3: 实现文件夹选择与清单摘要**

`HandleSelectFolderClicked` 的调用顺序必须是：

```cpp
FString SourceDirectory;
if (!UResourceImportToolLibrary::OpenResourceDirectoryDialog(SourceDirectory))
{
    return;
}

TArray<FString> NewFiles;
FString Error;
if (!UResourceImportToolLibrary::CollectFilesRecursively(
        SourceDirectory, GetSelectedResourceType(), NewFiles, Error))
{
    SetResultLog(Error);
    return;
}

SelectedSourceRootDirectory = SourceDirectory;
SelectedSourceFiles = MoveTemp(NewFiles);
RefreshSelectedFilesText();
```

`RefreshSelectedFilesText` 在文件夹模式首行写入“来源目录：…；已收集 N 个文件”，其余行显示相对于 `SelectedSourceRootDirectory` 的路径；手动文件模式首行写入“已选择 N 个文件”，其余行保留现有完整路径。空选择显示“尚未选择文件或文件夹”。

- [ ] **Step 4: 保持两种来源选择和资源类型切换的一致状态**

`HandleSelectFilesClicked` 成功时清空 `SelectedSourceRootDirectory`，再写入新的手动文件数组。新增 `ClearSelection`，同时清空数组、源根目录并刷新文本。

在 `HandleResourceTypeChanged` 中先以旧 `ActiveResourceType` 保存当前目标路径，然后设置新类型，调用 `ClearSelection`，再调用 `LoadDestinationPathForActiveType`。最后保留既有的 FBX 碰撞复选框启用/PNG 禁用逻辑。

`HandleDestinationPathCommitted` 与 `HandleImportClicked` 均调用 `SaveCurrentDestinationPath`；后者还必须设置：

```cpp
Settings.ResourceType = GetSelectedResourceType();
Settings.SourceRootDirectory = SelectedSourceRootDirectory;
```

- [ ] **Step 5: 增强结果日志的逐文件可追踪性**

调整 `BuildImportLog`，在每项成功或失败记录后、各项消息前输出非空的 `AssetName` 与 `ImportedObjectPath`：

```cpp
if (!FileResult.AssetName.IsEmpty())
{
    Log += FString::Printf(TEXT("\n  资产名：%s"), *FileResult.AssetName);
}
if (!FileResult.ImportedObjectPath.IsEmpty())
{
    Log += FString::Printf(TEXT("\n  对象路径：%s"), *FileResult.ImportedObjectPath);
}
```

这补齐现有搭建说明要求的逐项结果信息，不改变批量成功/失败语义。

### Task 4: 重建 EUW 的稳定布局，并增加构建器 RED/GREEN 测试

**Files:**
- Modify: `Source/EscapeGameEditor/Private/Tests/ResourceImporterWidgetBuilderLibraryTest.cpp`
- Modify: `Source/EscapeGameEditor/Private/ResourceImporterWidgetBuilderLibrary.cpp`

- [ ] **Step 1: 为新控件和高度约束添加 RED 断言**

在构建器测试加入 `Components/SizeBox.h`，并在现有 `Blueprint->WidgetTree` 检查块中增加：

```cpp
TestNotNull(TEXT("Folder selection button exists"),
    Blueprint->WidgetTree->FindWidget(TEXT("SelectFolderButton")));

USizeBox* SelectedFilesContainer = Cast<USizeBox>(
    Blueprint->WidgetTree->FindWidget(TEXT("SelectedFilesContainer")));
TestNotNull(TEXT("Selected files have a fixed-height container"), SelectedFilesContainer);
if (SelectedFilesContainer)
{
    TestTrue(TEXT("Selected files container has a positive height override"),
        SelectedFilesContainer->GetHeightOverride() > 0.0f);
}
```

为 `ResultLogContainer` 添加等价断言。保留现有资产删除逻辑。

- [ ] **Step 2: 由用户编译并运行构建器测试，确认新断言先失败**

用户在关闭 UE 后编译 `EscapeGameEditor`，在 Automation 窗口运行：

```text
EscapeGame.Editor.ResourceImport.BuildsFunctionalResourceImporterWidget
```

预期：在构建器尚未新增控件前，`SelectFolderButton` 和两个容器断言失败。

- [ ] **Step 3: 生成来源按钮行和固定高度容器**

在构建器实现中包含 `Components/SizeBox.h`。新增辅助函数：

```cpp
USizeBox* MakeFixedHeightContainer(
    UWidgetTree* WidgetTree,
    const FName Name,
    UWidget* Child,
    const float Height)
{
    USizeBox* Container = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), Name);
    Container->SetHeightOverride(Height);
    Container->AddChild(Child);
    return Container;
}
```

把旧的单独 `SelectFilesButton` 替换为 `Row_SourceSelection` 水平行，其中包含保留原变量名的 `SelectFilesButton` 和新变量 `SelectFolderButton`，按钮文字分别为“选择文件”和“选择文件夹”。

把 `SelectedFilesText` 用名为 `SelectedFilesContainer`、高度 `220.0f` 的 `USizeBox` 包装后再传入 `AddRow`。同理将 `ResultLogText` 用 `ResultLogContainer`、高度 `240.0f` 包装。文本框本身保持原变量名和 `bIsVariable = true`，以保证 `BindWidget` 不变。不得把这些容器放进 `ItemGrid` 或其他运行时会被清空的容器。

- [ ] **Step 4: 由用户编译、重建 EUW 并运行构建器测试**

用户关闭 UE 后编译 `EscapeGameEditor`，重启 UE，执行：

```text
Tools -> Execute Python Script -> Tools/Editor/create_resource_importer_euw.py
```

随后运行构建器测试。预期：测试通过；Designer 中有“选择文件”“选择文件夹”两个按钮，文件清单和日志区域高度固定。

### Task 5: 更新操作指南并进行用户手动验收

**Files:**
- Modify: `Docs/Reference/Guides/resource_importer_euw_setup.md`

- [ ] **Step 1: 更新控件清单和两条来源工作流**

在控件表新增 `SelectFolderButton`。增加“手动文件模式”和“递归文件夹模式”两节：前者描述现有多选；后者描述目录选择、按当前类型过滤、相对目录映射和不保存外部源目录。

加入明确示例：

```text
源根目录：E:/Art/Stella
目标根目录：/Game/UI/Stella
E:/Art/Stella/Panels/Main.png
  -> /Game/UI/Stella/Panels/T_Main
```

- [ ] **Step 2: 记录路径记忆、稳定布局和验证边界**

说明 UI PNG 与道具 FBX 各自保存最近目标路径，目标路径仍可随时手动改写；说明文件清单、结果日志固定高度且内部滚动。明确工具不会保存外部磁盘目录、不会切 Sprite Sheet、不会自动装配 Widget，也不会覆盖同名资产。

- [ ] **Step 3: 由用户执行一次真实 PNG 递归导入验收**

用户在 EUW 中执行：选择 `UI PNG` -> 选择文件夹 -> 选择任意含多层 PNG 子目录的源目录 -> 输入一个可写的 `/Game/...` 根目录 -> 点击导入资源。

预期：文件清单再长也不会把“导入资源”挤出窗口；Content Browser 的子目录结构与源目录对应；日志显示每项的源文件、资产名、对象路径和失败原因（若有）。

- [ ] **Step 4: 由用户验证路径记忆与手动文件回归**

用户为 UI PNG 与道具 FBX 输入两个不同合法目标路径，分别提交或导入一次，关闭并重开 EUW 后切换类型。

预期：每种类型恢复自己的路径。随后用“选择文件”手动选择两个 PNG 并导入，预期：仍进入手动填写的目标根目录，不创建源目录映射层级。

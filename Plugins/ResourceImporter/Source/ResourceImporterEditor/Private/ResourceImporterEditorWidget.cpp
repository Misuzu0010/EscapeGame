#include "ResourceImporterEditorWidget.h"

#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Misc/Paths.h"
#include "ResourceImportToolLibrary.h"

namespace ResourceImporterWidgetText
{
	const FString UITexture = TEXT("UI PNG");
	const FString ItemStaticMesh = TEXT("道具 FBX");
	constexpr int32 MaxDisplayedSelectedFiles = 200;
	constexpr int32 MaxDisplayedImportFileResults = 200;

	FString BuildRelativeDisplayPath(const FString& SourceFile, const FString& SourceRootDirectory)
	{
		if (SourceRootDirectory.IsEmpty())
		{
			return SourceFile;
		}

		FString NormalizedSourceFile = SourceFile;
		FString NormalizedSourceRoot = SourceRootDirectory;
		FPaths::NormalizeFilename(NormalizedSourceFile);
		FPaths::NormalizeFilename(NormalizedSourceRoot);
		if (!NormalizedSourceRoot.EndsWith(TEXT("/")))
		{
			NormalizedSourceRoot.AppendChar(TEXT('/'));
		}

		return NormalizedSourceFile.StartsWith(NormalizedSourceRoot, ESearchCase::IgnoreCase)
			? NormalizedSourceFile.Mid(NormalizedSourceRoot.Len())
			: SourceFile;
	}

	EResourceImportNamingRule GetNamingRule(const FString& SelectedOption)
	{
		if (SelectedOption == TEXT("保留源文件名"))
		{
			return EResourceImportNamingRule::KeepSourceName;
		}
		if (SelectedOption == TEXT("自定义前缀"))
		{
			return EResourceImportNamingRule::CustomPrefix;
		}
		if (SelectedOption == TEXT("类型 + 自定义前缀"))
		{
			return EResourceImportNamingRule::TypeAndCustomPrefix;
		}

		return EResourceImportNamingRule::TypePrefix;
	}

	FString BuildImportLog(const FResourceImportBatchResult& Result)
	{
		const int32 DisplayedFileResultCount = FMath::Min(
			Result.FileResults.Num(),
			MaxDisplayedImportFileResults);
		FString Log;
		Log.Reserve(256 + DisplayedFileResultCount * 256);
		if (Result.FileResults.IsEmpty()
			&& Result.ImportedFileCount == 0
			&& Result.FailedFileCount == 0)
		{
			Log.Append(TEXT("导入未执行：批次校验失败或没有可导入文件。"));
		}
		else
		{
			Log.Appendf(
				TEXT("导入完成。成功：%d，失败：%d。"),
				Result.ImportedFileCount,
				Result.FailedFileCount);
		}

		for (const FString& Message : Result.Messages)
		{
			Log.Appendf(TEXT("\n%s"), *Message);
		}

		for (int32 FileResultIndex = 0; FileResultIndex < DisplayedFileResultCount; ++FileResultIndex)
		{
			const FResourceImportFileResult& FileResult = Result.FileResults[FileResultIndex];
			Log.Appendf(TEXT("\n[%s] %s"),
				FileResult.bSucceeded ? TEXT("成功") : TEXT("失败"),
				*FileResult.SourceFilename);
			if (!FileResult.AssetName.IsEmpty())
			{
				Log.Appendf(TEXT("\n  资产名：%s"), *FileResult.AssetName);
			}
			if (!FileResult.ImportedObjectPath.IsEmpty())
			{
				Log.Appendf(TEXT("\n  对象路径：%s"), *FileResult.ImportedObjectPath);
			}
			for (const FString& Message : FileResult.Messages)
			{
				Log.Appendf(TEXT("\n  - %s"), *Message);
			}
		}

		if (Result.FileResults.Num() > DisplayedFileResultCount)
		{
			Log.Appendf(
				TEXT("\n……其余 %d 项已省略；完整后端结果已生成，但 EUW 显示已截断。"),
				Result.FileResults.Num() - DisplayedFileResultCount);
		}

		return Log;
	}
}

void UResourceImporterEditorWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (SelectFilesButton)
	{
		SelectFilesButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleSelectFilesClicked);
		SelectFilesButton->OnClicked.AddDynamic(this, &ThisClass::HandleSelectFilesClicked);
	}

	if (SelectFolderButton)
	{
		SelectFolderButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleSelectFolderClicked);
		SelectFolderButton->OnClicked.AddDynamic(this, &ThisClass::HandleSelectFolderClicked);
	}

	if (ImportButton)
	{
		ImportButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleImportClicked);
		ImportButton->OnClicked.AddDynamic(this, &ThisClass::HandleImportClicked);
	}

	if (ResourceTypeComboBox)
	{
		ResourceTypeComboBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleResourceTypeChanged);
		ResourceTypeComboBox->OnSelectionChanged.AddDynamic(this, &ThisClass::HandleResourceTypeChanged);
	}

	if (DestinationPathTextBox)
	{
		DestinationPathTextBox->OnTextCommitted.RemoveDynamic(this, &ThisClass::HandleDestinationPathCommitted);
		DestinationPathTextBox->OnTextCommitted.AddDynamic(this, &ThisClass::HandleDestinationPathCommitted);
	}

	DesignerDestinationPath = DestinationPathTextBox ? DestinationPathTextBox->GetText().ToString() : FString();
	ActiveResourceType = GetSelectedResourceType();
	LoadDestinationPathForActiveType();
	ClearSelection();

	const bool bImportingStaticMeshes = IsImportingStaticMeshes();
	if (GenerateCollisionCheckBox)
	{
		GenerateCollisionCheckBox->SetIsEnabled(bImportingStaticMeshes);
	}

	SetResultLog(bImportingStaticMeshes
		? TEXT("当前类型：道具 FBX。选择文件或文件夹将只显示 .fbx；可配置自动生成碰撞。")
		: TEXT("当前类型：UI PNG。选择文件或文件夹将只显示 .png。"));
}

void UResourceImporterEditorWidget::NativeDestruct()
{
	SaveCurrentDestinationPath();

	Super::NativeDestruct();
}

void UResourceImporterEditorWidget::HandleSelectFilesClicked()
{
	TArray<FString> NewFiles;
	const EResourceImportType ResourceType = GetSelectedResourceType();

	if (UResourceImportToolLibrary::OpenResourceFileDialog(ResourceType, NewFiles))
	{
		SelectedSourceRootDirectory.Reset();
		SelectedSourceFiles = MoveTemp(NewFiles);
		RefreshSelectedFilesText();
		SetResultLog(FString::Printf(TEXT("已选择 %d 个文件。"), SelectedSourceFiles.Num()));
	}
}

void UResourceImporterEditorWidget::HandleSelectFolderClicked()
{
	FString SourceDirectory;
	if (!UResourceImportToolLibrary::OpenResourceDirectoryDialog(SourceDirectory))
	{
		SetResultLog(TEXT("未选择来源文件夹。"));
		return;
	}

	TArray<FString> NewFiles;
	FString Error;
	if (!UResourceImportToolLibrary::CollectFilesRecursively(
		SourceDirectory,
		GetSelectedResourceType(),
		NewFiles,
		Error))
	{
		SetResultLog(FString::Printf(TEXT("选择来源文件夹失败：%s"), *Error));
		return;
	}

	SelectedSourceRootDirectory = MoveTemp(SourceDirectory);
	SelectedSourceFiles = MoveTemp(NewFiles);
	RefreshSelectedFilesText();
	SetResultLog(FString::Printf(
		TEXT("已从来源目录收集 %d 个文件：%s"),
		SelectedSourceFiles.Num(),
		*SelectedSourceRootDirectory));
}

void UResourceImporterEditorWidget::HandleDestinationPathCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	SaveCurrentDestinationPath();
}

void UResourceImporterEditorWidget::HandleImportClicked()
{
	FResourceImportSettings Settings;
	Settings.ResourceType = GetSelectedResourceType();
	Settings.DestinationPath = DestinationPathTextBox ? DestinationPathTextBox->GetText().ToString() : FString();
	Settings.SourceRootDirectory = SelectedSourceRootDirectory;
	Settings.NamingRule = NamingRuleComboBox
		? ResourceImporterWidgetText::GetNamingRule(NamingRuleComboBox->GetSelectedOption())
		: EResourceImportNamingRule::TypePrefix;
	Settings.CustomPrefix = CustomPrefixTextBox ? CustomPrefixTextBox->GetText().ToString() : FString();
	Settings.bGenerateMissingCollision = IsImportingStaticMeshes()
		&& GenerateCollisionCheckBox
		&& GenerateCollisionCheckBox->IsChecked();

	SaveCurrentDestinationPath();
	SetResultLog(ResourceImporterWidgetText::BuildImportLog(
		UResourceImportToolLibrary::ImportResources(SelectedSourceFiles, Settings)));
}

void UResourceImporterEditorWidget::HandleResourceTypeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	SaveCurrentDestinationPath();
	ActiveResourceType = SelectedItem == ResourceImporterWidgetText::ItemStaticMesh
		? EResourceImportType::ItemStaticMesh
		: EResourceImportType::UITexture;
	ClearSelection();
	LoadDestinationPathForActiveType();

	const bool bImportingStaticMeshes = SelectedItem == ResourceImporterWidgetText::ItemStaticMesh;
	if (GenerateCollisionCheckBox)
	{
		GenerateCollisionCheckBox->SetIsEnabled(bImportingStaticMeshes);
	}

	SetResultLog(bImportingStaticMeshes
		? TEXT("当前类型：道具 FBX。选择文件或文件夹将只显示 .fbx；可配置自动生成碰撞。")
		: TEXT("当前类型：UI PNG。选择文件或文件夹将只显示 .png。"));
}

EResourceImportType UResourceImporterEditorWidget::GetSelectedResourceType() const
{
	return ResourceTypeComboBox
		&& ResourceTypeComboBox->GetSelectedOption() == ResourceImporterWidgetText::ItemStaticMesh
		? EResourceImportType::ItemStaticMesh
		: EResourceImportType::UITexture;
}

void UResourceImporterEditorWidget::LoadDestinationPathForActiveType()
{
	if (!DestinationPathTextBox)
	{
		return;
	}

	const FString RememberedDestinationPath = UResourceImportToolLibrary::LoadRememberedDestinationPath(ActiveResourceType);
	if (!RememberedDestinationPath.IsEmpty())
	{
		DestinationPathTextBox->SetText(FText::FromString(RememberedDestinationPath));
	}
	else
	{
		DestinationPathTextBox->SetText(FText::FromString(DesignerDestinationPath));
	}
}

void UResourceImporterEditorWidget::SaveCurrentDestinationPath() const
{
	if (DestinationPathTextBox)
	{
		UResourceImportToolLibrary::SaveRememberedDestinationPath(
			ActiveResourceType,
			DestinationPathTextBox->GetText().ToString());
	}
}

void UResourceImporterEditorWidget::ClearSelection()
{
	SelectedSourceRootDirectory.Reset();
	SelectedSourceFiles.Reset();
	RefreshSelectedFilesText();
}

bool UResourceImporterEditorWidget::IsImportingStaticMeshes() const
{
	return GetSelectedResourceType() == EResourceImportType::ItemStaticMesh;
}

void UResourceImporterEditorWidget::RefreshSelectedFilesText()
{
	if (!SelectedFilesText)
	{
		return;
	}

	if (SelectedSourceFiles.IsEmpty())
	{
		SelectedFilesText->SetText(FText::FromString(TEXT("尚未选择文件或文件夹")));
		return;
	}

	const int32 DisplayedFileCount = FMath::Min(
		SelectedSourceFiles.Num(),
		ResourceImporterWidgetText::MaxDisplayedSelectedFiles);
	FString SelectedFilesSummary;
	SelectedFilesSummary.Reserve(256 + DisplayedFileCount * 160);
	if (!SelectedSourceRootDirectory.IsEmpty())
	{
		SelectedFilesSummary.Appendf(
			TEXT("来源目录：%s；已收集 %d 个文件："),
			*SelectedSourceRootDirectory,
			SelectedSourceFiles.Num());

		for (int32 FileIndex = 0; FileIndex < DisplayedFileCount; ++FileIndex)
		{
			SelectedFilesSummary.Appendf(
				TEXT("\n%s"),
				*ResourceImporterWidgetText::BuildRelativeDisplayPath(
					SelectedSourceFiles[FileIndex],
					SelectedSourceRootDirectory));
		}
	}
	else
	{
		SelectedFilesSummary.Appendf(TEXT("已选择 %d 个文件："), SelectedSourceFiles.Num());
		for (int32 FileIndex = 0; FileIndex < DisplayedFileCount; ++FileIndex)
		{
			SelectedFilesSummary.Appendf(TEXT("\n%s"), *SelectedSourceFiles[FileIndex]);
		}
	}

	if (SelectedSourceFiles.Num() > DisplayedFileCount)
	{
		SelectedFilesSummary.Appendf(
			TEXT("\n……其余 %d 项已省略，仍会全部导入。"),
			SelectedSourceFiles.Num() - DisplayedFileCount);
	}

	SelectedFilesText->SetText(FText::FromString(SelectedFilesSummary));
}

void UResourceImporterEditorWidget::SetResultLog(const FString& Text) const
{
	if (ResultLogText)
	{
		ResultLogText->SetText(FText::FromString(Text));
	}
}

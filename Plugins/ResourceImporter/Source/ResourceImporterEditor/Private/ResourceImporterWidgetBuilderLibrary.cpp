#include "ResourceImporterWidgetBuilderLibrary.h"

#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "EditorUtilityWidget.h"
#include "EditorUtilityWidgetBlueprint.h"
#include "EditorUtilityWidgetBlueprintFactory.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "ResourceImporterEditorWidget.h"

namespace ResourceImporterWidgetBuilder
{
	UTextBlock* MakeText(UWidgetTree* WidgetTree, const FName Name, const FString& Text)
	{
		UTextBlock* Widget = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Widget->SetText(FText::FromString(Text));
		return Widget;
	}

	void AddRow(UWidgetTree* WidgetTree, UVerticalBox* Root, const FName RowName, const FString& Label, UWidget* Field)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), RowName);
		Row->AddChildToHorizontalBox(MakeText(WidgetTree, *FString::Printf(TEXT("Label_%s"), *RowName.ToString()), Label));
		Row->AddChildToHorizontalBox(Field);
		Root->AddChildToVerticalBox(Row);
	}

	UButton* MakeButton(UWidgetTree* WidgetTree, const FName Name, const FString& Caption)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Button->bIsVariable = true;
		Button->SetContent(MakeText(WidgetTree, *FString::Printf(TEXT("Label_%s"), *Name.ToString()), Caption));
		return Button;
	}

	USizeBox* MakeFixedHeightContainer(UWidgetTree* WidgetTree, const FName Name, UWidget* Child, const float Height)
	{
		USizeBox* Container = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), Name);
		Container->SetHeightOverride(Height);
		Container->SetContent(Child);
		return Container;
	}
}

bool UResourceImporterWidgetBuilderLibrary::BuildResourceImporterWidget()
{
	FString Error;
	const bool bSucceeded = BuildResourceImporterWidgetAtPath(
		TEXT("/ResourceImporter/EditorTools"),
		TEXT("EUW_ResourceImporter"),
		Error);

	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("Resource importer widget build failed: %s"), *Error);
	}

	return bSucceeded;
}

bool UResourceImporterWidgetBuilderLibrary::BuildResourceImporterWidgetAtPath(
	const FString& AssetDirectory,
	const FString& AssetName,
	FString& OutError)
{
	const bool bIsGamePath = AssetDirectory.StartsWith(TEXT("/Game/"));
	const bool bIsPluginPath = AssetDirectory.StartsWith(TEXT("/ResourceImporter/"));
	if (!FPackageName::IsValidLongPackageName(AssetDirectory) || (!bIsGamePath && !bIsPluginPath))
	{
		OutError = FString::Printf(TEXT("Invalid asset directory: %s"), *AssetDirectory);
		return false;
	}

	if (AssetName.IsEmpty())
	{
		OutError = TEXT("Asset name cannot be empty.");
		return false;
	}

	const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *AssetDirectory, *AssetName, *AssetName);
	UEditorUtilityWidgetBlueprint* Blueprint = LoadObject<UEditorUtilityWidgetBlueprint>(nullptr, *ObjectPath);
	if (!Blueprint)
	{
		UEditorUtilityWidgetBlueprintFactory* Factory = NewObject<UEditorUtilityWidgetBlueprintFactory>();
		Factory->ParentClass = UResourceImporterEditorWidget::StaticClass();

		IAssetTools& AssetTools = FAssetToolsModule::GetModule().Get();
		Blueprint = Cast<UEditorUtilityWidgetBlueprint>(AssetTools.CreateAsset(
			AssetName,
			AssetDirectory,
			UEditorUtilityWidgetBlueprint::StaticClass(),
			Factory));
	}

	if (!Blueprint)
	{
		OutError = FString::Printf(TEXT("Could not create Editor Utility Widget Blueprint: %s"), *ObjectPath);
		return false;
	}

	if (Blueprint->ParentClass != UResourceImporterEditorWidget::StaticClass())
	{
		Blueprint->Modify();
		Blueprint->ParentClass = UResourceImporterEditorWidget::StaticClass();
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	}

	Blueprint->Modify();
	UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
	Blueprint->WidgetTree = WidgetTree;
	UScrollBox* RootScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RootScrollBox"));
	WidgetTree->RootWidget = RootScrollBox;
	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Root"));
	RootScrollBox->AddChild(Root);

	Root->AddChildToVerticalBox(ResourceImporterWidgetBuilder::MakeText(WidgetTree, TEXT("Title"), TEXT("资源导入器")));
	Root->AddChildToVerticalBox(ResourceImporterWidgetBuilder::MakeText(WidgetTree, TEXT("Description"), TEXT("批量导入 UI PNG 或道具 FBX；FBX 材质处理将在后续扩展。")));

	UComboBoxString* ResourceType = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("ResourceTypeComboBox"));
	ResourceType->bIsVariable = true;
	ResourceType->AddOption(TEXT("UI PNG"));
	ResourceType->AddOption(TEXT("道具 FBX"));
	ResourceType->SetSelectedOption(TEXT("UI PNG"));
	ResourceImporterWidgetBuilder::AddRow(WidgetTree, Root, TEXT("Row_ResourceType"), TEXT("资源类型"), ResourceType);

	UHorizontalBox* SourceSelection = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Row_SourceSelection"));
	SourceSelection->AddChildToHorizontalBox(ResourceImporterWidgetBuilder::MakeButton(WidgetTree, TEXT("SelectFilesButton"), TEXT("选择文件")));
	SourceSelection->AddChildToHorizontalBox(ResourceImporterWidgetBuilder::MakeButton(WidgetTree, TEXT("SelectFolderButton"), TEXT("选择文件夹")));
	Root->AddChildToVerticalBox(SourceSelection);

	UMultiLineEditableTextBox* SelectedFiles = WidgetTree->ConstructWidget<UMultiLineEditableTextBox>(UMultiLineEditableTextBox::StaticClass(), TEXT("SelectedFilesText"));
	SelectedFiles->bIsVariable = true;
	SelectedFiles->SetText(FText::FromString(TEXT("尚未选择文件")));
	ResourceImporterWidgetBuilder::AddRow(
		WidgetTree,
		Root,
		TEXT("Row_SelectedFiles"),
		TEXT("已选文件"),
		ResourceImporterWidgetBuilder::MakeFixedHeightContainer(WidgetTree, TEXT("SelectedFilesContainer"), SelectedFiles, 220.0f));

	UEditableTextBox* DestinationPath = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("DestinationPathTextBox"));
	DestinationPath->bIsVariable = true;
	DestinationPath->SetHintText(FText::FromString(TEXT("/Game/...")));
	ResourceImporterWidgetBuilder::AddRow(WidgetTree, Root, TEXT("Row_DestinationPath"), TEXT("目标目录"), DestinationPath);

	UComboBoxString* NamingRule = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("NamingRuleComboBox"));
	NamingRule->bIsVariable = true;
	NamingRule->AddOption(TEXT("保留源文件名"));
	NamingRule->AddOption(TEXT("类型前缀"));
	NamingRule->AddOption(TEXT("自定义前缀"));
	NamingRule->AddOption(TEXT("类型 + 自定义前缀"));
	NamingRule->SetSelectedOption(TEXT("类型前缀"));
	ResourceImporterWidgetBuilder::AddRow(WidgetTree, Root, TEXT("Row_NamingRule"), TEXT("命名规则"), NamingRule);

	UEditableTextBox* CustomPrefix = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("CustomPrefixTextBox"));
	CustomPrefix->bIsVariable = true;
	CustomPrefix->SetText(FText::FromString(TEXT("UI")));
	ResourceImporterWidgetBuilder::AddRow(WidgetTree, Root, TEXT("Row_CustomPrefix"), TEXT("自定义前缀"), CustomPrefix);

	UCheckBox* GenerateCollision = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("GenerateCollisionCheckBox"));
	GenerateCollision->bIsVariable = true;
	GenerateCollision->SetIsChecked(true);
	ResourceImporterWidgetBuilder::AddRow(WidgetTree, Root, TEXT("Row_GenerateCollision"), TEXT("生成缺失碰撞（FBX）"), GenerateCollision);

	Root->AddChildToVerticalBox(ResourceImporterWidgetBuilder::MakeButton(WidgetTree, TEXT("ImportButton"), TEXT("导入资源")));

	UMultiLineEditableTextBox* ResultLog = WidgetTree->ConstructWidget<UMultiLineEditableTextBox>(UMultiLineEditableTextBox::StaticClass(), TEXT("ResultLogText"));
	ResultLog->bIsVariable = true;
	ResultLog->SetText(FText::FromString(TEXT("导入结果会显示在这里")));
	ResourceImporterWidgetBuilder::AddRow(
		WidgetTree,
		Root,
		TEXT("Row_ResultLog"),
		TEXT("结果日志"),
		ResourceImporterWidgetBuilder::MakeFixedHeightContainer(WidgetTree, TEXT("ResultLogContainer"), ResultLog, 240.0f));

	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Blueprint->GetOutermost());
	if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
	{
		OutError = FString::Printf(TEXT("Could not save asset: %s"), *ObjectPath);
		return false;
	}

	return true;
}

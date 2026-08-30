#pragma once

#include "CoreMinimal.h"
#include "EditorUtilityWidget.h"
#include "Types/SlateEnums.h"

#include "ResourceImporterEditorWidget.generated.h"

class UButton;
class UCheckBox;
class UComboBoxString;
class UEditableTextBox;
class UMultiLineEditableTextBox;
enum class EResourceImportType : uint8;

UCLASS()
class RESOURCEIMPORTEREDITOR_API UResourceImporterEditorWidget : public UEditorUtilityWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UComboBoxString> ResourceTypeComboBox;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> SelectFilesButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> SelectFolderButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UMultiLineEditableTextBox> SelectedFilesText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UEditableTextBox> DestinationPathTextBox;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UComboBoxString> NamingRuleComboBox;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UEditableTextBox> CustomPrefixTextBox;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCheckBox> GenerateCollisionCheckBox;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> ImportButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UMultiLineEditableTextBox> ResultLogText;

	UFUNCTION()
	void HandleSelectFilesClicked();

	UFUNCTION()
	void HandleSelectFolderClicked();

	UFUNCTION()
	void HandleDestinationPathCommitted(const FText& Text, ETextCommit::Type CommitMethod);

	UFUNCTION()
	void HandleImportClicked();

	UFUNCTION()
	void HandleResourceTypeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

private:
	FString DesignerDestinationPath;
	FString SelectedSourceRootDirectory;
	TArray<FString> SelectedSourceFiles;
	EResourceImportType ActiveResourceType = static_cast<EResourceImportType>(0);

	EResourceImportType GetSelectedResourceType() const;
	void LoadDestinationPathForActiveType();
	void SaveCurrentDestinationPath() const;
	void ClearSelection();
	bool IsImportingStaticMeshes() const;
	void RefreshSelectedFilesText();
	void SetResultLog(const FString& Text) const;
};

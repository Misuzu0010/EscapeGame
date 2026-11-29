#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "CharacterAttributeRowWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;

/**
 * Native parent for one static character-attribute row in the Designer tree.
 *
 * Runtime attributes are not read here. The Builder stores preview values only so the
 * reusable child WBP is intelligible in the UMG Designer.
 */
UCLASS()
class ESCAPEGAME_API UCharacterAttributeRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character Attributes|Appearance", meta = (DisplayName = "属性行皮肤纹理"))
	TObjectPtr<UTexture2D> RowSkinTexture;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character Attributes|Preview", meta = (DisplayName = "预览属性名称"))
	FText PreviewAttributeName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character Attributes|Preview", meta = (DisplayName = "预览属性数值"))
	FText PreviewAttributeValue;

protected:
	virtual void NativePreConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_RowSkin;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_AttributeName;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_AttributeValue;
};

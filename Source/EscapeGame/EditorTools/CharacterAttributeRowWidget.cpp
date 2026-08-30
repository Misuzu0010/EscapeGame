#include "EditorTools/CharacterAttributeRowWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

void UCharacterAttributeRowWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	if (Image_RowSkin)
	{
		Image_RowSkin->SetBrushFromTexture(RowSkinTexture);
		Image_RowSkin->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (Text_AttributeName)
	{
		Text_AttributeName->SetText(PreviewAttributeName);
	}

	if (Text_AttributeValue)
	{
		Text_AttributeValue->SetText(PreviewAttributeValue);
	}
}

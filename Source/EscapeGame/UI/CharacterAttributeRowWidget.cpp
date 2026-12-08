#include "UI/CharacterAttributeRowWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "UI/EscapeUIStyleTokens.h"

void UCharacterAttributeRowWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	if (Image_RowSkin)
	{
		if (RowSkinTexture)
		{
			Image_RowSkin->SetBrush(EscapeUIv2::MakeNineSliceBrush2x(RowSkinTexture, 40.f, 0.f, 60.f, 0.f));
		}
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

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "CharacterEquipmentSlotWidget.generated.h"

class UImage;
class UTexture2D;

/**
 * Native parent for the static character-equipment-slot Designer tree.
 *
 * It only applies the serialized visual defaults supplied by the Builder. Equipment
 * ownership, item icons, rarity selection, and interaction are intentionally outside
 * this widget.
 */
UCLASS()
class ESCAPEGAME_API UCharacterEquipmentSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character Attributes|Appearance", meta = (DisplayName = "装备槽占位纹理"))
	TObjectPtr<UTexture2D> SlotPlaceholderTexture;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character Attributes|Appearance", meta = (DisplayName = "装备槽稀有度边框纹理"))
	TObjectPtr<UTexture2D> SlotRarityFrameTexture;

protected:
	virtual void NativePreConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_RarityFrame;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SlotTypePlaceholder;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_ItemIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SelectionHighlight;
};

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

	/** 更新槽位的运行时展示状态：支持显示已装备图标/提示或将未开放槽位标记为清晰锁定占位态。 */
	UFUNCTION(BlueprintCallable, Category = "Character Attributes")
	void SetEquippedVisual(UTexture2D* InItemIcon, const FText& InTooltipText, bool bInHighlighted = false, bool bInLockedPlaceholder = false);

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

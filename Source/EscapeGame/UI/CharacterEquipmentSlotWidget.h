#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Equipment/EscapeEquipmentTypes.h"

#include "CharacterEquipmentSlotWidget.generated.h"

class UButton;
class UImage;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCharacterEquipmentSlotAction, EEquipmentSlot, EquipmentSlot);

/**
 * 角色属性菜单单个装备槽原生父类（对应 WBP_EquipmentSlot）。
 * 负责槽位图标、稀有度边框、选中描边以及左/右键交互转发，不持有装备业务状态。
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

	/** 左键点击槽位按钮时广播，通知菜单执行交互或卸下。 */
	UPROPERTY(BlueprintAssignable, Category = "Character Attributes", meta = (DisplayName = "槽位左键点击事件"))
	FOnCharacterEquipmentSlotAction OnSlotClicked;

	/** 右键点击槽位区域时广播，通知菜单快捷卸下装备。 */
	UPROPERTY(BlueprintAssignable, Category = "Character Attributes", meta = (DisplayName = "槽位右键点击事件"))
	FOnCharacterEquipmentSlotAction OnSlotRightClicked;

	/** 绑定该控件代表的逻辑装备槽位。 */
	UFUNCTION(BlueprintCallable, Category = "Character Attributes")
	void BindEquipmentSlot(EEquipmentSlot InSlot);

	/** 返回当前绑定的逻辑装备槽位。 */
	UFUNCTION(BlueprintPure, Category = "Character Attributes")
	EEquipmentSlot GetBoundEquipmentSlot() const { return BoundEquipmentSlot; }

	/** 更新槽位的运行时展示状态：支持显示已装备图标/稀有度色调/提示或锁定占位态。 */
	UFUNCTION(BlueprintCallable, Category = "Character Attributes")
	void SetEquippedVisual(
		UTexture2D* InItemIcon,
		const FText& InTooltipText,
		bool bInHighlighted = false,
		bool bInLockedPlaceholder = false,
		FLinearColor InRarityTint = FLinearColor::White);

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_RarityFrame;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SlotTypePlaceholder;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_ItemIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SelectionHighlight;

	/** 可选未解锁/锁定槽位斜纹叠加层（T_Char_EqSlot_LockedOverlay）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_LockedOverlay;

private:
	/** 处理内部 Button_Slot 点击并附带当前槽位枚举广播。 */
	UFUNCTION()
	void HandleSlotButtonClicked();

	/** 当前控件映射的装备槽位枚举。 */
	UPROPERTY(Transient)
	EEquipmentSlot BoundEquipmentSlot = EEquipmentSlot::None;

	/** 缓存内部槽位按钮，确保 NativeDestruct 对称解绑。 */
	TWeakObjectPtr<UButton> CachedSlotButton;
};

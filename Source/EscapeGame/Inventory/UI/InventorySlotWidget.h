#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/ItemData.h"
#include "Styling/SlateTypes.h"
#include "InventorySlotWidget.generated.h"

class UImage;
class UTextBlock;
class UButton;
class UInventoryComponent;
class UItemToolTipWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnInventorySlotSelected, int32, SlotIndex);

/** 菜单使用选择模式，快捷栏使用直接使用模式；两者共用格子显示和拖拽。 */
UCLASS()
class ESCAPEGAME_API UInventorySlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void SetItem(const FItemStack& NewItem);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void InitSlot(UInventoryComponent* InComp, int32 Index);

	/** 归还对象池时清除数据、外部委托及交互状态，保留提示控件供复用。 */
	void ResetForPool();
	/** 拖拽以绑定版本识别来源，避免旧操作修改已回收重用的格子。 */
	uint32 GetBindingRevision() const { return BindingRevision; }

	void SetSelectionMode(bool bInSelectOnly);
	void SetSelected(bool bInSelected);
	void SetDragging(bool bInDragging);
	void SetShortcutNumber(int32 Number);

	/** 菜单监听此事件更新详情，格子不直接持有菜单。 */
	UPROPERTY(BlueprintAssignable, Category = "Inventory", meta = (DisplayName = "格子选中事件"))
	FOnInventorySlotSelected OnSlotSelected;

protected:
	/** 物品图标；保持非命中状态，避免挡住按钮和拖放。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> IconImage;

	/** 堆叠数量。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CountText;

	/** 格子按钮。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SlotButton;

	/** 可选稀有度描边叠加层（T_HUD_Slot_Rarity_*）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_RarityFrame;

	/** 可选玩家收藏星标图标（T_Menu_Icon_MarkStar）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_MarkStar;

	/** 可选快捷栏外置序号铭牌容器（1..5 快捷栏时显示，背包网格内隐藏）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> KeyBadgeContainer;

	/** 可选快捷栏序号文本（1..5）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyBadgeText;

	/** 对应组件的真实槽位，不使用排序后的显示下标。 */
	UPROPERTY(BlueprintReadOnly, Category = "Inventory", meta = (DisplayName = "背包槽位索引"))
	int32 SlotIndex = INDEX_NONE;

	/** 当前显示快照。 */
	UPROPERTY()
	FItemStack CurrentItem;

	/** 所属背包组件弱引用。 */
	UPROPERTY(BlueprintReadOnly, Category = "Inventory", meta = (DisplayName = "所属背包组件"))
	TWeakObjectPtr<UInventoryComponent> OwnerComponent;

	/** 可选的自定义提示控件；缺省时使用文字提示。 */
	UPROPERTY(EditDefaultsOnly, Category = "Tooltip", meta = (DisplayName = "物品提示控件类"))
	TSubclassOf<UItemToolTipWidget> TooltipClass;

	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;
	virtual void NativeOnDragEnter(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual void NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

private:
	/** 缓存提示，数量刷新时复用同一个控件。 */
	UPROPERTY(Transient)
	TObjectPtr<UItemToolTipWidget> CachedTooltip;

	/** 快捷键和标记提示文字，按需附加到既有 Overlay。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BadgeText;

	/** 从 Designer 获取的原始按钮四态。 */
	UPROPERTY(Transient)
	FButtonStyle BaseStyle;

	/** UI_v2 选中态按钮样式（T_HUD_Slot_Selected）。 */
	UPROPERTY(Transient)
	FButtonStyle SelectedStyle;

	bool bHasSelectedStyle = false;

	/** 菜单格子只选择，快捷栏格子直接使用。 */
	bool bSelectOnly = false;
	/** 是否为当前选中槽位。 */
	bool bSelected = false;
	/** 是否是合法拖放目标。 */
	bool bDropTarget = false;
	/** 是否正在被拖动。 */
	bool bDragging = false;
	/** 快捷栏显示的键位编号，零表示隐藏。 */
	int32 ShortcutNumber = 0;
	/** 上一次点击的真实槽位，用于按钮吃掉双击事件时识别连续点击。 */
	int32 LastClickedIndex = INDEX_NONE;
	/** 上一次点击时间；第二次点击后归零，避免三连击重复使用。 */
	double LastClickTime = 0.0;
	/** 真实槽位或物品身份改变、回池时递增的绑定版本。 */
	uint32 BindingRevision = 0;

	bool HasLiveItem() const;
	void RefreshAppearance();
	void RequestUseItem();
	UFUNCTION()
	void OnSlotClicked();
};

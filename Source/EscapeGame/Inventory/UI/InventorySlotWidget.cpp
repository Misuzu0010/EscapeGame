#include "Inventory/UI/InventorySlotWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/ItemDefinition.h"
#include "Inventory/UI/InventoryDragDropOperation.h"
#include "Inventory/UI/InventoryWidgetStyle.h"
#include "Inventory/UI/ItemToolTipWidget.h"

void UInventorySlotWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (SlotButton)
	{
		BaseStyle = SlotButton->GetStyle();
		// PreciseClick 让 Slate 的普通点击与达到阈值后的拖拽共存。
		SlotButton->SetClickMethod(EButtonClickMethod::PreciseClick);
		SlotButton->OnClicked.AddUniqueDynamic(this, &UInventorySlotWidget::OnSlotClicked);
	}
	if (UOverlay* Overlay = Cast<UOverlay>(GetWidgetFromName(TEXT("Overlay_InventorySlot"))))
	{
		BadgeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SlotBadgeText"));
		InventoryWidgetStyle::ApplyTextStyle(BadgeText, 14);
		UOverlaySlot* BadgeSlot = Overlay->AddChildToOverlay(BadgeText);
		BadgeSlot->SetHorizontalAlignment(HAlign_Left);
		BadgeSlot->SetVerticalAlignment(VAlign_Top);
		BadgeSlot->SetPadding(FMargin(8.0f, 4.0f));
	}
}

void UInventorySlotWidget::InitSlot(UInventoryComponent* InComp, int32 Index)
{
	if (OwnerComponent.Get() != InComp || SlotIndex != Index)
	{
		++BindingRevision;
		LastClickedIndex = INDEX_NONE;
		LastClickTime = 0.0;
		bDragging = false;
		bDropTarget = false;
	}
	OwnerComponent = InComp;
	SlotIndex = Index;
	SetItem(InComp && InComp->Items.IsValidIndex(Index) ? InComp->Items[Index] : FItemStack());
}

void UInventorySlotWidget::ResetForPool()
{
	++BindingRevision;
	OnSlotSelected.Clear();
	OwnerComponent.Reset();
	SlotIndex = INDEX_NONE;
	bSelectOnly = false;
	bSelected = false;
	bDropTarget = false;
	bDragging = false;
	ShortcutNumber = 0;
	LastClickedIndex = INDEX_NONE;
	LastClickTime = 0.0;
	SetItem(FItemStack());
	SetIsEnabled(true);
	SetVisibility(ESlateVisibility::Collapsed);
}

void UInventorySlotWidget::SetItem(const FItemStack& NewItem)
{
	if (CurrentItem.ItemData.ID != NewItem.ItemData.ID)
	{
		++BindingRevision;
		bDragging = false;
		bDropTarget = false;
		LastClickTime = 0.0;
	}
	const bool bTooltipChanged = CurrentItem.ItemData.ID != NewItem.ItemData.ID
		|| !CurrentItem.ItemData.ItemText.Name.EqualTo(NewItem.ItemData.ItemText.Name)
		|| !CurrentItem.ItemData.ItemText.Description.EqualTo(NewItem.ItemData.ItemText.Description);
	CurrentItem = NewItem;
	const bool bOccupied = CurrentItem.Count > 0 && !CurrentItem.ItemData.ID.IsNone();
	if (IconImage)
	{
		IconImage->SetBrushFromTexture(bOccupied ? CurrentItem.ItemData.Icon : nullptr);
		IconImage->SetVisibility(bOccupied && IsValid(CurrentItem.ItemData.Icon)
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (CountText)
	{
		CountText->SetText(FText::AsNumber(CurrentItem.Count));
		CountText->SetVisibility(bOccupied && CurrentItem.Count > 1
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (!bOccupied)
	{
		SetToolTip(nullptr);
		SetToolTipText(FText::GetEmpty());
	}
	else if (TooltipClass)
	{
		if (!CachedTooltip)
		{
			CachedTooltip = CreateWidget<UItemToolTipWidget>(GetOwningPlayer(), TooltipClass);
		}
		if (CachedTooltip)
		{
			if (bTooltipChanged || GetToolTip() != CachedTooltip)
			{
				CachedTooltip->UpdateToolTipInfo(CurrentItem.ItemData);
			}
			SetToolTip(CachedTooltip);
		}
	}
	else
	{
		SetToolTipText(FText::Format(FText::FromString(TEXT("{0}\n{1}")),
			CurrentItem.ItemData.ItemText.Name, CurrentItem.ItemData.ItemText.Description));
	}
	RefreshAppearance();
}

bool UInventorySlotWidget::HasLiveItem() const
{
	return OwnerComponent.IsValid() && OwnerComponent->Items.IsValidIndex(SlotIndex)
		&& OwnerComponent->Items[SlotIndex].Count > 0
		&& !OwnerComponent->Items[SlotIndex].ItemData.ID.IsNone();
}

void UInventorySlotWidget::SetSelectionMode(bool bInSelectOnly)
{
	bSelectOnly = bInSelectOnly;
}

void UInventorySlotWidget::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	RefreshAppearance();
}

void UInventorySlotWidget::SetDragging(bool bInDragging)
{
	bDragging = bInDragging;
	bDropTarget = false;
	if (!bDragging)
	{
		SetItem(CurrentItem);
	}
	RefreshAppearance();
}

void UInventorySlotWidget::SetShortcutNumber(int32 Number)
{
	ShortcutNumber = Number;
	RefreshAppearance();
}

void UInventorySlotWidget::RefreshAppearance()
{
	if (SlotButton)
	{
		FButtonStyle Style = BaseStyle;
		if (bSelected || bDropTarget)
		{
			const FLinearColor Tint = bDropTarget ? FLinearColor(0.50f, 1.0f, 0.80f) : FLinearColor(1.3f, 1.05f, 0.5f);
			Style.Normal.TintColor = FSlateColor(Tint);
			Style.Hovered.TintColor = FSlateColor(Tint);
		}
		SlotButton->SetStyle(Style);
	}
	SetRenderOpacity(bDragging ? 0.4f : 1.0f);
	if (BadgeText)
	{
		const FString Shortcut = ShortcutNumber > 0 ? FString::FromInt(ShortcutNumber) : FString();
		BadgeText->SetText(FText::FromString(Shortcut + (CurrentItem.Count > 0 && CurrentItem.bMarked ? TEXT(" ★") : TEXT(""))));
	}
}

void UInventorySlotWidget::OnSlotClicked()
{
	if (!OwnerComponent.IsValid() || !OwnerComponent->Items.IsValidIndex(SlotIndex))
	{
		return;
	}
	if (bSelectOnly)
	{
		const double ClickTime = FPlatformTime::Seconds();
		const bool bDoubleClick = LastClickedIndex == SlotIndex && LastClickTime > 0.0 && ClickTime - LastClickTime <= 0.3;
		LastClickedIndex = SlotIndex;
		LastClickTime = bDoubleClick ? 0.0 : ClickTime;
		OnSlotSelected.Broadcast(SlotIndex);
		if (bDoubleClick)
		{
			RequestUseItem();
		}
	}
	else
	{
		OnSlotSelected.Broadcast(SlotIndex);
		RequestUseItem();
	}
}

void UInventorySlotWidget::RequestUseItem()
{
	if (HasLiveItem())
	{
		const UItemDefinition* Logic = OwnerComponent->Items[SlotIndex].ItemData.ItemLogic;
		if (IsValid(Logic) && Logic->CanUse(OwnerComponent->GetOwner()))
		{
			OwnerComponent->UseItem(SlotIndex);
		}
	}
}

FReply UInventorySlotWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && HasLiveItem())
	{
		// Unhandled 保留子按钮的点击，同时为父格子登记拖拽阈值检测。
		return FReply::Unhandled().DetectDrag(TakeWidget(), EKeys::LeftMouseButton);
	}
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && bSelectOnly && HasLiveItem())
	{
		OnSlotSelected.Broadcast(SlotIndex);
		RequestUseItem();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

void UInventorySlotWidget::NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation)
{
	Super::NativeOnDragDetected(InGeometry, InMouseEvent, OutOperation);
	if (!HasLiveItem())
	{
		return;
	}
	LastClickTime = 0.0;
	UInventoryDragDropOperation* Operation = NewObject<UInventoryDragDropOperation>(this);
	Operation->SourceSlotIndex = SlotIndex;
	Operation->SourceComponent = OwnerComponent;
	Operation->SourceWidget = this;
	Operation->SourceItemId = OwnerComponent->Items[SlotIndex].ItemData.ID;
	Operation->SourceCount = OwnerComponent->Items[SlotIndex].Count;
	Operation->SourceBindingRevision = BindingRevision;
	// 独立视觉副本：不把正在网格中的格子移出父容器。
	UInventorySlotWidget* Visual = CreateWidget<UInventorySlotWidget>(GetOwningPlayer(), GetClass());
	if (Visual)
	{
		Visual->SetItem(OwnerComponent->Items[SlotIndex]);
		Visual->SetVisibility(ESlateVisibility::HitTestInvisible);
		Visual->SetRenderOpacity(0.9f);
		Operation->DefaultDragVisual = Visual;
	}
	Operation->Pivot = EDragPivot::CenterCenter;
	SetToolTip(nullptr);
	SetDragging(true);
	OutOperation = Operation;
}

void UInventorySlotWidget::NativeOnDragEnter(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	Super::NativeOnDragEnter(InGeometry, InDragDropEvent, InOperation);
	const UInventoryDragDropOperation* Operation = Cast<UInventoryDragDropOperation>(InOperation);
	bDropTarget = Operation && Operation->SourceComponent == OwnerComponent
		&& OwnerComponent.IsValid() && OwnerComponent->Items.IsValidIndex(SlotIndex)
		&& Operation->SourceSlotIndex != SlotIndex;
	RefreshAppearance();
}

void UInventorySlotWidget::NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	Super::NativeOnDragLeave(InDragDropEvent, InOperation);
	bDropTarget = false;
	RefreshAppearance();
}

bool UInventorySlotWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	bDropTarget = false;
	RefreshAppearance();
	UInventoryDragDropOperation* Operation = Cast<UInventoryDragDropOperation>(InOperation);
	if (!Operation || !OwnerComponent.IsValid() || Operation->SourceComponent != OwnerComponent
		|| !OwnerComponent->Items.IsValidIndex(SlotIndex)
		|| !OwnerComponent->Items.IsValidIndex(Operation->SourceSlotIndex))
	{
		return Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);
	}
	if (!Operation->SourceWidget.IsValid()
		|| Operation->SourceWidget->GetBindingRevision() != Operation->SourceBindingRevision)
	{
		return false;
	}
	const FItemStack& Source = OwnerComponent->Items[Operation->SourceSlotIndex];
	// 拖拽期间使用/拾取使来源变化时，丢弃过期操作，不交换另一个物品。
	if (Source.ItemData.ID != Operation->SourceItemId || Source.Count != Operation->SourceCount)
	{
		return false;
	}
	// SwapSlots 会同步广播刷新，排序/筛选可能在回调中重绑本控件的 SlotIndex。
	const int32 TargetIndex = SlotIndex;
	if (Operation->SourceSlotIndex != TargetIndex)
	{
		OwnerComponent->SwapSlots(Operation->SourceSlotIndex, TargetIndex);
	}
	if (bSelectOnly)
	{
		OnSlotSelected.Broadcast(TargetIndex);
	}
	return true;
}

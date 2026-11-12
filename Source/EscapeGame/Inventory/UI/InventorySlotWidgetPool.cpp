#include "Inventory/UI/InventorySlotWidgetPool.h"

#include "Components/PanelWidget.h"
#include "Inventory/UI/InventorySlotWidget.h"

FInventorySlotWidgetPool::FInventorySlotWidgetPool(UWidget& Owner)
	: WidgetPool(Owner)
{
}

void FInventorySlotWidgetPool::Resize(UPanelWidget* Panel, TSubclassOf<UInventorySlotWidget> WidgetClass, int32 RequiredCount)
{
	if (ActiveWidgetClass != WidgetClass)
	{
		ReleaseAll(true);
		WidgetPool.ResetPool();
		ActiveWidgetClass = WidgetClass;
	}
	if (!Panel || !WidgetClass)
	{
		ReleaseAll();
		return;
	}
	RequiredCount = FMath::Max(0, RequiredCount);
	ActiveSlots.Reserve(RequiredCount);
	while (ActiveSlots.Num() > RequiredCount)
	{
		ReleaseLast();
	}
	while (ActiveSlots.Num() < RequiredCount)
	{
		UInventorySlotWidget* EntryWidget = WidgetPool.GetOrCreateInstance<UInventorySlotWidget>(WidgetClass);
		if (!EntryWidget)
		{
			break;
		}
		if (!Panel->AddChild(EntryWidget))
		{
			EntryWidget->ResetForPool();
			WidgetPool.Release(EntryWidget);
			break;
		}
		EntryWidget->SetVisibility(ESlateVisibility::Visible);
		ActiveSlots.Add(EntryWidget);
	}
}

void FInventorySlotWidgetPool::ReleaseLast()
{
	UInventorySlotWidget* EntryWidget = ActiveSlots.Pop(EAllowShrinking::No);
	EntryWidget->ResetForPool();
	EntryWidget->RemoveFromParent();
	WidgetPool.Release(EntryWidget);
}

void FInventorySlotWidgetPool::ReleaseAll(bool bReleaseSlate)
{
	while (!ActiveSlots.IsEmpty())
	{
		ReleaseLast();
	}
	if (bReleaseSlate)
	{
		WidgetPool.ReleaseAllSlateResources();
	}
}

void FInventorySlotWidgetPool::ReleaseSlateResources()
{
	WidgetPool.ReleaseAllSlateResources();
}

void FInventorySlotWidgetPool::RebuildSlateResources()
{
	WidgetPool.RebuildWidgets();
}

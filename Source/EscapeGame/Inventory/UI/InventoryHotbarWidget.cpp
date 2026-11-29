#include "Inventory/UI/InventoryHotbarWidget.h"

#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Character/EscapeGameCharacter.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/UI/InventorySlotWidget.h"

UInventoryHotbarWidget::UInventoryHotbarWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), SlotPool(*this)
{
}

void UInventoryHotbarWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	SlotPool.ReleaseSlateResources();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UInventoryHotbarWidget::InitializeHotbar(UInventoryComponent* InventoryComp)
{
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.RemoveDynamic(this, &UInventoryHotbarWidget::RefreshHotbar);
	}
	InventoryRef = InventoryComp;
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.AddUniqueDynamic(this, &UInventoryHotbarWidget::RefreshHotbar);
	}
	RefreshHotbar();
}

void UInventoryHotbarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SlotPool.RebuildSlateResources();
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.AddUniqueDynamic(this, &UInventoryHotbarWidget::RefreshHotbar);
	}
	RefreshHotbar();
}

void UInventoryHotbarWidget::NativeDestruct()
{
	if (InventoryRef.IsValid())
	{
		InventoryRef->OnInventoryUpdated.RemoveDynamic(this, &UInventoryHotbarWidget::RefreshHotbar);
	}
	SlotPool.ReleaseAll(true);
	Super::NativeDestruct();
}

void UInventoryHotbarWidget::RefreshHotbar()
{
	if (!HotbarGrid)
	{
		return;
	}
	const int32 Count = FMath::Max(0, NumSlot);
	SlotPool.Resize(HotbarGrid, SlotWidgetClass, Count);
	const auto& CachedSlots = SlotPool.GetActiveSlots();
	if (const AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwningPlayerPawn()))
	{
		SelectedSlotIndex = Character->CurrentSelectedSlotIndex;
	}
	for (int32 Index = 0; Index < CachedSlots.Num(); ++Index)
	{
		// 空格也必须初始化，才能作为物品拖放目标，并同步显示 1..5 快捷栏键位编号。
		CachedSlots[Index]->InitSlot(InventoryRef.Get(), Index);
		CachedSlots[Index]->SetShortcutNumber(Index + 1);
		CachedSlots[Index]->OnSlotSelected.AddUniqueDynamic(this, &UInventoryHotbarWidget::HandleSlotSelected);
		CachedSlots[Index]->SetSelectionMode(false);
		CachedSlots[Index]->SetSelected(Index == SelectedSlotIndex);
		if (UHorizontalBoxSlot* Layout = Cast<UHorizontalBoxSlot>(CachedSlots[Index]->Slot))
		{
			Layout->SetVerticalAlignment(VAlign_Center);
		}
	}
}

void UInventoryHotbarWidget::HandleSlotSelected(int32 SlotIndex)
{
	SelectedSlotIndex = SlotIndex;
	if (AEscapeGameCharacter* Character = Cast<AEscapeGameCharacter>(GetOwningPlayerPawn()))
	{
		Character->CurrentSelectedSlotIndex = SlotIndex;
	}
	const auto& CachedSlots = SlotPool.GetActiveSlots();
	for (int32 Index = 0; Index < CachedSlots.Num(); ++Index)
	{
		CachedSlots[Index]->SetSelected(Index == SelectedSlotIndex);
	}
}

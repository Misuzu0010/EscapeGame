// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/UI/InventoryDragDropOperation.h"
#include "Inventory/UI/InventorySlotWidget.h"

void UInventoryDragDropOperation::Drop_Implementation(const FPointerEvent& PointerEvent)
{
	if (SourceWidget.IsValid() && SourceWidget->GetBindingRevision() == SourceBindingRevision)
	{
		SourceWidget->SetDragging(false);
	}
	Super::Drop_Implementation(PointerEvent);
}

void UInventoryDragDropOperation::DragCancelled_Implementation(const FPointerEvent& PointerEvent)
{
	if (SourceWidget.IsValid() && SourceWidget->GetBindingRevision() == SourceBindingRevision)
	{
		SourceWidget->SetDragging(false);
	}
	Super::DragCancelled_Implementation(PointerEvent);
}


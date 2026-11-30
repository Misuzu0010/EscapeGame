// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/UI/InventoryViewTypes.h"

bool FInventoryFilterState::IsFiltered() const
{
	return (ActiveCategory >= 0 && ActiveCategory < 4)
		|| TypeFilter > 0
		|| QuantityFilter != EInventoryQuantityFilter::All
		|| MarkFilter != EInventoryMarkFilter::All
		|| !SearchQuery.IsEmpty();
}

void FInventoryFilterState::Reset()
{
	ActiveCategory = INDEX_NONE;
	SortMode = EInventorySortMode::SlotOrder;
	TypeFilter = 0;
	QuantityFilter = EInventoryQuantityFilter::All;
	MarkFilter = EInventoryMarkFilter::All;
	SearchQuery.Reset();
}

bool FInventoryFilterState::Matches(const FItemStack& Stack) const
{
	if (Stack.IsEmpty())
	{
		return false;
	}

	const EItemType Type = Stack.ItemData.ItemType;
	const bool bEquipment = Type == EItemType::Weapon || Type == EItemType::Armor || Type == EItemType::Accessory;
	const bool bConsumable = Type == EItemType::Consumable || Type == EItemType::BuffItem;
	const bool bQuest = Type == EItemType::Key || Type == EItemType::QuestItem;

	if ((ActiveCategory == 0 && !bEquipment)
		|| (ActiveCategory == 1 && !bConsumable)
		|| (ActiveCategory == 2 && Type != EItemType::Tool)
		|| (ActiveCategory == 3 && !bQuest))
	{
		return false;
	}

	if (TypeFilter > 0 && static_cast<int32>(Type) != TypeFilter - 1)
	{
		return false;
	}

	if ((QuantityFilter == EInventoryQuantityFilter::SingleOnly && Stack.Count != 1)
		|| (QuantityFilter == EInventoryQuantityFilter::StackedOnly && Stack.Count <= 1)
		|| (MarkFilter == EInventoryMarkFilter::MarkedOnly && !Stack.bMarked)
		|| (MarkFilter == EInventoryMarkFilter::UnmarkedOnly && Stack.bMarked))
	{
		return false;
	}

	return SearchQuery.IsEmpty()
		|| Stack.ItemData.ItemText.Name.ToString().Contains(SearchQuery)
		|| Stack.ItemData.ItemText.Description.ToString().Contains(SearchQuery)
		|| Stack.ItemData.ID.ToString().Contains(SearchQuery);
}

void FInventoryFilterState::BuildVisibleSlotIndices(
	const TArray<FItemStack>& Items,
	TArray<int32>& OutVisibleIndices,
	int32& OutUsedCount) const
{
	OutVisibleIndices.Reset();
	OutUsedCount = 0;

	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const FItemStack& Stack = Items[Index];
		if (Stack.IsValidStack())
		{
			++OutUsedCount;
		}
		if (Matches(Stack))
		{
			OutVisibleIndices.Add(Index);
		}
	}

	if (SortMode != EInventorySortMode::SlotOrder)
	{
		OutVisibleIndices.StableSort([this, &Items](int32 IndexA, int32 IndexB)
		{
			const FItemStack& Left = Items[IndexA];
			const FItemStack& Right = Items[IndexB];
			if (SortMode == EInventorySortMode::ByType && Left.ItemData.ItemType != Right.ItemData.ItemType)
			{
				return static_cast<uint8>(Left.ItemData.ItemType) < static_cast<uint8>(Right.ItemData.ItemType);
			}
			if (SortMode == EInventorySortMode::ByQuantityDesc && Left.Count != Right.Count)
			{
				return Left.Count > Right.Count;
			}
			return Left.ItemData.ItemText.Name.ToString().Compare(Right.ItemData.ItemText.Name.ToString()) < 0;
		});
	}

	if (!IsFiltered())
	{
		if (SortMode == EInventorySortMode::SlotOrder)
		{
			// 原槽位视图保留中间空格，维持与快捷栏一致的位置关系。
			OutVisibleIndices.Reset(Items.Num());
			for (int32 Index = 0; Index < Items.Num(); ++Index)
			{
				OutVisibleIndices.Add(Index);
			}
		}
		else
		{
			// 排序视图下将空槽追加至末尾，仍允许拖拽整理到空槽。
			for (int32 Index = 0; Index < Items.Num(); ++Index)
			{
				if (Items[Index].IsEmpty())
				{
					OutVisibleIndices.Add(Index);
				}
			}
		}
	}
}

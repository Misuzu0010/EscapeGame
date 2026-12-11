// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/InventoryComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/WeaponDefinition.h"
#include "Core/EscapeGameplayTags.h"
#include "Equipment/EquipmentComponent.h"
#include "Equipment/EquipmentDefinition.h"
#include "GameFramework/Actor.h"
#include "Inventory/ItemDefinition.h"
#include "Inventory/Items/ItemAction_Boosting.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UInventoryComponent::BeginPlay()
{
	Super::BeginPlay();

	Items.SetNum(FMath::Max(0, InventoryCapacity));
}

void UInventoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ConsumableReservations.Empty();
	ReservedConsumableCounts.Empty();
	Super::EndPlay(EndPlayReason);
}

int32 UInventoryComponent::AddItem(const FItemData& InItemData, int32 InCount)
{
	if (!InItemData.IsValidItem() || InCount <= 0)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("添加物品失败：ItemID=%s, Count=%d。ItemID 为空或数量非法。"),
			*InItemData.ID.ToString(), InCount);
		return InCount;
	}

	int32 LeftoverCount = InCount;

	// 堆叠规则来自物品逻辑资产；无逻辑资产时默认允许 99 堆叠，保证纯数据物品可入包。
	bool bCanStack = true;
	int32 MaxStackSize = 99;
	if (const UItemDefinition* LogicAsset = InItemData.ItemLogic)
	{
		bCanStack = LogicAsset->bStackable;
		MaxStackSize = FMath::Max(1, LogicAsset->MaxStackCount);
	}

	if (bCanStack)
	{
		for (FItemStack& Slot : Items)
		{
			if (Slot.IsValidStack() && Slot.ItemData.ID == InItemData.ID && Slot.Count < MaxStackSize)
			{
				const int32 RestSpace = MaxStackSize - Slot.Count;
				const int32 ToAdd = FMath::Min(RestSpace, LeftoverCount);
				Slot.Count += ToAdd;
				LeftoverCount -= ToAdd;
				if (LeftoverCount <= 0)
				{
					break;
				}
			}
		}
	}

	while (LeftoverCount > 0)
	{
		int32 EmptySlotIndex = INDEX_NONE;
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			if (Items[Index].IsEmpty())
			{
				EmptySlotIndex = Index;
				break;
			}
		}

		if (EmptySlotIndex == INDEX_NONE)
		{
			UE_LOG(LogEscapeInventory, Log, TEXT("背包空间已满，无法继续存入 ItemID=%s，剩余数量=%d。"),
				*InItemData.ID.ToString(), LeftoverCount);
			break;
		}

		FItemStack& TargetStack = Items[EmptySlotIndex];
		TargetStack.ItemData = InItemData;
		const int32 AmountToMove = bCanStack ? FMath::Min(LeftoverCount, MaxStackSize) : 1;
		TargetStack.Count = AmountToMove;
		TargetStack.bMarked = false;
		LeftoverCount -= AmountToMove;
	}

	const int32 AddedCount = InCount - LeftoverCount;
	if (AddedCount > 0)
	{
		if (OnInventoryUpdated.IsBound())
		{
			OnInventoryUpdated.Broadcast();
		}
		if (OnItemAdded.IsBound())
		{
			OnItemAdded.Broadcast(InItemData, AddedCount);
		}
	}

	return LeftoverCount;
}

bool UInventoryComponent::CanFitItems(const TArray<FItemGrantRequest>& Requests) const
{
	if (Requests.IsEmpty())
	{
		return true;
	}

	TArray<FItemStack> SimulatedItems = Items;
	for (const FItemGrantRequest& Request : Requests)
	{
		if (!Request.ItemData.IsValidItem() || Request.Count <= 0)
		{
			return false;
		}

		int32 LeftoverCount = Request.Count;
		bool bCanStack = true;
		int32 MaxStackSize = 99;
		if (const UItemDefinition* LogicAsset = Request.ItemData.ItemLogic)
		{
			bCanStack = LogicAsset->bStackable;
			MaxStackSize = FMath::Max(1, LogicAsset->MaxStackCount);
		}

		if (bCanStack)
		{
			for (FItemStack& Slot : SimulatedItems)
			{
				if (Slot.IsValidStack() && Slot.ItemData.ID == Request.ItemData.ID && Slot.Count < MaxStackSize)
				{
					const int32 ToAdd = FMath::Min(MaxStackSize - Slot.Count, LeftoverCount);
					Slot.Count += ToAdd;
					LeftoverCount -= ToAdd;
					if (LeftoverCount <= 0)
					{
						break;
					}
				}
			}
		}

		while (LeftoverCount > 0)
		{
			int32 EmptySlotIndex = INDEX_NONE;
			for (int32 Index = 0; Index < SimulatedItems.Num(); ++Index)
			{
				if (SimulatedItems[Index].IsEmpty())
				{
					EmptySlotIndex = Index;
					break;
				}
			}

			if (EmptySlotIndex == INDEX_NONE)
			{
				return false;
			}

			FItemStack& TargetStack = SimulatedItems[EmptySlotIndex];
			TargetStack.ItemData = Request.ItemData;
			const int32 AmountToMove = bCanStack ? FMath::Min(LeftoverCount, MaxStackSize) : 1;
			TargetStack.Count = AmountToMove;
			TargetStack.bMarked = false;
			LeftoverCount -= AmountToMove;
		}
	}

	return true;
}

void UInventoryComponent::SwapSlots(int32 IndexA, int32 IndexB)
{
	if (!Items.IsValidIndex(IndexA) || !Items.IsValidIndex(IndexB))
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("交换槽位失败：索引越界 IndexA=%d, IndexB=%d, Num=%d。"),
			IndexA, IndexB, Items.Num());
		return;
	}

	if (IndexA == IndexB)
	{
		UE_LOG(LogEscapeInventory, Verbose, TEXT("交换槽位跳过：源槽位与目标槽位相同 Index=%d。"), IndexA);
		return;
	}

	Items.Swap(IndexA, IndexB);

	if (OnInventoryUpdated.IsBound())
	{
		OnInventoryUpdated.Broadcast();
	}
}

bool UInventoryComponent::MoveOrMergeSlot(int32 SourceIndex, int32 TargetIndex)
{
	if (!Items.IsValidIndex(SourceIndex) || !Items.IsValidIndex(TargetIndex) || SourceIndex == TargetIndex)
	{
		return false;
	}

	FItemStack& Source = Items[SourceIndex];
	FItemStack& Target = Items[TargetIndex];
	if (Source.IsValidStack() && Target.IsValidStack() && Source.ItemData.ID == Target.ItemData.ID)
	{
		const UItemDefinition* Logic = Target.ItemData.ItemLogic;
		const bool bStackable = IsValid(Logic) ? Logic->bStackable : true;
		const int32 MaxStack = IsValid(Logic) ? FMath::Max(1, Logic->MaxStackCount) : 99;
		if (bStackable && Target.Count < MaxStack)
		{
			const int32 Transfer = FMath::Min(Source.Count, MaxStack - Target.Count);
			if (Transfer > 0)
			{
				Target.Count += Transfer;
				Target.bMarked = Target.bMarked || Source.bMarked;
				Source.Count -= Transfer;
				if (Source.Count <= 0)
				{
					Source = FItemStack();
				}
				if (OnInventoryUpdated.IsBound())
				{
					OnInventoryUpdated.Broadcast();
				}
				return true;
			}
		}
	}

	SwapSlots(SourceIndex, TargetIndex);
	return true;
}

bool UInventoryComponent::CanSplitStack(int32 SlotIndex) const
{
	return Items.IsValidIndex(SlotIndex)
		&& Items[SlotIndex].IsValidStack()
		&& Items[SlotIndex].Count > 1
		&& Items.ContainsByPredicate([](const FItemStack& Stack) { return Stack.IsEmpty(); });
}

int32 UInventoryComponent::SplitStack(int32 SlotIndex, int32 Count)
{
	if (!CanSplitStack(SlotIndex) || Count <= 0 || Count >= Items[SlotIndex].Count)
	{
		return INDEX_NONE;
	}

	const int32 EmptyIndex = Items.IndexOfByPredicate([](const FItemStack& Stack) { return Stack.IsEmpty(); });
	if (!Items.IsValidIndex(EmptyIndex))
	{
		return INDEX_NONE;
	}

	// 预留以 ItemID 计数：拆分不改变同 ItemID 总数，保留现有动作的稳定身份。
	Items[EmptyIndex] = Items[SlotIndex];
	Items[EmptyIndex].Count = Count;
	Items[SlotIndex].Count -= Count;

	if (OnInventoryUpdated.IsBound())
	{
		OnInventoryUpdated.Broadcast();
	}

	return EmptyIndex;
}

int32 UInventoryComponent::GetTotalCountOfItem(FName ItemID) const
{
	if (ItemID.IsNone())
	{
		return 0;
	}

	int32 TotalCount = 0;
	for (const FItemStack& Slot : Items)
	{
		if (Slot.IsValidStack() && Slot.ItemData.ID == ItemID)
		{
			TotalCount += Slot.Count;
		}
	}
	return TotalCount;
}

int32 UInventoryComponent::GetUnreservedCountOfItem(FName ItemID) const
{
	if (ItemID.IsNone())
	{
		return 0;
	}

	return FMath::Max(0, GetTotalCountOfItem(ItemID) - ReservedConsumableCounts.FindRef(ItemID));
}

int32 UInventoryComponent::GetDiscardableCount(int32 SlotIndex) const
{
	if (!Items.IsValidIndex(SlotIndex) || Items[SlotIndex].IsEmpty())
	{
		return 0;
	}

	const FName ItemId = Items[SlotIndex].ItemData.ID;
	return FMath::Clamp(GetUnreservedCountOfItem(ItemId), 0, Items[SlotIndex].Count);
}

bool UInventoryComponent::DiscardFromSlot(int32 SlotIndex, int32 Count)
{
	if (Count <= 0 || Count > GetDiscardableCount(SlotIndex))
	{
		return false;
	}

	FItemStack& Stack = Items[SlotIndex];
	Stack.Count -= Count;
	if (Stack.Count <= 0)
	{
		Stack = FItemStack();
	}

	if (OnInventoryUpdated.IsBound())
	{
		OnInventoryUpdated.Broadcast();
	}

	return true;
}

void UInventoryComponent::ToggleStackMarked(int32 SlotIndex)
{
	if (Items.IsValidIndex(SlotIndex) && Items[SlotIndex].IsValidStack())
	{
		Items[SlotIndex].bMarked = !Items[SlotIndex].bMarked;
		if (OnInventoryUpdated.IsBound())
		{
			OnInventoryUpdated.Broadcast();
		}
	}
}

void UInventoryComponent::RemoveItem(const FItemData& InItemData, int32 InCount)
{
	if (!InItemData.IsValidItem() || InCount <= 0)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("移除物品失败：ItemID=%s, Count=%d。ItemID 为空或数量非法。"),
			*InItemData.ID.ToString(), InCount);
		return;
	}

	const int32 AvailableCount = GetUnreservedCountOfItem(InItemData.ID);
	int32 LeftoverToRemove = FMath::Min(InCount, AvailableCount);
	if (LeftoverToRemove <= 0)
	{
		UE_LOG(LogEscapeInventory, Verbose, TEXT("移除物品跳过：ItemID=%s 没有可扣除的未预留数量。"),
			*InItemData.ID.ToString());
		return;
	}

	// 倒序扣减：因为入包是从前向后填充，优先消耗尾部堆叠以稳定快捷栏前 5 格。
	for (int32 Index = Items.Num() - 1; Index >= 0; --Index)
	{
		if (!Items[Index].IsValidStack() || Items[Index].ItemData.ID != InItemData.ID)
		{
			continue;
		}

		if (Items[Index].Count >= LeftoverToRemove)
		{
			Items[Index].Count -= LeftoverToRemove;
			LeftoverToRemove = 0;
			if (Items[Index].Count <= 0)
			{
				Items[Index] = FItemStack();
			}
			break;
		}

		LeftoverToRemove -= Items[Index].Count;
		Items[Index] = FItemStack();
	}

	if (OnInventoryUpdated.IsBound())
	{
		OnInventoryUpdated.Broadcast();
	}
}

void UInventoryComponent::UseItem(int32 SlotIndex)
{
	TryUseItem(SlotIndex);
}

bool UInventoryComponent::TryUseItem(int32 SlotIndex)
{
	if (!Items.IsValidIndex(SlotIndex))
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("使用物品失败：无效的背包槽位索引 Slot=%d。"), SlotIndex);
		return false;
	}

	const FItemStack& ItemStack = Items[SlotIndex];
	if (ItemStack.IsEmpty())
	{
		UE_LOG(LogEscapeInventory, Verbose, TEXT("使用物品跳过：背包槽位 Slot=%d 为空。"), SlotIndex);
		return false;
	}

	UItemDefinition* LogicAsset = ItemStack.ItemData.ItemLogic;
	if (!IsValid(LogicAsset))
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("使用物品失败：Slot=%d, ItemID=%s 未配置有效的 ItemLogic。"),
			SlotIndex, *ItemStack.ItemData.ID.ToString());
		return false;
	}

	if (ItemStack.ItemData.ItemType == EItemType::Consumable)
	{
		return StartConsumableUse(SlotIndex);
	}

	if (ItemStack.ItemData.ItemType == EItemType::BuffItem || LogicAsset->IsA<UItemAction_Boosting>())
	{
		return StartBuffItemUse(SlotIndex);
	}

	// 防具、饰品与武器统一路由至装备组件执行原子穿戴/原位换装事务，满包 30/30 亦可无损互换。
	if (LogicAsset->IsA<UEquipmentDefinition>() || LogicAsset->IsA<UWeaponDefinition>())
	{
		if (UEquipmentComponent* EquipmentComp = GetOwner() ? GetOwner()->FindComponentByClass<UEquipmentComponent>() : nullptr)
		{
			return EquipmentComp->EquipFromInventorySlot(SlotIndex);
		}
		UE_LOG(LogEscapeInventory, Warning, TEXT("穿戴装备失败：宿主 %s 未挂载 UEquipmentComponent。"),
			*GetNameSafe(GetOwner()));
		return false;
	}

	const FName ItemId = ItemStack.ItemData.ID;
	if (GetUnreservedCountOfItem(ItemId) <= 0)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("使用物品被拒绝：Slot=%d, ItemID=%s 的全部数量均已被预留。"),
			SlotIndex, *ItemId.ToString());
		return false;
	}

	AActor* OwnerActor = GetOwner();
	if (!LogicAsset->CanUse(OwnerActor))
	{
		UE_LOG(LogEscapeInventory, Verbose, TEXT("使用物品被条件门禁拒绝：Slot=%d, ItemID=%s, LogicAsset=%s。"),
			SlotIndex, *ItemId.ToString(), *GetNameSafe(LogicAsset));
		return false;
	}

	const bool bUsedSuccessfully = LogicAsset->OnUse(OwnerActor);
	if (bUsedSuccessfully && LogicAsset->bConsumeOnUse)
	{
		if (RemoveOneUnreservedItemPreferringSlot(ItemId, SlotIndex))
		{
			UE_LOG(LogEscapeInventory, Log, TEXT("同步物品使用并扣减成功：Slot=%d, ItemID=%s。"),
				SlotIndex, *ItemId.ToString());
			if (OnInventoryUpdated.IsBound())
			{
				OnInventoryUpdated.Broadcast();
			}
			return true;
		}
		else
		{
			UE_LOG(LogEscapeInventory, Error, TEXT("同步物品使用后扣减失败：Slot=%d, ItemID=%s。"),
				SlotIndex, *ItemId.ToString());
			return false;
		}
	}
	else if (!bUsedSuccessfully)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("使用物品失败：Slot=%d, ItemID=%s, LogicAsset=%s 返回 false。"),
			SlotIndex, *ItemId.ToString(), *GetNameSafe(LogicAsset));
		return false;
	}
	else
	{
		UE_LOG(LogEscapeInventory, Log, TEXT("物品使用成功但未消耗：Slot=%d, ItemID=%s。"),
			SlotIndex, *ItemId.ToString());
		return true;
	}
}

bool UInventoryComponent::CreateItemUseReservation(int32 SlotIndex, FGuid& OutReservationId)
{
	OutReservationId.Invalidate();

	if (!Items.IsValidIndex(SlotIndex))
	{
		return false;
	}

	const FItemStack& Stack = Items[SlotIndex];
	if (Stack.IsEmpty())
	{
		return false;
	}

	const FName ItemId = Stack.ItemData.ID;
	if (GetUnreservedCountOfItem(ItemId) <= 0)
	{
		UE_LOG(LogEscapeInventory, Verbose, TEXT("创建物品使用预留被拒绝：Slot=%d, ItemID=%s 没有剩余未预留库存。"),
			SlotIndex, *ItemId.ToString());
		return false;
	}

	UItemDefinition* ItemLogic = Stack.ItemData.ItemLogic;
	AActor* OwnerActor = GetOwner();
	const UAbilitySystemComponent* ASC = OwnerActor
		? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(OwnerActor)
		: nullptr;
	const UCombatActionArbiterComponent* Arbiter = OwnerActor
		? OwnerActor->FindComponentByClass<UCombatActionArbiterComponent>()
		: nullptr;
	const bool bOwnerDead =
		(ASC && ASC->HasMatchingGameplayTag(EscapeGameplayTags::Action_State_Dead)) ||
		(Arbiter && Arbiter->GetMasterState() == EMasterCombatState::Dead);
	if (!IsValid(ItemLogic) || bOwnerDead || !ItemLogic->CanUse(OwnerActor))
	{
		UE_LOG(LogEscapeInventory, Verbose, TEXT("创建物品使用预留失败：Slot=%d, ItemID=%s, Logic=%s 不满足使用前置条件。"),
			SlotIndex, *ItemId.ToString(), *GetNameSafe(ItemLogic));
		return false;
	}

	const FGuid ReservationId = FGuid::NewGuid();
	FConsumableUseReservation Reservation;
	Reservation.ItemId = ItemId;
	Reservation.PreferredSlotIndex = SlotIndex;
	Reservation.ItemData = Stack.ItemData;
	ConsumableReservations.Add(ReservationId, MoveTemp(Reservation));
	ReservedConsumableCounts.FindOrAdd(ItemId)++;

	OutReservationId = ReservationId;
	return true;
}

bool UInventoryComponent::ReserveItemForAsyncUse(int32 SlotIndex, FGuid& OutReservationId)
{
	return CreateItemUseReservation(SlotIndex, OutReservationId);
}

bool UInventoryComponent::StartConsumableUse(int32 SlotIndex)
{
	if (!Items.IsValidIndex(SlotIndex) || Items[SlotIndex].ItemData.ItemType != EItemType::Consumable)
	{
		return false;
	}

	AActor* OwnerActor = GetOwner();
	UEscapeAbilitySystemComponent* ASC = OwnerActor
		? OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	if (!ASC)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("启动消耗品动作失败：Owner=%s 缺少 EscapeAbilitySystemComponent。"),
			*GetNameSafe(OwnerActor));
		return false;
	}

	FGuid ReservationId;
	if (!CreateItemUseReservation(SlotIndex, ReservationId))
	{
		return false;
	}

	if (ASC->StartPotionAction(this, ReservationId))
	{
		return true;
	}

	CancelConsumableUse(ReservationId);
	return false;
}

bool UInventoryComponent::StartBuffItemUse(int32 SlotIndex)
{
	if (!Items.IsValidIndex(SlotIndex))
	{
		return false;
	}

	const FItemStack& Stack = Items[SlotIndex];
	UItemAction_Boosting* BoostingLogic = Cast<UItemAction_Boosting>(Stack.ItemData.ItemLogic);
	if (!IsValid(BoostingLogic))
	{
		UE_LOG(LogEscapeInventory, Warning,
			TEXT("启动增益物品动作失败：Slot=%d, ItemID=%s 的 ItemLogic=%s 不是 UItemAction_Boosting。"),
			SlotIndex, *Stack.ItemData.ID.ToString(), *GetNameSafe(Stack.ItemData.ItemLogic));
		return false;
	}

	AActor* OwnerActor = GetOwner();
	UEscapeAbilitySystemComponent* ASC = OwnerActor
		? OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	if (!ASC)
	{
		UE_LOG(LogEscapeInventory, Warning, TEXT("启动增益物品动作失败：Owner=%s 缺少 EscapeAbilitySystemComponent。"),
			*GetNameSafe(OwnerActor));
		return false;
	}

	FGuid ReservationId;
	if (!CreateItemUseReservation(SlotIndex, ReservationId))
	{
		return false;
	}

	if (ASC->StartBuffAction(BoostingLogic, this, ReservationId))
	{
		return true;
	}

	CancelConsumableUse(ReservationId);
	return false;
}

bool UInventoryComponent::CommitConsumableUse(const FGuid& ReservationId)
{
	FConsumableUseReservation* Reservation = ConsumableReservations.Find(ReservationId);
	if (!Reservation || Reservation->State != EConsumableReservationState::Reserved)
	{
		return false;
	}

	Reservation->State = EConsumableReservationState::Committing;
	const FName ItemId = Reservation->ItemId;
	const int32 PreferredSlotIndex = Reservation->PreferredSlotIndex;
	const FItemData ItemData = Reservation->ItemData;
	UItemDefinition* ItemLogic = ItemData.ItemLogic;
	if (!IsValid(ItemLogic))
	{
		ReleaseReservedCount(ItemId);
		ConsumableReservations.Remove(ReservationId);
		return false;
	}

	const bool bConsumeItem = ItemLogic->bConsumeOnUse;
	const int32 ReservedTotal = ReservedConsumableCounts.FindRef(ItemId);
	if (bConsumeItem && GetTotalCountOfItem(ItemId) < ReservedTotal)
	{
		UE_LOG(LogEscapeInventory, Warning,
			TEXT("物品事务提交中止：背包实物数量不足，拒绝应用效果，ItemID=%s, Total=%d, Reserved=%d。"),
			*ItemId.ToString(), GetTotalCountOfItem(ItemId), ReservedTotal);
		ReleaseReservedCount(ItemId);
		ConsumableReservations.Remove(ReservationId);
		return false;
	}

	ReleaseReservedCount(ItemId);
	ConsumableReservations.Remove(ReservationId);

	if (bConsumeItem && !RemoveOneUnreservedItemPreferringSlot(ItemId, PreferredSlotIndex))
	{
		UE_LOG(LogEscapeInventory, Error,
			TEXT("物品事务提交异常：释放预留后未能扣减库存，已跳过效果应用，ItemID=%s, PreferredSlot=%d。"),
			*ItemId.ToString(), PreferredSlotIndex);
		return false;
	}

	const bool bEffectApplied = ItemLogic->ApplyCommittedEffect(GetOwner());
	if (!bEffectApplied)
	{
		UE_LOG(LogEscapeInventory, Warning,
			TEXT("物品效果在提交帧返回 false；已完成本次预留提交与扣减，ItemID=%s。"), *ItemId.ToString());
	}

	if (OnInventoryUpdated.IsBound())
	{
		OnInventoryUpdated.Broadcast();
	}

	return true;
}

void UInventoryComponent::CancelConsumableUse(const FGuid& ReservationId)
{
	FConsumableUseReservation* ExistingReservation = ConsumableReservations.Find(ReservationId);
	if (!ExistingReservation || ExistingReservation->State != EConsumableReservationState::Reserved)
	{
		return;
	}

	const FName ItemId = ExistingReservation->ItemId;
	if (ConsumableReservations.Remove(ReservationId) > 0)
	{
		ReleaseReservedCount(ItemId);
	}
}

bool UInventoryComponent::RemoveOneUnreservedItemPreferringSlot(FName ItemId, int32 PreferredSlotIndex)
{
	if (ItemId.IsNone() || GetUnreservedCountOfItem(ItemId) <= 0)
	{
		return false;
	}

	auto TryDeductAtSlot = [this, ItemId](int32 SlotIndex) -> bool
	{
		if (!Items.IsValidIndex(SlotIndex))
		{
			return false;
		}

		FItemStack& Stack = Items[SlotIndex];
		if (Stack.IsEmpty() || Stack.ItemData.ID != ItemId)
		{
			return false;
		}

		--Stack.Count;
		if (Stack.Count <= 0)
		{
			Stack = FItemStack();
		}
		return true;
	};

	if (TryDeductAtSlot(PreferredSlotIndex))
	{
		return true;
	}

	for (int32 Index = Items.Num() - 1; Index >= 0; --Index)
	{
		if (TryDeductAtSlot(Index))
		{
			return true;
		}
	}

	return false;
}

void UInventoryComponent::ReleaseReservedCount(FName ItemId)
{
	int32* ReservedCount = ReservedConsumableCounts.Find(ItemId);
	if (!ReservedCount)
	{
		return;
	}

	if (--(*ReservedCount) <= 0)
	{
		ReservedConsumableCounts.Remove(ItemId);
	}
}

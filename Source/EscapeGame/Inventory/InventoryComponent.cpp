// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/InventoryComponent.h"
#include "Inventory/ItemDefinition.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Character/Components/StateMachineComponent.h"

// Sets default values for this component's properties
UInventoryComponent::UInventoryComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;

	// ...
}

int32 UInventoryComponent::AddItem(const FItemData& InItemData, int32 InCount) 
{
	if (InItemData.ID.IsNone() || InCount <= 0) 
	{
		UE_LOG(LogTemp, Warning, TEXT("添加物品失败：ItemID=%s, Count=%d。ItemID 为空或数量非法。"),
			*InItemData.ID.ToString(),
			InCount);
		return InCount;
	}
	int32 LeftoverCount = InCount;

	// 堆叠规则来自物品逻辑资产；没有逻辑资产时使用默认 99 堆叠，保证纯数据物品也能进入背包。
	bool bCanStack = true;
	int32 MaxStackSize = 99;

	UItemDefinition* LogicAsset = InItemData.ItemLogic;
	if (LogicAsset) 
	{
		bCanStack = LogicAsset->bStackable;
		MaxStackSize = LogicAsset? FMath::Max(1,LogicAsset->MaxStackCount):99;
	}

	if (bCanStack) 
	{
		for (FItemStack& Slot : Items) 
		{
			//如果发现相同ID的物品，并且该格子未满
			if (Slot.ItemData.ID == InItemData.ID && Slot.Count < MaxStackSize)
			{
				//计算该格子还能放多少
				int32 RestSpace = MaxStackSize - Slot.Count;

				//计算这次能放多少进去
				int32 ToAdd = FMath::Min(RestSpace, LeftoverCount);

				//放进去
				Slot.Count += ToAdd;
				LeftoverCount -= ToAdd;

				//如果已经放完了，直接跳出循环
				if (LeftoverCount <= 0) 
				{
					break;
				}
			
			}
		}
	}

	//当我们发现剩余物品>99*k时候，就要开始开拓新的格子
	while (LeftoverCount > 0) 
	{
		int32 EmptySlotIndex = -1;
		for (int32 i = 0; i < Items.Num(); i++) 
		{
			if (Items[i].Count <= 0) 
			{
				EmptySlotIndex = i;
				break;
			}
		}
		if (EmptySlotIndex == -1)
		{
			UE_LOG(LogTemp, Warning, TEXT("背包满了"));
			break;
		}
		// 填入数据
		FItemStack& TargetStack = Items[EmptySlotIndex];
		TargetStack.ItemData = InItemData;
		//如果不能堆叠 移动<=99 或者1个
		int32 AmountToMove = bCanStack ? FMath::Min(LeftoverCount, MaxStackSize) : 1;
		TargetStack.Count = AmountToMove;

		LeftoverCount -= AmountToMove;

	}

	//广播更新事件，发现有物品被成功添加
	if (LeftoverCount < InCount) 
	{
		if(OnInventoryUpdated.IsBound())
			OnInventoryUpdated.Broadcast();
	}
	return LeftoverCount;
}

void UInventoryComponent::SwapSlots(int32 IndexA, int32 IndexB)
{
	// 1. 安全检查
	if (!Items.IsValidIndex(IndexA) || !Items.IsValidIndex(IndexB)) 
	{
		UE_LOG(LogTemp, Warning, TEXT("无效的背包槽位索引！IndexA: %d, IndexB: %d"), IndexA, IndexB);
		return;
	}
	if (IndexA == IndexB) 
	{
		// 相同槽位，不需要交换
		UE_LOG(LogTemp,Warning,TEXT("这是一样的槽位捏"));
		return;
	}

	// 2. 原地交换 (TArray 自带的高效交换)
	Items.Swap(IndexA, IndexB);

	// 3. 告诉 UI 刷新
	if (OnInventoryUpdated.IsBound())
	{
		OnInventoryUpdated.Broadcast();
	}
}
bool UInventoryComponent::CanSplitStack(int32 SlotIndex) const
{
	return Items.IsValidIndex(SlotIndex) && Items[SlotIndex].Count > 1
		&& !Items[SlotIndex].ItemData.ID.IsNone()
		&& Items.ContainsByPredicate([](const FItemStack& Stack) { return Stack.Count <= 0; });
}

int32 UInventoryComponent::SplitStack(int32 SlotIndex, int32 Count)
{
	if (!CanSplitStack(SlotIndex) || Count <= 0 || Count >= Items[SlotIndex].Count)
	{
		return INDEX_NONE;
	}
	const int32 EmptyIndex = Items.IndexOfByPredicate([](const FItemStack& Stack) { return Stack.Count <= 0; });
	// 预留以 ItemID 计数：拆分不改变总数，保留现有动作的稳定身份。
	Items[EmptyIndex] = Items[SlotIndex];
	Items[EmptyIndex].Count = Count;
	Items[SlotIndex].Count -= Count;
	OnInventoryUpdated.Broadcast();
	return EmptyIndex;
}

int32 UInventoryComponent::GetDiscardableCount(int32 SlotIndex) const
{
	if (!Items.IsValidIndex(SlotIndex) || Items[SlotIndex].Count <= 0 || Items[SlotIndex].ItemData.ID.IsNone())
	{
		return 0;
	}
	const FName ItemId = Items[SlotIndex].ItemData.ID;
	int32 TotalCount = 0;
	for (const FItemStack& Stack : Items)
	{
		if (Stack.ItemData.ID == ItemId)
		{
			TotalCount += FMath::Max(0, Stack.Count);
		}
	}
	return FMath::Clamp(TotalCount - ReservedConsumableCounts.FindRef(ItemId), 0, Items[SlotIndex].Count);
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
	OnInventoryUpdated.Broadcast();
	return true;
}

void UInventoryComponent::ToggleStackMarked(int32 SlotIndex)
{
	if (Items.IsValidIndex(SlotIndex) && Items[SlotIndex].Count > 0 && !Items[SlotIndex].ItemData.ID.IsNone())
	{
		Items[SlotIndex].bMarked = !Items[SlotIndex].bMarked;
		OnInventoryUpdated.Broadcast();
	}
}

void UInventoryComponent::RemoveItem(const FItemData &InItemData, int32 InCount)
{
	if (InCount <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("移除物品失败：ItemID=%s, Count=%d。移除数量必须大于 0。"),
			*InItemData.ID.ToString(),
			InCount);
		return;
	}

	const int32 ReservedCount = ReservedConsumableCounts.FindRef(InItemData.ID);
	const int32 AvailableCount = FMath::Max(0, GetTotalCountOfItem(InItemData.ID) - ReservedCount);
	int32 LeftoverToRemove = FMath::Min(InCount, AvailableCount);
	if (LeftoverToRemove <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("移除物品失败：ItemID=%s 的数量均已被喝药动作预留。"), *InItemData.ID.ToString());
		return;
	}
	//倒叙遍历 因为加入物品是从前往后加的
	for (int32 i = Items.Num() - 1; i >= 0; i--)
	{
		if (Items[i].ItemData.ID == InItemData.ID)
		{
			//足够被移除
			if (Items[i].Count >= LeftoverToRemove)
			{
				Items[i].Count -= LeftoverToRemove;
				LeftoverToRemove = 0;
				if (Items[i].Count<= 0)
				{
					//如果该格子被清空了，移除该格子
					Items[i] = FItemStack();
					//break;
				}
				break;
			}
			else
			{
				//不够被移除，清空该格子，继续往前找
				LeftoverToRemove -= Items[i].Count;
				Items[i] = FItemStack();
				continue;
			}
		}
	}
	if (OnInventoryUpdated.IsBound())
	{
		OnInventoryUpdated.Broadcast();
	}
}

int32 UInventoryComponent::GetTotalCountOfItem(FName ItemID) 
{
	int32 TotalCount = 0;
	for (const FItemStack& Slot : Items) 
	{
		if (Slot.ItemData.ID == ItemID)
		{
			TotalCount += Slot.Count;
		}
	}
	return TotalCount;
}
// Called when the game starts
void UInventoryComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	Items.SetNum(InventoryCapacity);
	
}

void UInventoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ConsumableReservations.Empty();
	ReservedConsumableCounts.Empty();
	Super::EndPlay(EndPlayReason);
}


// Called every frame
void UInventoryComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

void UInventoryComponent::UseItem(int32 SlotIndex) 
{
	if (!Items.IsValidIndex(SlotIndex)) 
	{
		UE_LOG(LogTemp, Warning, TEXT("无效的背包槽位索引！"));
		return;
	}

	FItemStack& ItemStack = Items[SlotIndex];

	if (ItemStack.Count <= 0) 
	{
		UE_LOG(LogTemp, Warning, TEXT("背包槽位 %d 为空！"), SlotIndex);
		return;
	}

	UItemDefinition* LogicAsset = ItemStack.ItemData.ItemLogic;
	if (LogicAsset) 
	{
		if (ItemStack.ItemData.ItemType == EItemType::Consumable)
		{
			StartConsumableUse(SlotIndex);
			return;
		}

		const bool bUsedSuccessfully = LogicAsset->OnUse(GetOwner());
		// 5. 数量归零处理
		
		if (bUsedSuccessfully&& LogicAsset->bConsumeOnUse) 
		{
			ItemStack.Count -= 1;

			UE_LOG(LogTemp, Warning, TEXT("使用成功！！"));

			if (ItemStack.Count <= 0) 
			{
				Items[SlotIndex] = FItemStack(); // 重置为默认空结构体
				UE_LOG(LogTemp, Warning, TEXT("用完啦"));
			}

			if (OnInventoryUpdated.IsBound()) 
			{
				OnInventoryUpdated.Broadcast();
			}
		}
		else if (!bUsedSuccessfully)
		{
			UE_LOG(LogTemp, Warning, TEXT("使用物品失败：Slot=%d, ItemID=%s, LogicAsset=%s 返回 false。"),
				SlotIndex,
				*ItemStack.ItemData.ID.ToString(),
				*GetNameSafe(LogicAsset));
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("物品使用成功但未消耗：Slot=%d, ItemID=%s。"),
				SlotIndex,
				*ItemStack.ItemData.ID.ToString());
		}
	}

	else
	{
		UE_LOG(LogTemp, Warning, TEXT("物品没有定义 LogicAsset，无法使用！"));
	}
}

bool UInventoryComponent::StartConsumableUse(int32 SlotIndex)
{
	if (!Items.IsValidIndex(SlotIndex))
	{
		return false;
	}

	const FItemStack& Stack = Items[SlotIndex];
	UItemDefinition* ItemLogic = Stack.ItemData.ItemLogic;
	AActor* OwnerActor = GetOwner();
	const UStateMachineComponent* StateMachine = OwnerActor
		? OwnerActor->FindComponentByClass<UStateMachineComponent>()
		: nullptr;
	UEscapeAbilitySystemComponent* ASC = OwnerActor
		? OwnerActor->FindComponentByClass<UEscapeAbilitySystemComponent>()
		: nullptr;
	if (Stack.Count <= 0 || Stack.ItemData.ID.IsNone() || Stack.ItemData.ItemType != EItemType::Consumable ||
		!IsValid(ItemLogic) || !ASC ||
		(StateMachine && StateMachine->GetCurrentState() == ECharacterState::Dead) ||
		!ItemLogic->CanUse(OwnerActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("启动消耗品动作失败：Slot=%d, ItemID=%s, Logic=%s。"),
			SlotIndex, *Stack.ItemData.ID.ToString(), *GetNameSafe(ItemLogic));
		return false;
	}

	const FGuid ReservationId = FGuid::NewGuid();
	FConsumableUseReservation Reservation;
	Reservation.ItemId = Stack.ItemData.ID;
	Reservation.ItemData = Stack.ItemData;
	ConsumableReservations.Add(ReservationId, MoveTemp(Reservation));
	ReservedConsumableCounts.FindOrAdd(Stack.ItemData.ID)++;

	if (ASC->StartPotionAction(this, ReservationId))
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
	const FItemData ItemData = Reservation->ItemData;
	UItemDefinition* ItemLogic = ItemData.ItemLogic;
	if (!IsValid(ItemLogic))
	{
		ReleaseReservedCount(ItemId);
		ConsumableReservations.Remove(ReservationId);
		return false;
	}

	const bool bConsumeItem = ItemLogic->bConsumeOnUse;
	const bool bEffectApplied = ItemLogic->OnUse(GetOwner());
	ReleaseReservedCount(ItemId);
	ConsumableReservations.Remove(ReservationId);

	if (bConsumeItem && !RemoveOneUnreservedItem(ItemId))
	{
		UE_LOG(LogTemp, Error, TEXT("消耗品提交异常：效果已执行但预留数量缺失，ItemID=%s。"), *ItemId.ToString());
		return false;
	}
	if (!bEffectApplied)
	{
		UE_LOG(LogTemp, Warning, TEXT("消耗品效果在提交帧未能应用；按已确认事务规则仍完成此次提交，ItemID=%s。"), *ItemId.ToString());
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

bool UInventoryComponent::RemoveOneUnreservedItem(FName ItemId)
{
	const int32 AvailableCount = FMath::Max(0, GetTotalCountOfItem(ItemId) - ReservedConsumableCounts.FindRef(ItemId));
	if (AvailableCount <= 0)
	{
		return false;
	}

	for (int32 Index = Items.Num() - 1; Index >= 0; --Index)
	{
		FItemStack& Stack = Items[Index];
		if (Stack.ItemData.ID != ItemId || Stack.Count <= 0)
		{
			continue;
		}
		--Stack.Count;
		if (Stack.Count <= 0)
		{
			Stack = FItemStack();
		}
		return true;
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

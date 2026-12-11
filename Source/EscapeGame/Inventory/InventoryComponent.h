// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/ItemData.h"
#include "InventoryComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnInventoryItemAdded, const FItemData&, ItemData, int32, AddedCount);

/**
 * 角色背包容器与物品事务组件。
 * 负责槽位堆叠、拆分、丢弃、标记，以及异步蒙太奇消耗/增益物品的预留-提交-回滚事务。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInventoryComponent();

protected:
	/** 初始化固定容量槽位数组。 */
	virtual void BeginPlay() override;

	/** 组件销毁时释放尚未提交的物品预留。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	/** 固定长度的背包槽位数组；下标 0..4 同时映射为快捷栏槽位。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (DisplayName = "背包物品列表"))
	TArray<FItemStack> Items;

	/** 背包内容或标记发生变化时广播，驱动菜单与快捷栏增量刷新。 */
	UPROPERTY(BlueprintAssignable, Category = "Inventory", meta = (DisplayName = "背包更新事件"))
	FOnInventoryUpdated OnInventoryUpdated;

	/** 物品实际成功入包（AddedCount > 0）且完成 OnInventoryUpdated 后广播，供任务系统桥接监听。 */
	UPROPERTY(BlueprintAssignable, Category = "Inventory", meta = (DisplayName = "物品入包事件"))
	FOnInventoryItemAdded OnItemAdded;

	/**
	 * 基于当前槽位只读副本模拟全部堆叠合并与空槽分配，判断能否完整容纳整批物品请求。
	 * 若任意请求 ItemID 无效或数量 <= 0 返回 false；不修改背包任何状态。
	 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool CanFitItems(const TArray<FItemGrantRequest>& Requests) const;

	/**
	 * 添加物品到背包。
	 * 优先合并到同类未满堆叠槽位，剩余数量再分配到首个空槽。
	 * @param InItemData 要添加的物品静态数据
	 * @param InCount 请求添加数量
	 * @return 背包已满时未能存入的剩余数量（0 表示全部存入）
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 AddItem(const FItemData& InItemData, int32 InCount);

	/** 从未预留库存中倒序扣减指定数量的物品。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void RemoveItem(const FItemData& InItemData, int32 InCount);

	/** 查询背包中指定 ItemID 的总数量（含已预留数量）。 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetTotalCountOfItem(FName ItemID) const;

	/** 查询背包中指定 ItemID 尚未被异步动作预留的可用数量。 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetUnreservedCountOfItem(FName ItemID) const;

	/** 使用指定槽位物品：消耗品与增益物品转入异步蒙太奇预留事务，防具/饰品/武器路由至装备组件执行原子穿戴与换装，其他物品执行同步校验与使用。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void UseItem(int32 SlotIndex);

	/** 尝试使用指定槽位物品并返回是否成功发起/完成使用，供背包 UI 输出精确反馈。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool TryUseItem(int32 SlotIndex);

	/**
	 * 为异步蒙太奇物品（如 Consumable / BuffItem）创建带未预留库存与 CanUse 校验的预留事务。
	 * 供主仓异步能力对接使用，防止单份物品在动画播放期间被重复触发或丢弃。
	 */
	bool ReserveItemForAsyncUse(int32 SlotIndex, FGuid& OutReservationId);

	/** 为指定消耗品创建稳定 ItemID 预留并启动喝药 Ability。 */
	bool StartConsumableUse(int32 SlotIndex);

	/** 为指定增益物品创建稳定 ItemID 预留并启动 Buff Ability，确保 Notify 提交前打断可无损回滚。 */
	bool StartBuffItemUse(int32 SlotIndex);

	/** Notify 帧原子提交已预留物品的数量扣减与最终效果；一次预留最多成功提交一次。 */
	bool CommitConsumableUse(const FGuid& ReservationId);

	/** Notify 前取消动作时释放指定预留，不扣减库存。 */
	void CancelConsumableUse(const FGuid& ReservationId);

	/** 背包总容量（默认 30 格）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Inventory", meta = (DisplayName = "背包容量"))
	int32 InventoryCapacity = 30;

	/** 原地交换两个合法槽位的堆叠数据并通知 UI 刷新。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void SwapSlots(int32 IndexA, int32 IndexB);

	/** 拖拽落槽辅助：若两槽为同种可堆叠物品且目标未满则优先合并堆叠，否则原地交换。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool MoveOrMergeSlot(int32 SourceIndex, int32 TargetIndex);

	/** 查询当前堆叠能否拆分；不改变物品数量或动作预留。 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool CanSplitStack(int32 SlotIndex) const;

	/** 拆出指定数量到首个空格，返回目标槽位；失败返回 INDEX_NONE。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 SplitStack(int32 SlotIndex, int32 Count);

	/** 查询指定槽位当前允许丢弃的最大数量（扣除同 ItemID 的异步动作预留）。 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetDiscardableCount(int32 SlotIndex) const;

	/** 仅移除指定槽位的未预留数量；不生成世界拾取物，不影响其他堆叠。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool DiscardFromSlot(int32 SlotIndex, int32 Count);

	/** 切换指定堆叠的玩家标记。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ToggleStackMarked(int32 SlotIndex);

private:
	enum class EConsumableReservationState : uint8
	{
		Reserved,
		Committing
	};

	struct FConsumableUseReservation
	{
		/** 此次动作预留的稳定物品 ID，不依赖背包槽位位置。 */
		FName ItemId = NAME_None;
		/** 发起使用时的来源槽位，提交扣减时优先扣除该槽位。 */
		int32 PreferredSlotIndex = INDEX_NONE;
		/** Notify 提交时执行效果所需的物品数据快照。 */
		FItemData ItemData;
		/** 防止同一预留在效果回调重入时重复提交。 */
		EConsumableReservationState State = EConsumableReservationState::Reserved;
	};

	/** 当前动作编号到其预留物品数据的映射。 */
	TMap<FGuid, FConsumableUseReservation> ConsumableReservations;

	/** 按 ItemID 汇总锁定数量，普通使用、开门和丢弃操作均不得消费这些数量。 */
	TMap<FName, int32> ReservedConsumableCounts;

	/** 统一校验槽位合法性、未预留库存、角色存活与 ItemLogic::CanUse，并登记一条预留记录。 */
	bool CreateItemUseReservation(int32 SlotIndex, FGuid& OutReservationId);

	/** 优先从 PreferredSlotIndex 扣减 1 份未预留物品；若源槽位已挪空或被交换则倒序回退查找同 ItemID 槽位。 */
	bool RemoveOneUnreservedItemPreferringSlot(FName ItemId, int32 PreferredSlotIndex);

	/** 减少一个动作对 ItemID 的预留计数。 */
	void ReleaseReservedCount(FName ItemId);
};

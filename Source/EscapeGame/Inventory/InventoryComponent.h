// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/ItemData.h"
#include "InventoryComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryUpdated);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class ESCAPEGAME_API UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UInventoryComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	/** 组件销毁时释放尚未提交的消耗品预留。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Inventory", meta = (DisplayName = "背包物品列表"))
	TArray<FItemStack>Items;

	UPROPERTY(BlueprintAssignable, Category = "Inventory", meta = (DisplayName = "背包更新事件"))
	FOnInventoryUpdated OnInventoryUpdated;

	/**
	 * 添加物品到背包 (最复杂的逻辑都在这里！)
	 * @param InItemData - 要添加的物品	数据
	 * @param InCount - 添加多少个？
	 * @return 剩下的没存下的数量 (0表示全存进去了)
	 */
	//引用传递 避免拷贝开销
	//相当于直接找到对应的内存地址
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 AddItem(const FItemData &InItemData, int32 InCount);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void RemoveItem(const FItemData &InItemData, int32 InCount);

	// 辅助：获取物品数量
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 GetTotalCountOfItem(FName ItemID);
	
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void UseItem(int32 SlotIndex);

	/** 为指定消耗品创建稳定 ItemID 预留并启动喝药 Ability。 */
	bool StartConsumableUse(int32 SlotIndex);
	/** Notify 帧提交已预留消耗品的效果与数量变更；一次动作最多成功一次。 */
	bool CommitConsumableUse(const FGuid& ReservationId);
	/** Notify 前取消动作时释放指定消耗品预留。 */
	void CancelConsumableUse(const FGuid& ReservationId);

	/*UPROPERTY(BlueprintReadWrite,Category="Inventory")
	TMap<FGameplayTag, double>LastUseTime;*/

	// 背包容量 (比如 20 格)
	UPROPERTY(EditDefaultsOnly, Category = "Inventory", meta = (DisplayName = "背包容量"))
	int32 InventoryCapacity = 30;

	// ?? 核心功能：交换两个格子的物品
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void SwapSlots(int32 IndexA, int32 IndexB);

	/** 查询当前堆叠能否拆分；不改变物品数量或消耗品预留。 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool CanSplitStack(int32 SlotIndex) const;

	/** 拆出指定数量到首个空格，返回目标槽位；失败返回 INDEX_NONE。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 SplitStack(int32 SlotIndex, int32 Count);

	/** 查询允许丢弃的数量，扣除同 ItemID 的喝药动作预留。 */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetDiscardableCount(int32 SlotIndex) const;

	/** 仅移除指定槽位的数量；不生成世界拾取物，不影响其他堆叠。 */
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
		FName ItemId;
		/** Notify 提交时执行效果所需的物品数据快照。 */
		FItemData ItemData;
		/** 防止同一预留在效果回调重入时重复提交。 */
		EConsumableReservationState State = EConsumableReservationState::Reserved;
	};

	/** 当前动作编号到其预留物品数据的映射。 */
	TMap<FGuid, FConsumableUseReservation> ConsumableReservations;
	/** 按 ItemID 汇总锁定数量，普通使用和移除操作不得消费这些数量。 */
	TMap<FName, int32> ReservedConsumableCounts;

	/** 从指定 ItemID 的未预留数量中移除一份物品。 */
	bool RemoveOneUnreservedItem(FName ItemId);
	/** 减少一个动作对 ItemID 的预留计数。 */
	void ReleaseReservedCount(FName ItemId);

		
};

#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Equipment/EscapeEquipmentTypes.h"
#include "EquipmentComponent.generated.h"

class UAbilitySystemComponent;
class UEquipmentDefinition;
class UEscapeEquipmentSaveGame;
class UInventoryComponent;
class UItemDefinition;
class UWeaponDefinition;

/** 装备槽位变更事件；ChangedSlot 为 None 时表示全量重建（如读档或清空）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapeEquipmentChanged, EEquipmentSlot, ChangedSlot);

/**
 * 角色 11 槽装备运行时组件（主武器 + 10 个防具/饰品槽位）。
 * 负责穿戴/卸下/原位换装事务、常驻 GAS 属性加成与标签同步，以及 SaveGame 持久化读写闭环。
 */
UCLASS(ClassGroup = (Equipment), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEquipmentComponent();

	/** 任一装备槽穿戴、替换、卸下或读档重建时广播，供属性菜单与背包界面刷新。 */
	UPROPERTY(BlueprintAssignable, Category = "Equipment", meta = (DisplayName = "装备变更事件"))
	FOnEscapeEquipmentChanged OnEquipmentChanged;

	/** 角色初始默认穿戴的防具与饰品配置（BeginPlay 时自动穿戴并施加 GAS 属性加成）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment|Defaults", meta = (DisplayName = "默认防具与饰品配置"))
	TMap<EEquipmentSlot, TObjectPtr<UEquipmentDefinition>> DefaultEquipment;

	/** 装备独立持久化使用的默认存档槽名。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Save", meta = (DisplayName = "装备存档槽名称"))
	FString EquipmentSaveSlotName = TEXT("EscapeEquipmentSlot");

	/** 装备独立持久化使用的默认用户索引。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Save", meta = (DisplayName = "装备存档用户索引"))
	int32 EquipmentSaveUserIndex = 0;

	/** 是否在 BeginPlay 自动从存档槽恢复装备；默认关闭以避免干扰测试或默认配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Save", meta = (DisplayName = "开局自动读取装备存档"))
	bool bAutoLoadFromSaveSlot = false;

	/** 当前角色状态是否允许穿脱装备（死亡、受击硬控或主动战斗动作期间禁止）。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool CanModifyEquipment() const;

	/** 判断给定物品数据应穿戴到哪个槽位；若不可穿戴或目标槽不匹配则返回 None。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	EEquipmentSlot ResolveTargetSlotForItem(const FItemData& ItemData, EEquipmentSlot PreferredSlot = EEquipmentSlot::None) const;

	/**
	 * 从背包指定槽位原子穿戴装备；若目标装备槽已有旧装备则原地互换回该背包槽位（满包亦可安全换装）。
	 * @param InventorySlotIndex 背包槽位索引
	 * @param PreferredSlot 可选目标槽位（None 时按装备定义自动解析，双戒槽优先选空槽）
	 */
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool EquipFromInventorySlot(int32 InventorySlotIndex, EEquipmentSlot PreferredSlot = EEquipmentSlot::None);

	/**
	 * 直接穿戴一件装备（用于初始配置、读档或脚本调用），不经过背包扣减。
	 * 若目标槽已有旧装备，可经 OutReplacedItem 返回被顶替的条目。
	 */
	bool EquipItemDirect(
		const FItemData& InItemData,
		EEquipmentSlot PreferredSlot = EEquipmentSlot::None,
		bool bInMarked = false,
		FEquippedItemEntry* OutReplacedItem = nullptr);

	/** 蓝图友好入口：直接穿戴指定装备定义数据资产。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool EquipDefinitionDirect(UEquipmentDefinition* EquipmentDef, EEquipmentSlot PreferredSlot = EEquipmentSlot::None);

	/** 卸下指定槽位的装备并原子放回背包首个空槽；背包已满时拒绝卸下并返回 false。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool UnequipSlotToInventory(EEquipmentSlot Slot);

	/** 直接卸下指定槽位装备并回收其 GAS 效果，不放回背包。 */
	bool UnequipSlotDirect(EEquipmentSlot Slot, FEquippedItemEntry* OutRemovedItem = nullptr);

	/** 蓝图友好入口：直接卸下指定槽位装备。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool UnequipSlot(EEquipmentSlot Slot);

	/** 清空全部已装备槽位并回收全部 GAS 加成。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	void ClearAllEquipment();

	/** 由 AEscapeGameCharacter::EquipWeapon / UnequipWeapon 调用，双向同步主武器槽与 GAS 加成。 */
	void SyncMainWeaponFromCharacter(UWeaponDefinition* WeaponDef);

	/** 当宿主 ASC 初始化完成后重新应用全部已穿戴槽位的常驻 GAS 加成（幂等）。 */
	void ReapplyAllGASModifiers();

	/** 查询指定槽位当前是否穿戴了装备。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool IsSlotOccupied(EEquipmentSlot Slot) const;

	/** 查询指定槽位的运行时装备条目快照。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool GetEquippedEntry(EEquipmentSlot Slot, FEquippedItemEntry& OutEntry) const;

	/** 获取指定槽位已穿戴物品的行为定义（UEquipmentDefinition 或 UWeaponDefinition）。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	UItemDefinition* GetEquippedDefinition(EEquipmentSlot Slot) const;

	/** 获取指定槽位已穿戴的防具/饰品定义；主武器或空槽返回 nullptr。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	UEquipmentDefinition* GetEquippedEquipmentDef(EEquipmentSlot Slot) const;

	/** 汇总全部已穿戴装备提供的总属性加成。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	FEquipmentStatBonus GetTotalStatBonus() const;

	/** 获取当前已装备槽位数量（0..11）。 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	int32 GetEquippedCount() const { return EquippedItems.Num(); }

	/** 导出全部已装备槽位的持久化记录数组（可嵌入外部总存档或独立存档）。 */
	UFUNCTION(BlueprintPure, Category = "Equipment|Save")
	TArray<FEquipmentSaveRecord> ExportSaveRecords() const;

	/** 从持久化记录数组重建全部装备槽位与 GAS 属性加成。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment|Save")
	bool ImportSaveRecords(const TArray<FEquipmentSaveRecord>& Records);

	/** 将当前装备状态写入指定 SaveGame 对象。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment|Save")
	bool WriteToSaveGame(UEscapeEquipmentSaveGame* SaveGameObj) const;

	/** 从指定 SaveGame 对象恢复装备状态与 GAS 加成。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment|Save")
	bool ReadFromSaveGame(const UEscapeEquipmentSaveGame* SaveGameObj);

	/** 将当前装备保存到指定本地存档槽（留空使用 EquipmentSaveSlotName / UserIndex）。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment|Save")
	bool SaveEquipmentToSlot(const FString& SlotName = TEXT(""), int32 UserIndex = -1) const;

	/** 从指定本地存档槽读取并恢复装备（留空使用 EquipmentSaveSlotName / UserIndex）。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment|Save")
	bool LoadEquipmentFromSlot(const FString& SlotName = TEXT(""), int32 UserIndex = -1);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 单个槽位已施加到 ASC 的常驻 GAS 效果与松散标签追踪记录。 */
	struct FSlotAppliedGASState
	{
		FActiveGameplayEffectHandle StatBonusHandle;
		TArray<FActiveGameplayEffectHandle> AdditionalEffectHandles;
		FGameplayTagContainer AppliedLooseTags;
	};

	/** 按槽位保存的运行时装备表。 */
	UPROPERTY(Transient)
	TMap<EEquipmentSlot, FEquippedItemEntry> EquippedItems;

	/** 各槽位当前活跃的 GAS 效果句柄表（不序列化）。 */
	TMap<EEquipmentSlot, FSlotAppliedGASState> ActiveGASStates;

	/** 防止与 AEscapeGameCharacter::EquipWeapon 双向同步时重入。 */
	bool bSyncingMainWeapon = false;

	/** 解析宿主 AbilitySystemComponent。 */
	UAbilitySystemComponent* ResolveOwnerASC() const;

	/** 解析宿主 InventoryComponent。 */
	UInventoryComponent* ResolveOwnerInventory() const;

	/** 为单个槽位施加常驻 GAS 属性加成、附加被动效果与松散标签（先清旧再施新，保证幂等）。 */
	void ApplySlotGASModifiers(EEquipmentSlot Slot);

	/** 精确移除单个槽位对应的常驻 GAS 效果与松散标签。 */
	void RemoveSlotGASModifiers(EEquipmentSlot Slot);

	/** 从 UEquipmentDefinition 或 UWeaponDefinition 提取常驻属性加成。 */
	static bool ExtractStatBonus(const UItemDefinition* Definition, FEquipmentStatBonus& OutBonus);

	/** 构造用于直接穿戴 UEquipmentDefinition 的 FItemData 快照。 */
	static FItemData BuildItemDataFromDefinition(UEquipmentDefinition* EquipmentDef);

	/** 构造用于同步 UWeaponDefinition 的 FItemData 快照。 */
	static FItemData BuildItemDataFromWeapon(UWeaponDefinition* WeaponDef);

	/** 解析槽位名称与用户索引的有效值。 */
	void ResolveSaveSlotParams(const FString& InSlotName, int32 InUserIndex, FString& OutSlotName, int32& OutUserIndex) const;
};

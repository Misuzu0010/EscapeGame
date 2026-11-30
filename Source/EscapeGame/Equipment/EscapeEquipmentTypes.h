#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemData.h"
#include "EscapeEquipmentTypes.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogEscapeEquipment, Log, All);

/** 角色可穿戴装备槽位枚举；与 WBP_CharacterAttributesMenu 中全部 11 个槽位严格一一对应。 */
UENUM(BlueprintType)
enum class EEquipmentSlot : uint8
{
	None       UMETA(DisplayName = "无"),
	MainWeapon UMETA(DisplayName = "主武器"),
	Offhand    UMETA(DisplayName = "副手"),
	Helmet     UMETA(DisplayName = "头部防具"),
	Chest      UMETA(DisplayName = "胸甲"),
	Gloves     UMETA(DisplayName = "护手"),
	Legs       UMETA(DisplayName = "腿甲"),
	Boots      UMETA(DisplayName = "战靴"),
	Amulet     UMETA(DisplayName = "护符"),
	RelicBelt  UMETA(DisplayName = "腰带圣物"),
	RingLeft   UMETA(DisplayName = "左戒"),
	RingRight  UMETA(DisplayName = "右戒")
};

/** 装备稀有度分级，供 UI 边框配色与悬浮提示使用。 */
UENUM(BlueprintType)
enum class EEquipmentRarity : uint8
{
	Common    UMETA(DisplayName = "普通"),
	Uncommon  UMETA(DisplayName = "优秀"),
	Rare      UMETA(DisplayName = "精良"),
	Epic      UMETA(DisplayName = "史诗"),
	Legendary UMETA(DisplayName = "传说")
};

/** 单件装备提供的常驻 GAS 战斗属性加成。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FEquipmentStatBonus
{
	GENERATED_BODY()

	/** 最大生命值加成。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Stats", meta = (DisplayName = "最大生命加成"))
	float MaxHealthBonus = 0.0f;

	/** 最大耐力值加成。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Stats", meta = (DisplayName = "最大耐力加成"))
	float MaxStaminaBonus = 0.0f;

	/** 最大架势值加成。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Stats", meta = (DisplayName = "最大架势加成"))
	float MaxPostureBonus = 0.0f;

	/** 攻击力加成。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Stats", meta = (DisplayName = "攻击力加成"))
	float AttackPowerBonus = 0.0f;

	/** 防御力加成。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Stats", meta = (DisplayName = "防御力加成"))
	float DefenseBonus = 0.0f;

	/** 暴击率加成（百分点，例如 5 表示 +5%）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Stats", meta = (DisplayName = "暴击率加成(%)"))
	float CriticalChanceBonus = 0.0f;

	/** 暴击伤害加成（百分点，例如 20 表示 +20%）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Stats", meta = (DisplayName = "暴击伤害加成(%)"))
	float CriticalDamageBonus = 0.0f;

	/** 是否包含至少一项非零属性加成。 */
	bool HasAnyBonus() const;

	/** 生成适合详情面板与悬浮提示展示的多行属性摘要。 */
	FString BuildSummaryString() const;

	FEquipmentStatBonus operator+(const FEquipmentStatBonus& Other) const;
	FEquipmentStatBonus& operator+=(const FEquipmentStatBonus& Other);
};

/** 单个装备槽当前的运行时装备条目。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FEquippedItemEntry
{
	GENERATED_BODY()

	/** 所属装备槽位。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (DisplayName = "装备槽位"))
	EEquipmentSlot Slot = EEquipmentSlot::None;

	/** 已穿戴物品的完整快照数据，卸下时原样归还背包。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (DisplayName = "已装备物品数据"))
	FItemData ItemData;

	/** 保留该装备在背包中的玩家标记状态，换装或卸下后不丢失。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (DisplayName = "保留标记"))
	bool bMarked = false;

	/** 判断该条目是否持有有效已穿戴装备。 */
	bool IsValidEntry() const;
};

/** 单个装备槽位的持久化存档记录（使用软路径保证跨启动安全反序列化）。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FEquipmentSaveRecord
{
	GENERATED_BODY()

	/** 存档对应的装备槽位。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "装备槽位"))
	EEquipmentSlot Slot = EEquipmentSlot::None;

	/** 物品唯一标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "物品标识"))
	FName ItemID = NAME_None;

	/** 物品大类枚举，显式初始化为防具避免未初始化反射告警。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "物品类型"))
	EItemType ItemType = EItemType::Armor;

	/** 物品名称与描述快照。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "物品名称与说明"))
	FItemText ItemText;

	/** 物品行为/装备定义数据资产软路径（UEquipmentDefinition 或 UWeaponDefinition）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "装备定义资产路径"))
	FSoftObjectPath ItemLogicPath;

	/** 物品 2D 图标软路径。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "图标资产路径"))
	FSoftObjectPath IconPath;

	/** 物品场景静态网格软路径。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "场景网格路径"))
	FSoftObjectPath WorldMeshPath;

	/** 是否保留玩家星标标记。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save", meta = (DisplayName = "已标记"))
	bool bMarked = false;
};

namespace EscapeEquipmentHelpers
{
	/** 返回装备槽位对应的中文显示名称。 */
	ESCAPEGAME_API FText GetSlotDisplayName(EEquipmentSlot Slot);

	/** 返回装备槽位在 WBP_CharacterAttributesMenu 中的控件名称。 */
	ESCAPEGAME_API FName GetSlotWidgetName(EEquipmentSlot Slot);

	/** 返回稀有度对应的中文显示名称。 */
	ESCAPEGAME_API FText GetRarityDisplayName(EEquipmentRarity Rarity);

	/** 返回稀有度对应的默认边框色调。 */
	ESCAPEGAME_API FLinearColor GetRarityTintColor(EEquipmentRarity Rarity);

	/** 返回全部 11 个可穿戴装备槽位（不含 None）的稳定顺序数组。 */
	ESCAPEGAME_API const TArray<EEquipmentSlot>& GetAllEquipableSlots();

	/** 判断给定槽位是否为戒指槽位（左戒/右戒）。 */
	ESCAPEGAME_API bool IsRingSlot(EEquipmentSlot Slot);
}

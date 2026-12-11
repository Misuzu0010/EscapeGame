#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ItemData.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogEscapeInventory, Log, All);

class UItemDefinition;
class UStaticMesh;
class UTexture2D;

/** 物品大类枚举；顺序与现有 DataTable / 背包 UI 下拉筛选保持严格一致。 */
UENUM(BlueprintType)
enum class EItemType : uint8
{
	// 工具类：用来解谜、触发机关
	Key        UMETA(DisplayName = "钥匙"),
	Tool       UMETA(DisplayName = "工具"),

	// 消耗品：回血、增益、临时道具
	Consumable UMETA(DisplayName = "消耗品"),
	BuffItem   UMETA(DisplayName = "增益物品"),

	// 装备类：武器/防具/护符
	Weapon     UMETA(DisplayName = "武器"),
	Armor      UMETA(DisplayName = "防具"),
	Accessory  UMETA(DisplayName = "饰品"),

	// 任务道具：剧情或解谜必需品
	QuestItem  UMETA(DisplayName = "任务物品")
};

/** 物品名称与描述文本容器。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FItemText
{
	GENERATED_BODY()

	/** 物品显示名称。 */
	UPROPERTY(EditAnywhere, Category = "Item Text", meta = (DisplayName = "物品名称"))
	FText Name;

	/** 物品详情与提示说明文本。 */
	UPROPERTY(EditAnywhere, Category = "Item Text", meta = (DisplayName = "物品说明"))
	FText Description;
};

/**
 * 物品静态数据表行结构。
 * 物品实际使用行为的单一真源为 ItemLogic (UItemDefinition)；
 * 下方历史数值字段保留用于兼容既有 DataTable 与蓝图资产反序列化，禁止删除或重命名。
 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FItemData : public FTableRowBase
{
	GENERATED_BODY()

	/** 道具类型；显式初始化为 0 号枚举值以消除 UE 5.7 未初始化反射属性警告。 */
	UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品类型"))
	EItemType ItemType = EItemType::Key;

	/** 道具唯一标识（与 DataTable 行名对应）。 */
	UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品标识"))
	FName ID = NAME_None;

	/** 道具名字与描述文本。 */
	UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品名称与说明"))
	FItemText ItemText;

	/** 道具在背包与快捷栏中的 2D 图标纹理。 */
	UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品图标"))
	TObjectPtr<UTexture2D> Icon = nullptr;

	/** 默认拾取/生成数量。 */
	UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "默认数量"))
	int32 DefaultCount = 1;

	/** 物品使用行为与堆叠规则的单一真源（UItemDefinition 数据资产）。 */
	UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品行为配置"))
	TObjectPtr<UItemDefinition> ItemLogic = nullptr;

	/** 历史兼容字段：生命恢复量（实际行为以 ItemLogic 配置为准）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "生命恢复量"))
	float RestoreHealthAmount = 0.0f;

	/** 历史兼容字段：移动速度提升量（实际行为以 ItemLogic 配置为准）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "移动速度提升量"))
	float SpeedBoostAmount = 0.0f;

	/** 历史兼容字段：伤害提升量（实际行为以 ItemLogic 配置为准）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "伤害提升量"))
	float DamageBoostAmount = 0.0f;

	/** 历史兼容字段：伤害增益持续时长（秒，实际行为以 ItemLogic 配置为准）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "伤害增益持续时长"))
	float DamageBoostTime = 0.0f;

	/** 物品在世界场景中作为拾取物展示的静态网格。 */
	UPROPERTY(EditAnywhere, Category = "Item Representation", meta = (DisplayName = "场景显示网格"))
	TObjectPtr<UStaticMesh> WorldMesh = nullptr;

	/** 判断当前物品定义是否具有合法的非空唯一标识。 */
	FORCEINLINE bool IsValidItem() const
	{
		return !ID.IsNone();
	}
};

/** 背包单个槽位持有的运行时堆叠数据。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FItemStack
{
	GENERATED_BODY()

	/** 当前槽位存放的物品数据快照。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "物品数据"))
	FItemData ItemData;

	/** 当前槽位的实际堆叠数量；小于等于 0 视为空槽。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "堆叠数量"))
	int32 Count = 0;

	/** 玩家标记状态；随堆叠交换与拆分保留，用于背包筛选与高亮提示。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (DisplayName = "已标记"))
	bool bMarked = false;

	/** 判断该槽位是否为空（数量不足或缺少有效物品 ID）。 */
	FORCEINLINE bool IsEmpty() const
	{
		return Count <= 0 || !ItemData.IsValidItem();
	}

	/** 判断该槽位是否包含有效可操作的物品堆叠。 */
	FORCEINLINE bool IsValidStack() const
	{
		return !IsEmpty();
	}
};

/** 批量预检或发放物品的单个请求条目（供背包容量模拟、宝箱与任务发奖复用）。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FItemGrantRequest
{
	GENERATED_BODY()

	/** 待存入物品静态数据。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (DisplayName = "物品数据"))
	FItemData ItemData;

	/** 待存入数量（需大于 0）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (ClampMin = "1", DisplayName = "存入数量"))
	int32 Count = 1;
};

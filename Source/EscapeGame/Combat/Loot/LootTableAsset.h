#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Math/RandomStream.h"
#include "LootTableAsset.generated.h"

class UDataTable;

/** 战利品掉落表中的单条候选项配置。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FLootDropEntry
{
	GENERATED_BODY()

	/** 对应物品数据表（DT_ItemData）的行名标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (DisplayName = "物品标识"))
	FName ItemID = NAME_None;

	/** 单次掉落的最小数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1", DisplayName = "最小数量"))
	int32 MinCount = 1;

	/** 单次掉落的最大数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1", DisplayName = "最大数量"))
	int32 MaxCount = 1;

	/** 独立保底池中该条目的触发概率（0..1）；在随机池中主要依据 Weight 抽签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "独立触发概率"))
	float DropChance = 1.0f;

	/** 在 RandomPool 加权随机池中的抽取权重（> 0 有效）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0.0", DisplayName = "随机池权重"))
	float Weight = 1.0f;
};

/** 掉落表一次抽取产出的最终物品与数量结果。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FLootRolledItem
{
	GENERATED_BODY()

	/** 抽中的物品标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (DisplayName = "物品标识"))
	FName ItemID = NAME_None;

	/** 抽中的数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1", DisplayName = "数量"))
	int32 Count = 1;
};

/**
 * 敌人通用战利品掉落数据资产。
 * 支持确定性 FRandomStream 抽签、保底掉落池与加权随机池，供 UEnemyLootDropComponent 在敌人真实死亡时消费。
 */
UCLASS(BlueprintType)
class ESCAPEGAME_API ULootTableAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 物品数据表引用（用于解析掉落物静态数据与类型；为空时组件回退默认 DT_ItemData）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (DisplayName = "物品数据表"))
	TObjectPtr<UDataTable> ItemDataTable = nullptr;

	/** 独立判定池：逐条按 DropChance 独立判定是否掉落（常用于精英保底掉落）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (DisplayName = "保底掉落列表"))
	TArray<FLootDropEntry> GuaranteedDrops;

	/** 加权随机池：每次抽签按 Weight 从池中抽取一项。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (DisplayName = "加权随机掉落池"))
	TArray<FLootDropEntry> RandomPool;

	/** 每次随机池抽签的整体触发概率（0..1）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "随机池触发概率"))
	float RandomPoolTriggerChance = 0.65f;

	/** 从 RandomPool 执行抽签的总次数。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "0", DisplayName = "随机抽取次数"))
	int32 RandomRollCount = 1;

	/** 使用指定随机流确定性抽取本次掉落物品列表。 */
	UFUNCTION(BlueprintCallable, Category = "Loot")
	void RollDrops(UPARAM(ref) FRandomStream& Rng, TArray<FLootRolledItem>& OutDrops) const;
};

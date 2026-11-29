// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemData.h"

/** 背包显示排序方式；仅调整展示顺序，不改动底层真实槽位与快捷栏映射。 */
enum class EInventorySortMode : uint8
{
	SlotOrder = 0,
	ByName = 1,
	ByType = 2,
	ByQuantityDesc = 3
};

/** 背包按当前堆叠数量的筛选方式。 */
enum class EInventoryQuantityFilter : uint8
{
	All = 0,
	SingleOnly = 1,
	StackedOnly = 2
};

/** 背包按玩家标记状态的筛选方式。 */
enum class EInventoryMarkFilter : uint8
{
	All = 0,
	MarkedOnly = 1,
	UnmarkedOnly = 2
};

/** 背包数量确认弹窗当前锁定的待执行动作。 */
enum class EInventoryPendingModalAction : uint8
{
	None = 0,
	Split = 1,
	Discard = 2
};

/**
 * 背包视图筛选与排序纯数据状态模型。
 * 独立于 UMG/Slate 控件树，便于在无头自动化测试中直接验证分类、搜索、标记与稳定排序逻辑。
 */
struct ESCAPEGAME_API FInventoryFilterState
{
	/** 当前激活分类页签：0 装备、1 消耗品/增益、2 工具、3 钥匙/任务、4 全部、INDEX_NONE 全部。 */
	int32 ActiveCategory = INDEX_NONE;

	/** 当前显示排序模式。 */
	EInventorySortMode SortMode = EInventorySortMode::SlotOrder;

	/** 细分类型筛选：0 表示全部类型，其余值对应 static_cast<int32>(EItemType) + 1。 */
	int32 TypeFilter = 0;

	/** 堆叠数量筛选模式。 */
	EInventoryQuantityFilter QuantityFilter = EInventoryQuantityFilter::All;

	/** 玩家标记筛选模式。 */
	EInventoryMarkFilter MarkFilter = EInventoryMarkFilter::All;

	/** 已裁剪首尾空白的搜索关键字（匹配名称、描述与 ItemID）。 */
	FString SearchQuery;

	/** 当前是否存在任一处于生效状态的筛选条件（不含纯排序）。 */
	bool IsFiltered() const;

	/** 重置所有分类、筛选、排序与搜索条件到默认原槽位视图。 */
	void Reset();

	/** 判断单个堆叠是否满足当前的分类、类型、数量、标记与搜索关键字筛选。 */
	bool Matches(const FItemStack& Stack) const;

	/**
	 * 基于背包真实槽位数组构建可见槽位索引映射，并统计实际非空已用格数。
	 * 非筛选原槽位模式下完整保留中间空槽；非筛选排序模式下将空槽追加到末尾。
	 */
	void BuildVisibleSlotIndices(const TArray<FItemStack>& Items, TArray<int32>& OutVisibleIndices, int32& OutUsedCount) const;
};

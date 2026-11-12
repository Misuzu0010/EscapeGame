#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidgetPool.h"
#include "InventorySlotWidgetPool.generated.h"

class UInventorySlotWidget;
class UPanelWidget;

/** 格子对象池适配器：UE 管理 UObject/Slate 缓存，此处管理有序挂载和交互状态。 */
USTRUCT()
struct ESCAPEGAME_API FInventorySlotWidgetPool
{
	GENERATED_BODY()

public:
	FInventorySlotWidgetPool() = default;
	explicit FInventorySlotWidgetPool(UWidget& Owner);

	/** 仅增减数量差额；已有格子保持挂载，空闲格子按相同蓝图类复用。 */
	void Resize(UPanelWidget* Panel, TSubclassOf<UInventorySlotWidget> WidgetClass, int32 RequiredCount);
	/** 清理并归还活动格子；关闭界面时同时释放 Slate 缓存，保留 UObject 供下次领取。 */
	void ReleaseAll(bool bReleaseSlate = false);
	/** 所属 Widget 释放 Slate 时必须同步释放池内引用，避免循环引用。 */
	void ReleaseSlateResources();
	/** 所属 Widget 重建 Slate 后恢复活动格子的 Slate 缓存。 */
	void RebuildSlateResources();
	const TArray<TObjectPtr<UInventorySlotWidget>>& GetActiveSlots() const { return ActiveSlots; }

private:
	/** UE 内置实例池，同时缓存未使用的格子和底层 Slate 控件。 */
	UPROPERTY(Transient)
	FUserWidgetPool WidgetPool;
	/** 按显示顺序保存当前已挂载的格子，不包含已归还对象。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInventorySlotWidget>> ActiveSlots;
	/** 当前活动格子的蓝图类；切换类时清空旧类缓存。 */
	UPROPERTY(Transient)
	TSubclassOf<UInventorySlotWidget> ActiveWidgetClass;

	void ReleaseLast();
};

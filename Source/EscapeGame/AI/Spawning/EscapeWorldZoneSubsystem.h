#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "EscapeWorldZoneSubsystem.generated.h"

class AActor;

/** 世界功能分区类型，用于区分安全区与自由刷怪禁入区。 */
UENUM(BlueprintType)
enum class EEscapeWorldZoneType : uint8
{
	/** 安全区：禁止敌人索敌/追击与自由区刷怪。 */
	SafeZone UMETA(DisplayName = "安全区"),

	/** Boss 竞技场禁刷区：允许 Boss 正常战斗，但禁止自由区刷怪器向内采样生成小怪。 */
	BossArenaExclusion UMETA(DisplayName = "Boss竞技场禁刷区")
};

/**
 * 关卡级世界分区与复活检查点管理子系统。
 * 生命周期与所属 UWorld 严格绑定，关卡卸载后自动清理，避免跨世界残留弱引用或错误复活点。
 */
UCLASS()
class ESCAPEGAME_API UEscapeWorldZoneSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 注销所有区域缓存与检查点状态。 */
	virtual void Deinitialize() override;

	/** 将区域体积 Actor 注册到世界分区表（幂等更新类型）。 */
	UFUNCTION(BlueprintCallable, Category = "WorldZone")
	void RegisterZone(AActor* ZoneActor, EEscapeWorldZoneType ZoneType);

	/** 将区域体积 Actor 从世界分区表注销。 */
	UFUNCTION(BlueprintCallable, Category = "WorldZone")
	void UnregisterZone(AActor* ZoneActor);

	/** 查询指定世界坐标是否落入任意已注册安全区内。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone")
	bool IsLocationInSafeZone(const FVector& WorldLocation) const;

	/** 查询指定 Actor 当前位置是否落入任意已注册安全区内。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone")
	bool IsActorInSafeZone(const AActor* Actor) const;

	/** 查询指定世界坐标是否位于自由区刷怪禁入区（覆盖 SafeZone 与 BossArenaExclusion）。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone")
	bool IsLocationExcludedFromFreeRoamSpawn(const FVector& WorldLocation) const;

	/**
	 * 写入当前激活复活检查点。
	 * 仅在尚无检查点、新优先级 >= 当前优先级或 bForceOverride 为真时生效，避免低优先级区域回写覆盖近点锚点。
	 */
	UFUNCTION(BlueprintCallable, Category = "WorldZone|Checkpoint")
	bool SetActiveCheckpoint(
		const FTransform& CheckpointTransform,
		FGameplayTag LocationTag,
		int32 Priority = 0,
		bool bForceOverride = false);

	/** 查询当前世界是否已设置有效复活检查点。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone|Checkpoint")
	bool HasActiveCheckpoint() const { return bHasActiveCheckpoint; }

	/** 读取当前激活复活检查点变换；未设置时返回 false。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone|Checkpoint")
	bool GetActiveCheckpoint(FTransform& OutTransform) const;

	/** 读取当前激活复活检查点对应的区域标签。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone|Checkpoint")
	FGameplayTag GetActiveCheckpointLocationTag() const { return ActiveCheckpointLocationTag; }

	/** 读取当前激活复活检查点优先级。 */
	UFUNCTION(BlueprintPure, Category = "WorldZone|Checkpoint")
	int32 GetActiveCheckpointPriority() const { return ActiveCheckpointPriority; }

	/** 清空当前激活检查点（供测试或关卡重置使用）。 */
	UFUNCTION(BlueprintCallable, Category = "WorldZone|Checkpoint")
	void ClearActiveCheckpoint();

private:
	/** 已注册区域条目（使用弱指针避免阻止场景 Actor GC）。 */
	struct FRegisteredZoneEntry
	{
		TWeakObjectPtr<AActor> ZoneActor;
		EEscapeWorldZoneType ZoneType = EEscapeWorldZoneType::SafeZone;
	};

	/** 判断指定世界坐标是否落入单个区域 Actor 的盒体（支持旋转盒体，缺盒体时回退包围盒）。 */
	static bool IsLocationInsideZoneActor(const AActor* ZoneActor, const FVector& WorldLocation);

	/** 清理已经失效的弱指针条目。 */
	void PruneInvalidZones();

	/** 当前世界已注册的区域列表。 */
	TArray<FRegisteredZoneEntry> RegisteredZones;

	/** 是否已激活至少一个有效检查点。 */
	bool bHasActiveCheckpoint = false;

	/** 当前生效复活点世界变换。 */
	FTransform ActiveCheckpointTransform = FTransform::Identity;

	/** 当前生效复活点区域标签。 */
	FGameplayTag ActiveCheckpointLocationTag;

	/** 当前生效复活点优先级（Z0 默认 0，Z5 近点 10）。 */
	int32 ActiveCheckpointPriority = TNumericLimits<int32>::Lowest();
};

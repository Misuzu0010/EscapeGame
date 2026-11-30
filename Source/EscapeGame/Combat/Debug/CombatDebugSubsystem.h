#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "CombatDebugSubsystem.generated.h"

/** 最近一次战斗事件的调试快照。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatDebugEvent
{
	GENERATED_BODY()

	/** 事件发生时的世界时间。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "事件时间（秒）"))
	float TimeSeconds = 0.f;

	/** 事件名称，例如 Hit、Parry、DodgeIFrame 或 Ability。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "事件名称"))
	FString EventName;

	/** 事件来源对象名称。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "来源对象名称"))
	FString SourceName;

	/** 事件目标对象名称。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "目标对象名称"))
	FString TargetName;
};

/** 性能采样快照；线程/GPU 分项由 UE Stats 或 Insights 提供。 */
USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatDebugPerformanceSnapshot
{
	GENERATED_BODY()

	/** 当前帧的 FPS。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "当前帧率"))
	float FPS = 0.f;

	/** 当前帧时间，单位为毫秒。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "当前帧耗时（毫秒）"))
	float FrameTimeMs = 0.f;

	/** 当前世界中的 ASC 数量。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "能力系统组件数量"))
	int32 AbilitySystemComponentCount = 0;

	/** 当前缓存的最近事件数量。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "最近事件数量"))
	int32 RecentEventCount = 0;

	/** 当前遭遇阶段名称。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "当前遭遇阶段"))
	FString EncounterPhase;

	/** 当前波次索引；无波次时为 INDEX_NONE。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "当前波次索引"))
	int32 EncounterWaveIndex = INDEX_NONE;

	/** 当前遭遇中仍被导演追踪的活跃敌人数。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Debug", meta = (DisplayName = "遭遇中活跃敌人数"))
	int32 ActiveEncounterActorCount = 0;
};

/**
 * 战斗调试世界子系统。
 * 只接收显式事件和定时性能样本，不修改战斗状态，也不执行全场高频 Cast。
 */
UCLASS(Config = Game, DefaultConfig)
class ESCAPEGAME_API UCombatDebugSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UCombatDebugSubsystem();

	/** 是否显示世界空间战斗窗口辅助线。 */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadWrite, Category = "战斗调试", meta = (DisplayName = "绘制战斗窗口辅助线"))
	bool bDrawCombatWindows = true;

	/** 是否显示锁定目标辅助线。 */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadWrite, Category = "战斗调试", meta = (DisplayName = "绘制目标锁定辅助线"))
	bool bDrawTargeting = true;

	/** 是否显示攻击 Trace 辅助线。 */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadWrite, Category = "战斗调试", meta = (DisplayName = "绘制攻击检测辅助线"))
	bool bDrawAttackTrace = true;

	/** 是否显示性能分层辅助信息。 */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadWrite, Category = "战斗调试", meta = (DisplayName = "显示性能辅助信息"))
	bool bDrawPerformance = true;

	/** 记录一条战斗事件。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Debug")
	void RecordCombatEvent(const FString& EventName, AActor* SourceActor, AActor* TargetActor);

	/** 获取最近的战斗事件。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Debug")
	TArray<FCombatDebugEvent> GetRecentEvents() const { return RecentEvents; }

	/** 获取最近一次性能采样。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Debug")
	FCombatDebugPerformanceSnapshot GetPerformanceSnapshot() const { return PerformanceSnapshot; }

	/** 清空事件历史。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Debug")
	void ClearEvents();

	/** 由 EncounterDirector 写入阶段、波次和活跃敌人数快照。 */
	void UpdateEncounterState(const FString& PhaseName, int32 WaveIndex, int32 ActiveActorCount);

	/** Shipping 构建下禁止创建调试子系统，消除发布版本计时器与世界扫描开销。 */
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

protected:
	/** WorldSubsystem 初始化时启动低频性能采样。 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	/** WorldSubsystem 释放时停止采样并清空事件。 */
	virtual void Deinitialize() override;

private:
	/** 低频刷新帧率、帧时间和世界中 ASC 数量。 */
	void SamplePerformance();
	/** 将事件缓存裁剪到上限，避免调试数据持续增长。 */
	void PruneInvalidEvents();

	/** 最近事件最大缓存数量。 */
	static constexpr int32 MaxRecentEventCount = 32;

	/** 按时间顺序保存、具有固定数量上限的最近战斗事件缓存。 */
	UPROPERTY(Transient)
	TArray<FCombatDebugEvent> RecentEvents;

	/** 最近一次低频性能采样与遭遇状态的组合快照。 */
	UPROPERTY(Transient)
	FCombatDebugPerformanceSnapshot PerformanceSnapshot;

	/** 驱动性能快照低频刷新的计时器句柄。 */
	FTimerHandle PerformanceTimerHandle;
};

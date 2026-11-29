#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "CombatWindowComponent.generated.h"

class UAnimSequenceBase;
class USkeletalMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCombatWindowStateChanged, FGameplayTag, WindowTag);

/** 单个活跃时间轴脉冲窗口条目的运行时记录，严格绑定来源 MontageInstanceId 防止跨动画串扰。 */
USTRUCT()
struct FActiveCombatWindowEntry
{
	GENERATED_BODY()

	/** 窗口对应的唯一 GameplayTag。 */
	UPROPERTY()
	FGameplayTag WindowTag;

	/** 来源 Montage 播放实例编号；INDEX_NONE 表示非 Montage 或测试合成心跳脉冲。 */
	int32 MontageInstanceId = INDEX_NONE;

	/** 触发该窗口的骨骼网格组件。 */
	TWeakObjectPtr<USkeletalMeshComponent> SourceMesh;

	/** 触发该窗口的动画资源引用。 */
	TWeakObjectPtr<UAnimSequenceBase> SourceAnimation;

	/** 最近一次收到心跳时的合成脉冲纪元编号。 */
	uint64 PulsedEpoch = 0;

	/** 距离上次收到心跳的累计时间（秒）。 */
	float SecondsSinceLastPulse = 0.f;

	/** 上次心跳时 Montage 的播放位置（秒），用于检测动画继续播放但通知缺帧停脉的情况。 */
	float LastKnownMontagePosition = -1.f;

	/** Montage 位置前进却未收到本窗口心跳脉冲的连续次数。 */
	int32 MissedPulseAdvanceCount = 0;

	/** 是否允许无真实 Montage 的合成测试心跳在未续帧脉冲时自动过期回收。 */
	bool bAllowSyntheticHeartbeat = false;
};

/**
 * Layer 2A：带 MontageInstanceId 隔离与每帧心跳回收的战斗窗口托管组件。
 * 彻底取代“直接向 ASC 裸写 LooseTag”模式，根治动画打断/跳切导致的残留无敌、残留连招与幽灵 Hitbox。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UCombatWindowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatWindowComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 由 Arbiter 接管步进驱动时关闭独立重复 Tick。 */
	void SetManagedByArbiter(bool bInManaged);

	/**
	 * 注册或刷新一个窗口心跳脉冲。
	 * 同一 WindowTag 从无到有打开时，会对称同步 ASC 窗口广播与近战检测。
	 */
	void PulseWindow(
		const FGameplayTag& WindowTag,
		int32 MontageInstanceId = INDEX_NONE,
		USkeletalMeshComponent* SourceMesh = nullptr,
		UAnimSequenceBase* Animation = nullptr,
		bool bAllowSyntheticHeartbeat = false);

	/** 显式关闭匹配的窗口条目（按 MontageInstanceId 精确匹配；传 INDEX_NONE 时匹配同标签的旧/全局条目）。 */
	void EndWindowExplicit(const FGameplayTag& WindowTag, int32 MontageInstanceId = INDEX_NONE);

	/** 被动打断或死亡时强制关闭所有活跃窗口并对称清理 ASC/近战检测状态。 */
	void ForceCloseAllWindows(bool bEndAttackRuntime = true);

	/** 关闭归属于指定 Montage 实例的全部残留窗口（用于动作结束或切招即时扫尾）。 */
	void ForceCloseWindowsForMontage(int32 MontageInstanceId);

	/** 扫描并回收失效 Montage 实例或断脉超时的窗口条目，并递增脉冲纪元。 */
	void RefreshAndPruneWindows(float DeltaTime);

	/** 判断指定窗口标签当前是否处于激活开放状态。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Window")
	bool IsWindowOpen(const FGameplayTag& WindowTag) const;

	/** 判断指定窗口标签是否在特定 Montage 实例上处于开放状态。 */
	bool IsWindowOpenForMontage(const FGameplayTag& WindowTag, int32 MontageInstanceId) const;

	/** 获取当前托管的活跃窗口条目数量。 */
	int32 GetActiveWindowEntryCount() const { return ActiveWindows.Num(); }

	/** 导出当前开放的所有窗口标签集合，供调试面板或只读查询使用。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Window")
	FGameplayTagContainer GetOpenWindowTags() const;

	/** 当某个 WindowTag 由关闭转为首次打开时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Window")
	FOnCombatWindowStateChanged OnCombatWindowOpened;

	/** 当某个 WindowTag 全部条目归零并关闭时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Window")
	FOnCombatWindowStateChanged OnCombatWindowClosed;

private:
	/** 检查条目的来源 Montage 实例是否仍处于激活播放状态，并输出当前播放位置。 */
	bool EvaluateEntryValidity(FActiveCombatWindowEntry& Entry, bool& bOutIsValid) const;

	/** 对称向 ASC / AttackRuntime 通知窗口已关闭。 */
	void DispatchWindowOpened(const FActiveCombatWindowEntry& Entry);

	/** 对称向 ASC / AttackRuntime 通知窗口已关闭（最后一个条目退场时调用）。 */
	void DispatchWindowClosed(const FActiveCombatWindowEntry& Entry);

	/** 当前所有活跃窗口条目列表（支持同 Tag 多重叠通知引用计数）。 */
	UPROPERTY(Transient)
	TArray<FActiveCombatWindowEntry> ActiveWindows;

	/** 当前递增的合成心跳检测纪元编号。 */
	uint64 CurrentHeartbeatEpoch = 1;

	/** 是否由 Arbiter 在每帧步进中显式调用 RefreshAndPruneWindows。 */
	bool bManagedByArbiter = false;
};

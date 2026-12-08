#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "CombatWindowComponent.generated.h"

class UAnimSequenceBase;
class UEscapeAbilitySystemComponent;
class UEscapeAttackRuntimeComponent;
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

	/** 可选子通道/部位标识（如近战检测的 Axe、LeftHand、Tail），使同 Montage 上不同部位的重叠窗口独立共存。 */
	FName ChannelName = NAME_None;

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

	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 由 Arbiter 接管步进驱动时关闭独立重复 Tick。 */
	void SetManagedByArbiter(bool bInManaged);

	/**
	 * 注册或刷新一个窗口心跳脉冲。
	 * 同一 WindowTag 从无到有打开时，会对称同步 ASC 窗口广播与近战检测；不同 ChannelName 可在同一 Montage 上独立重叠共存。
	 */
	void PulseWindow(
		const FGameplayTag& WindowTag,
		int32 MontageInstanceId = INDEX_NONE,
		USkeletalMeshComponent* SourceMesh = nullptr,
		UAnimSequenceBase* Animation = nullptr,
		bool bAllowSyntheticHeartbeat = false,
		FName ChannelName = NAME_None);

	/** 显式关闭匹配的窗口条目（按 MontageInstanceId 与 ChannelName 精确匹配；MontageInstanceId=INDEX_NONE 且 ChannelName=None 时匹配同标签全部条目）。 */
	void EndWindowExplicit(
		const FGameplayTag& WindowTag,
		int32 MontageInstanceId = INDEX_NONE,
		FName ChannelName = NAME_None);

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

	/** 判断指定窗口标签是否在特定 Montage 实例的指定子通道（部位）上处于开放状态。 */
	bool IsWindowOpenForMontageChannel(const FGameplayTag& WindowTag, int32 MontageInstanceId, FName ChannelName) const;

	/** 获取当前托管的活跃窗口条目数量。 */
	int32 GetActiveWindowEntryCount() const { return ActiveWindows.Num(); }

	/** 导出当前开放的所有窗口标签集合，供调试面板或只读查询使用。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Window")
	FGameplayTagContainer GetOpenWindowTags() const;

	/** 非合成心跳窗口断脉超时的兜底回收秒数（防止动画停顿/跳帧导致窗口永久悬空）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Window", meta = (ClampMin = "0.05", DisplayName = "断脉超时兜底时长"))
	float StaleWindowTimeoutSeconds = 0.25f;

	/** 当某个 WindowTag 由关闭转为首次打开时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Window")
	FOnCombatWindowStateChanged OnCombatWindowOpened;

	/** 当某个 WindowTag 全部条目归零并关闭时广播。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Window")
	FOnCombatWindowStateChanged OnCombatWindowClosed;

private:
	/** 缓存宿主 ASC 与 AttackRuntimeComp 弱引用，避免每次窗口事件重复扫描组件列表。 */
	void CacheOwnerComponents();

	/** 获取缓存的宿主 ASC；若构造顺序导致尚未命中则在首次使用时补查一次。 */
	UEscapeAbilitySystemComponent* ResolveOwnerASC();

	/** 获取缓存的宿主攻击运行时组件。 */
	UEscapeAttackRuntimeComponent* ResolveOwnerAttackRuntime();

	/** 检查条目的来源 Montage 实例是否仍处于激活播放状态，并输出当前播放位置。 */
	bool EvaluateEntryValidity(FActiveCombatWindowEntry& Entry, bool& bOutIsValid) const;

	/** 聚合层：仅在某 WindowTag 从 0 条目变为 1 条目时通知 ASC 与窗口广播。 */
	void DispatchTagWindowOpened(const FGameplayTag& WindowTag);

	/** 聚合层：仅在某 WindowTag 最后一条目关闭时通知 ASC 与窗口广播。 */
	void DispatchTagWindowClosed(const FGameplayTag& WindowTag);

	/** 实例层：按 MontageInstanceId 精确通知连招/近战检测窗口开始，避免同 Tag 重叠时漏发新实例事件。 */
	void DispatchInstanceWindowOpened(const FActiveCombatWindowEntry& Entry);

	/** 实例层：按 MontageInstanceId 精确通知连招/近战检测窗口关闭，避免重叠实例互相误吞或漏关。 */
	void DispatchInstanceWindowClosed(const FActiveCombatWindowEntry& Entry, bool bAllowAttackRuntimeFallback);

	/** 当前所有活跃窗口条目列表（支持同 Tag 多重叠通知引用计数）。 */
	UPROPERTY(Transient)
	TArray<FActiveCombatWindowEntry> ActiveWindows;

	/** 缓存的宿主 ASC 弱引用。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> CachedASC;

	/** 缓存的宿主攻击运行时组件弱引用。 */
	TWeakObjectPtr<UEscapeAttackRuntimeComponent> CachedAttackRuntimeComp;

	/** 是否已完成宿主组件缓存。 */
	bool bOwnerComponentsCached = false;

	/** 当前递增的合成心跳检测纪元编号。 */
	uint64 CurrentHeartbeatEpoch = 1;

	/** 是否由 Arbiter 在每帧步进中显式调用 RefreshAndPruneWindows。 */
	bool bManagedByArbiter = false;
};

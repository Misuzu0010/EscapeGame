#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CombatTargetingComponent.generated.h"

class AAICharacter_1;
class APlayerController;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCombatTargetChanged, AActor*, NewTarget);

/**
 * 有限硬锁定组件。
 * 负责目标筛选、锁定切换和失效检测，不直接激活 Ability 或修改伤害。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UCombatTargetingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatTargetingComponent();

	/** 最大锁定距离，单位为 Unreal Units。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Targeting", meta = (ClampMin = "1.0", DisplayName = "最大锁定距离"))
	float MaxLockDistance = 2000.f;

	/** 同一屏幕中心距离档使用玩家到敌人的距离排序；以画面高度的比例表示每一档宽度。 */
	UPROPERTY(EditAnywhere, Category = "Combat|Targeting", meta = (ClampMin = "0.001", ClampMax = "0.25", DisplayName = "锁定中心优先档宽"))
	float ScreenCenterBandFraction = 0.04f;

	/** 锁定目标被遮挡后允许保留的宽限时间，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Targeting", meta = (ClampMin = "0.0", DisplayName = "遮挡宽限时长"))
	float OcclusionGraceDuration = 0.35f;

	/** 锁定目标变化事件。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Targeting", meta = (DisplayName = "锁定目标变化事件"))
	FOnCombatTargetChanged OnTargetChanged;

	/** 切换锁定状态；未锁定时选择画面内最佳目标。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting")
	void ToggleLock();

	/** 主动解除锁定。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting")
	void ClearLock();

	/** 按相对当前目标的左右方向切换。Direction 通常为 -1 或 1，第一版没有默认输入绑定。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting")
	void CycleTarget(float Direction);

	/** 获取当前锁定目标。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	AActor* GetCurrentTarget() const;

	/** 读取当前目标的镜头与 UI 共用锁定点；没有有效目标时返回 false。 */
	bool GetCurrentLockPoint(FVector& OutWorldPoint) const;

	/** 低频校验最近一次确认目标可见时为真；遮挡宽限中仅隐藏标记，不立即解除锁定。 */
	bool IsCurrentTargetVisible() const { return bCurrentTargetVisible; }

	/** 当前是否存在有效锁定目标。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	bool IsLocked() const { return CurrentTarget.IsValid(); }

	/** 将世界方向转换到锁定目标相对的前后左右坐标。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	FVector GetTargetRelativeDirection(const FVector& WorldDirection) const;

protected:
	/** 清理验证计时器和当前目标引用。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 不依赖视口的既有重击契约测试直接布置目标，不向运行时代码开放设置权限。 */
	friend class FEscapeGASEnemyContractTest;

	/** 从当前本地玩家画面内选取优先级最高的可见敌人。 */
	AAICharacter_1* FindBestInitialTarget() const;
	/** 在玩家周围查询 Pawn 碰撞并按敌人去重，不遍历全场景。 */
	TSet<AAICharacter_1*> GatherValidTargets() const;
	/** 获取当前以所属角色为第三人称视点的本地控制器。 */
	const APlayerController* GetViewingPlayer() const;
	/** 校验敌人的可锁定配置、存活标签和锁定距离。 */
	bool IsValidTarget(const AAICharacter_1* Candidate) const;
	/** 从实际镜头向锁定点检测遮挡，忽略玩家和被检查的敌人本身。 */
	bool IsTargetOccluded(const AAICharacter_1* Candidate, const FVector& ViewLocation, const FVector& LockPoint) const;
	/** 周期检查当前目标的存活、距离与持续遮挡状态。 */
	void ValidateCurrentTarget();
	/** 更新锁定目标、记录调试事件并广播变化。 */
	void SetCurrentTarget(AAICharacter_1* NewTarget);

	/** 当前锁定目标的弱引用；不会延长敌人生命周期。 */
	TWeakObjectPtr<AAICharacter_1> CurrentTarget;

	/** 最近一次锁定校验的可见性，区分隐藏标记和真正解锁。 */
	bool bCurrentTargetVisible = false;

	/** 目标上次未被遮挡时的世界时间，用于计算遮挡宽限。 */
	double LastVisibleTime = 0.0;

	/** 低频验证锁定目标的计时器。 */
	FTimerHandle ValidationTimerHandle;
};

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CombatTargetingComponent.generated.h"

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
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Targeting")
	float MaxLockDistance = 2000.f;

	/** 初次锁定允许的镜头夹角，单位为角度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Targeting", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxLockAngle = 70.f;

	/** 锁定目标被遮挡后允许保留的宽限时间，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Targeting", meta = (ClampMin = "0.0"))
	float OcclusionGraceDuration = 0.35f;

	/** 锁定目标变化事件。 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Targeting")
	FOnCombatTargetChanged OnTargetChanged;

	/** 切换锁定状态；未锁定时选择镜头方向最佳目标。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting")
	void ToggleLock();

	/** 主动解除锁定。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting")
	void ClearLock();

	/** 按屏幕左右方向切换到下一个有效目标。Direction 通常为 -1 或 1。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting")
	void CycleTarget(float Direction);

	/** 获取当前锁定目标。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	AActor* GetCurrentTarget() const { return CurrentTarget; }

	/** 当前是否存在有效锁定目标。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	bool IsLocked() const { return IsValid(CurrentTarget); }

	/** 将世界方向转换到锁定目标相对的前后左右坐标。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	FVector GetTargetRelativeDirection(const FVector& WorldDirection) const;

protected:
	/** 启动低频目标有效性检查。 */
	virtual void BeginPlay() override;
	/** 清理验证计时器和当前目标引用。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 根据镜头夹角、距离和遮挡选择初次锁定目标。 */
	AActor* FindBestInitialTarget() const;
	/** 收集世界中满足战斗目标基础条件的 Actor。 */
	TArray<AActor*> GatherValidTargets() const;
	/** 校验候选目标的接口、存活标签和锁定距离。 */
	bool IsValidTarget(AActor* Candidate) const;
	/** 使用 Visibility 射线判断候选目标是否被场景遮挡。 */
	bool IsTargetOccluded(AActor* Candidate) const;
	/** 周期检查当前目标的存活、距离与持续遮挡状态。 */
	void ValidateCurrentTarget();
	/** 更新锁定目标、记录调试事件并广播变化。 */
	void SetCurrentTarget(AActor* NewTarget);

	/** 当前锁定目标。 */
	UPROPERTY(Transient)
	TObjectPtr<AActor> CurrentTarget;

	/** 目标上次未被遮挡时的世界时间，用于计算遮挡宽限。 */
	float LastVisibleTime = 0.f;

	/** 低频验证锁定目标的计时器。 */
	FTimerHandle ValidationTimerHandle;
};

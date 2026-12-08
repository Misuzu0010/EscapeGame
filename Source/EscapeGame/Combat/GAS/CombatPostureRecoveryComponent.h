#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CombatPostureRecoveryComponent.generated.h"

class UEscapeAbilitySystemComponent;

/**
 * GAS Posture 延迟恢复组件。
 * 组件缓存宿主 ASC，使用 ApplyModToAttribute 无分配写回架势并在死亡/满值时立即停表。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UCombatPostureRecoveryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatPostureRecoveryComponent();

	/** 最近一次受到架势伤害后等待恢复的时间，单位为秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Posture", meta = (ClampMin = "0.0", DisplayName = "架势恢复延迟"))
	float RecoveryDelay = 2.0f;

	/** 恢复速度，单位为每秒架势点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Posture", meta = (ClampMin = "0.0", DisplayName = "每秒架势恢复"))
	float RecoveryRate = 25.0f;

	/** 通知组件目标刚受到架势伤害，刷新恢复延迟；目标死亡时立即停止全部恢复计时器。 */
	void NotifyPostureDamaged();

	/** 处决期间暂停计时器，恢复时继续剩余等待时间。 */
	void SetRecoveryPaused(bool bPaused);
	/** 按来源名称追加恢复暂停锁（与处决等其他来源互不覆盖，幂等安全）。 */
	void AddRecoveryPauseReason(FName Reason);
	/** 移除指定来源的恢复暂停锁；仅当全部暂停来源清空时恢复计时器。 */
	void RemoveRecoveryPauseReason(FName Reason);
	/** 主动清空全部架势恢复计时器（用于倒地起身回满架势等场景）。 */
	void ResetRecoveryTimers();
	/** 查询已有暂停状态，避免处决结束时解除其他来源的暂停。 */
	bool IsRecoveryPaused() const { return bRecoveryPaused || PauseReasons.Num() > 0; }

protected:
	/** 组件退出世界时清理恢复延迟和周期恢复计时器。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 延迟缓存并解析宿主项目 ASC，避免周期恢复重复遍历组件数组。 */
	UEscapeAbilitySystemComponent* ResolveOwnerASC();
	/** 清理全部架势恢复计时器。 */
	void ClearRecoveryTimers();
	/** 按当前聚合暂停状态同步暂停或恢复活跃计时器。 */
	void RefreshTimerPauseState();
	/** 延迟结束后启动固定频率的架势恢复。 */
	void BeginRecovery();
	/** 执行一次架势恢复步进，并在死亡、回满或不可恢复时立即停表。 */
	void RecoverPosture();

	/** 缓存的宿主项目 ASC 弱引用。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> CachedASC;

	/** 是否暂停架势恢复；新受击创建的计时器也遵守该状态。 */
	bool bRecoveryPaused = false;
	/** 命名暂停原因集合（如 KnockDown），避免与外部 SetRecoveryPaused 互相误解封。 */
	TSet<FName> PauseReasons;

	/** 从最近一次架势受击到允许恢复之间的延迟计时器。 */
	FTimerHandle RecoveryDelayTimerHandle;
	/** 架势恢复阶段的周期性更新计时器。 */
	FTimerHandle RecoveryTimerHandle;
};

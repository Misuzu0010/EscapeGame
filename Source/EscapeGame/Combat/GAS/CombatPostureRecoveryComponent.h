#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CombatPostureRecoveryComponent.generated.h"

/**
 * GAS Posture 延迟恢复组件。
 * 组件只负责恢复计时和数值回写，Posture 数据与失衡规则仍由 AttributeSet/Ability 管理。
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

	/** 通知组件目标刚受到架势伤害，刷新恢复延迟。 */
	void NotifyPostureDamaged();

	/** 处决期间暂停计时器，恢复时继续剩余等待时间。 */
	void SetRecoveryPaused(bool bPaused);
	/** 查询已有暂停状态，避免处决结束时解除其他来源的暂停。 */
	bool IsRecoveryPaused() const { return bRecoveryPaused; }

protected:
	/** 组件退出世界时清理恢复延迟和周期恢复计时器。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 是否暂停架势恢复；新受击创建的计时器也遵守该状态。 */
	bool bRecoveryPaused = false;

	/** 延迟结束后启动固定频率的架势恢复。 */
	void BeginRecovery();
	/** 执行一次架势恢复步进，并在回满或不可恢复时停止。 */
	void RecoverPosture();

	/** 从最近一次架势受击到允许恢复之间的延迟计时器。 */
	FTimerHandle RecoveryDelayTimerHandle;
	/** 架势恢复阶段的周期性更新计时器。 */
	FTimerHandle RecoveryTimerHandle;
};

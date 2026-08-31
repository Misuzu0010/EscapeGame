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
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Posture", meta = (ClampMin = "0.0"))
	float RecoveryDelay = 2.0f;

	/** 恢复速度，单位为每秒架势点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Posture", meta = (ClampMin = "0.0"))
	float RecoveryRate = 25.0f;

	/** 通知组件目标刚受到架势伤害，刷新恢复延迟。 */
	void NotifyPostureDamaged();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void BeginRecovery();
	void RecoverPosture();

	FTimerHandle RecoveryDelayTimerHandle;
	FTimerHandle RecoveryTimerHandle;
};

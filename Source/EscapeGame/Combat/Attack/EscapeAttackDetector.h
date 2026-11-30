#pragma once

#include "CoreMinimal.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "EscapeAttackDetector.generated.h"

/** 检测策略基类；每个攻击实例单独创建，具体几何算法在后续任务实现。 */
UCLASS(Abstract)
class ESCAPEGAME_API UEscapeAttackDetector : public UObject
{
	GENERATED_BODY()

public:
	/** 只能绑定一个有效攻击；接收者必须实现独立命中接收契约。 */
	bool StartDetection(UObject* InReceiver, const FEscapeAttackContext& InContext);
	/** 先失效接收入口，再通知实现清理，防止清理重入提交。 */
	void StopDetection();
	bool IsDetectionActive() const { return ActiveHandle.IsValid() && Receiver.IsValid(); }
	/** 持有组件在 PostPhysics 阶段驱动活动检测器采样。 */
	virtual void TickDetection(float DeltaSeconds) {}

protected:
	/** 具体策略启动采样或绑定碰撞；允许启动时同步提交首批候选。 */
	virtual bool OnDetectionStarted(const FEscapeAttackContext& Context) { return false; }
	/** 具体策略清理自身历史、计时器与碰撞委托。 */
	virtual void OnDetectionStopped() {}
	/** 仅提交几何结果；来源身份与句柄由基类填充，停止后直接拒绝。 */
	FEscapeAttackResult EmitCandidate(const FHitResult& Hit);

private:
	/** 接收者弱引用，检测器不持有角色或攻击组件。 */
	TWeakObjectPtr<UObject> Receiver;
	/** 当前绑定的攻击身份，停止后清空。 */
	FEscapeAttackHandle ActiveHandle;
};

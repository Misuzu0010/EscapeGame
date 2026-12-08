#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "BTTask_BossCombatStrafe.generated.h"

/**
 * Boss 招后对峙绕行任务：
 * 面向玩家锁定视点，以四向低速步态左右绕行并微调至理想对峙距离，营造魂系攻防呼吸感；
 * 一旦大脑触发读指令惩罚（HasReactiveCounter）或对峙倒计时归零，立即收尾交还进攻控制权。
 */
UCLASS()
class ESCAPEGAME_API UBTTask_BossCombatStrafe : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTask_BossCombatStrafe();

	/** 目标对象黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "目标对象键"))
	FBlackboardKeySelector TargetActorKey;

	/** 对峙期间朝向目标的平滑旋转速率（度/秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Strafe", meta = (ClampMin = "30.0", DisplayName = "对峙转向速率(度/秒)"))
	float StrafeFaceRateDegPerSec = 220.f;

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

protected:
	virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult) override;

private:
	/** 恢复对峙前移动组件朝向模式与速度，并清除焦点。 */
	void CleanupStrafe(UBehaviorTreeComponent& OwnerComp);

	/** 左右绕行方向符号（-1=左绕，+1=右绕）。 */
	float StrafeDirectionSign = 1.f;

	/** 缓存对峙前的移动配置以对称还原。 */
	bool bSavedMoveConfig = false;
	bool bSavedOrientRotationToMovement = true;
	bool bSavedUseControllerDesiredRotation = false;
	float SavedMaxWalkSpeed = 300.f;
};

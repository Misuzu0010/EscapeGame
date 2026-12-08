#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "BTService_BossTacticalEval.generated.h"

/**
 * Boss 战术感知同步服务：低频驱动 UBossTacticalBrainComponent::TickTacticalPerception，
 * 并将大脑的读指令反制、预选招式、对峙节奏与硬控状态投影到黑板，供极薄行为树装饰器即时响应。
 */
UCLASS()
class ESCAPEGAME_API UBTService_BossTacticalEval : public UBTService
{
	GENERATED_BODY()

public:
	UBTService_BossTacticalEval();

	/** 读取目标 Actor 的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "目标对象键"))
	FBlackboardKeySelector TargetActorKey;

	/** 写入目标距离的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "目标距离键"))
	FBlackboardKeySelector TargetDistanceKey;

	/** 写入目标相对正面绝对夹角（度）的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "目标夹角键"))
	FBlackboardKeySelector TargetAngleAbsKey;

	/** 写入“当前是否有已选招式”的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "是否有预选招式键"))
	FBlackboardKeySelector HasPlannedMoveKey;

	/** 写入“是否命中读指令紧急惩罚”的黑板键（高优分支装饰器监听此键可瞬间打断对峙走位）。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "是否触发读指令反制键"))
	FBlackboardKeySelector HasReactiveCounterKey;

	/** 写入“是否处于招后对峙绕行期”的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "是否对峙绕行键"))
	FBlackboardKeySelector ShouldStrafeKey;

	/** 写入“Boss 是否处于硬控/死亡/转阶段不可操作态”的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "是否硬控不可行动键"))
	FBlackboardKeySelector IsHardControlledKey;

	/** 写入“是否已进入 Boss 第三阶段”的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "是否第三阶段键"))
	FBlackboardKeySelector BossPhase3Key;

protected:
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};

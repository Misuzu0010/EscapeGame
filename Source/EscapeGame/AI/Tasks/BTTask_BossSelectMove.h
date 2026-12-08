#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "BTTask_BossSelectMove.generated.h"

/**
 * Boss 加权选招任务：调用 UBossTacticalBrainComponent::SelectNextMove 选定下一招，
 * 并将该招式空间门禁（最小/最大距离、最大允许半角）回写至黑板。
 */
UCLASS()
class ESCAPEGAME_API UBTTask_BossSelectMove : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTask_BossSelectMove();

	/** 目标对象黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "目标对象键"))
	FBlackboardKeySelector TargetActorKey;

	/** 写入是否有预选招式的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Boss|Blackboard", meta = (DisplayName = "是否有预选招式键"))
	FBlackboardKeySelector HasPlannedMoveKey;

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};

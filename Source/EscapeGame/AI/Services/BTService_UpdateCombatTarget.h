#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/Blackboard/BlackboardKeySelector.h"
#include "BTService_UpdateCombatTarget.generated.h"

/**
 * 低频更新 AI 战斗目标的 Behavior Tree Service。
 * Service 只维护目标和距离黑板值，不决定攻击或技能策略。
 */
UCLASS()
class ESCAPEGAME_API UBTService_UpdateCombatTarget : public UBTService
{
	GENERATED_BODY()

public:
	UBTService_UpdateCombatTarget();

	/** 写入目标 Actor 的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI")
	FBlackboardKeySelector TargetActorKey;

	/** 写入目标距离的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI")
	FBlackboardKeySelector TargetDistanceKey;

	/** 目标搜索最大距离，单位为 Unreal Units。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (ClampMin = "0.0"))
	float MaxTargetDistance = 3000.f;

protected:
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};

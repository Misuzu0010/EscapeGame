#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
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
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (DisplayName = "目标对象黑板键"))
	FBlackboardKeySelector TargetActorKey;

	/** 写入目标距离的黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (DisplayName = "目标距离黑板键"))
	FBlackboardKeySelector TargetDistanceKey;

	/** 目标搜索最大距离，单位为 Unreal Units。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (ClampMin = "0.0", DisplayName = "最大目标搜索距离"))
	float MaxTargetDistance = 3000.f;

protected:
	/** 按服务间隔搜索最近的有效玩家并更新目标与距离黑板键。 */
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};

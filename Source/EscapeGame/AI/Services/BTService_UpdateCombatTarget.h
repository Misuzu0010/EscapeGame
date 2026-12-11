#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "BTService_UpdateCombatTarget.generated.h"

class AAIController;
class UBlackboardComponent;

/**
 * 低频更新 AI 战斗目标的 Behavior Tree Service。
 * 坚持纯黑板状态写入者职责：维护目标、距离、归位态与归位原点黑板键，不直接发起 MoveToLocation。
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

	/** 可选：写入是否正处于超牵引半径脱战归位状态的 Bool 黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (DisplayName = "是否正在归位黑板键"))
	FBlackboardKeySelector IsReturningHomeKey;

	/** 可选：同步敌人归位原点世界坐标的 Vector 黑板键。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (DisplayName = "归位原点黑板键"))
	FBlackboardKeySelector HomeLocationKey;

	/** 归位判定到达半径（cm），进入此距离后清除 bIsReturningHome 恢复正常索敌。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (ClampMin = "50.0", DisplayName = "归位到达判定半径"))
	float ReturnHomeArrivalRadius = 250.0f;

	/** 目标搜索最大距离，单位为 Unreal Units（可被 AAICharacter_1::AggroRadiusOverride 覆盖）。 */
	UPROPERTY(EditAnywhere, Category = "Combat|AI", meta = (ClampMin = "0.0", DisplayName = "最大目标搜索距离"))
	float MaxTargetDistance = 3000.f;

	/** 供 TickNode 与无头自动化测试直接执行的纯黑板目标/脱战更新入口。 */
	void UpdateCombatTarget(AAIController* AIController, UBlackboardComponent* Blackboard);

protected:
	/** 按服务间隔搜索最近的有效玩家并更新目标与归位状态黑板键。 */
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};

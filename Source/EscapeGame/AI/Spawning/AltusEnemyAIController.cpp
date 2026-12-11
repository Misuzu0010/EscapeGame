#include "AI/Spawning/AltusEnemyAIController.h"

#include "BehaviorTree/BehaviorTree.h"

AAltusEnemyAIController::AAltusEnemyAIController()
{
	// 严格不挂载 UAIPerceptionComponent，由 UBTService_UpdateCombatTarget 唯一管理索敌与归位状态。
	PrimaryActorTick.bCanEverTick = false;
}

void AAltusEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (IsValid(BehaviorTreeAsset))
	{
		RunBehaviorTree(BehaviorTreeAsset);
	}
}

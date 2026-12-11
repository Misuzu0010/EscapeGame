#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "AltusEnemyAIController.generated.h"

class UBehaviorTree;

/**
 * 亚坛自由区敌人专用 AI 控制器基类。
 * 直接继承原生 AAIController 且不挂载 UAIPerceptionComponent，
 * 确保 TargetActor / bIsReturningHome / HomeLocation 唯一由 UBTService_UpdateCombatTarget 与受门禁保护的受击仇恨维护，
 * 杜绝旧感知事件覆写黑板打断 ReturnHome 归位分支。
 */
UCLASS()
class ESCAPEGAME_API AAltusEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	AAltusEnemyAIController();

	/** 占据敌人 Pawn 后自动运行的行为树资产（例如 BT_Altus_Katana）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI", meta = (DisplayName = "行为树资产"))
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset = nullptr;

protected:
	/** 接管目标 Pawn 时启动配置的行为树。 */
	virtual void OnPossess(APawn* InPawn) override;
};

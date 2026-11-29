#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GameplayTagContainer.h"
#include "BTTask_ActivateCombatAbility.generated.h"

/**
 * Behavior Tree 到 GAS 的能力激活任务。
 * 行为树决定使用哪个 Ability；Task 只完成标签查找和激活请求。
 */
UCLASS()
class ESCAPEGAME_API UBTTask_ActivateCombatAbility : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTask_ActivateCombatAbility();

	/** 要激活的 Ability 标签，例如 Ability.Combat.BossAttack。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AI", meta = (DisplayName = "能力标签"))
	FGameplayTag AbilityTag;

	/** 通过受控 Pawn 的 ASC 按 AbilityTag 发起一次激活请求。 */
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};

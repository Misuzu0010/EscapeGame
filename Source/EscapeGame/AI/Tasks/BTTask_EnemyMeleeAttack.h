#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GameplayAbilitySpecHandle.h"
#include "BTTask_EnemyMeleeAttack.generated.h"

class UAbilitySystemComponent;
class UEscapeEnemyMeleeAbility;
struct FAbilityEndedData;

/** 单次请求并等待同一能力结束；不在节点中实现伤害或攻击选择。 */
UCLASS(meta = (DisplayName = "小怪单次近战攻击"))
class ESCAPEGAME_API UBTTask_EnemyMeleeAttack : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTask_EnemyMeleeAttack();

	/** 与小怪 StartupAbilities 中完全一致的已授予能力类。 */
	UPROPERTY(EditAnywhere, Category = "Combat|Enemy", meta = (DisplayName = "攻击能力类"))
	TSubclassOf<UEscapeEnemyMeleeAbility> AttackAbilityClass;

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

protected:
	virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult) override;

private:
	/** 精确等待本次 Spec 的结束，不接收其他能力的结束通知。 */
	void HandleAbilityEnded(const FAbilityEndedData& EndedData);
	/** 先解绑再可选取消，防止 Abort 被同步结束回调反向完成。 */
	void ClearAbilityWait(bool bCancelAbility);

	/** 只有当前执行实例持有的 ASC；不延长 Pawn 生命周期。 */
	TWeakObjectPtr<UAbilitySystemComponent> WaitingASC;
	/** 等待结束的树组件，避免保存裸指针。 */
	TWeakObjectPtr<UBehaviorTreeComponent> WaitingTree;
	/** 本次激活的唯一 Spec 句柄。 */
	FGameplayAbilitySpecHandle WaitingAbilityHandle;
	/** 对称解绑 ASC 原生结束事件。 */
	FDelegateHandle AbilityEndedDelegateHandle;
	/** TryActivateAbility 内可能同步失败结束，此时不能调用 FinishLatentTask。 */
	bool bRequestingActivation = false;
	/** 激活请求栈内是否已经收到本次结束通知。 */
	bool bEndedDuringActivation = false;
	/** 同步结束是否属于取消，决定初次 ExecuteTask 的结果。 */
	bool bCancelledDuringActivation = false;
};

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "BTTask_ActivateCombatAbility.generated.h"

class UAbilitySystemComponent;
struct FAbilityEndedData;

/**
 * Behavior Tree 到 GAS/Arbiter 的能力激活任务。
 * 行为树决定使用哪个 Ability；Task 统一经 Arbiter 激活，并支持可选 Latent 等待能力结束与 AbortTask 取消。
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

	/** 开启后任务保持 InProgress 直至该能力自然结束或被取消，并在行为树打断时自动取消能力。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|AI", meta = (DisplayName = "等待能力执行结束"))
	bool bWaitForAbilityEnd = false;

	/** 通过受控 Pawn 的 Arbiter（兼容降级至 ASC）按 AbilityTag 发起激活请求。 */
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	/** 行为树中止本节点时解绑监听并取消正在等待的战斗能力。 */
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

protected:
	/** 任务收尾时确保清理全部 ASC 委托与等待状态。 */
	virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult) override;

private:
	/** 接收等待中能力的结束事件并结束 Latent 任务。 */
	void HandleAbilityEnded(const FAbilityEndedData& EndedData);
	/** 清理监听句柄并按需取消尚未结束的目标能力。 */
	void ClearAbilityWait(bool bCancelAbility);
	/** 根据 AbilityTag 查找对应已授予 Spec 句柄（优先已激活 Spec）。 */
	FGameplayAbilitySpecHandle ResolveTargetSpecHandle(const UAbilitySystemComponent* ASC) const;

	/** 当前等待的 ASC 弱引用。 */
	TWeakObjectPtr<UAbilitySystemComponent> WaitingASC;
	/** 当前等待的行为树组件弱引用。 */
	TWeakObjectPtr<UBehaviorTreeComponent> WaitingTree;
	/** 本次激活对应的目标能力句柄。 */
	FGameplayAbilitySpecHandle WaitingAbilityHandle;
	/** ASC OnAbilityEnded 委托句柄，用于对称解绑。 */
	FDelegateHandle AbilityEndedDelegateHandle;
	/** 激活调用栈内防重入标志，避免在 ExecuteTask 内错误调用 FinishLatentTask。 */
	bool bRequestingActivation = false;
	/** 激活调用栈内是否已同步收到该能力的结束通知。 */
	bool bEndedDuringActivation = false;
	/** 同步结束是否为取消结束。 */
	bool bCancelledDuringActivation = false;
};

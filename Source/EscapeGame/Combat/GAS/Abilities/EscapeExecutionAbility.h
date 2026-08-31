#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeExecutionAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;

/**
 * 对已失衡目标执行处决的 Ability。
 * 目标筛选由锁定/输入层提供，Ability 只负责资格、空间条件和结果提交。
 */
UCLASS()
class ESCAPEGAME_API UEscapeExecutionAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeExecutionAbility();

	/** 玩家处决动作 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution")
	TSoftObjectPtr<UAnimMontage> ExecutionMontage;

	/** 处决对目标造成的生命伤害。默认值足以结束普通敌人。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution")
	float ExecutionDamage = 10000.f;

	/** 处决允许的最大距离，单位为 Unreal Units。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution")
	float MaxExecutionDistance = 180.f;

	/** 处决允许的最大夹角，单位为角度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Execution", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxExecutionAngle = 70.f;

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 校验目标是否仍可处决且处于空间范围内。 */
	bool IsExecutionTargetValid(AActor* TargetActor) const;

	/** 从事件中读取目标；未提供目标时拒绝激活。 */
	AActor* ResolveExecutionTarget(const FGameplayEventData* TriggerEventData) const;

	void UnbindExecutionState();

	UFUNCTION()
	void HandleMontageCompleted();

	UFUNCTION()
	void HandleMontageBlendOut();

	UFUNCTION()
	void HandleMontageInterrupted();

	UFUNCTION()
	void HandleMontageCancelled();

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 本次处决锁定的目标，Ability 生命周期内保持引用。 */
	UPROPERTY()
	TObjectPtr<AActor> ExecutionTarget;
};

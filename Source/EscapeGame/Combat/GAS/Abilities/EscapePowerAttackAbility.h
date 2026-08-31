#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapePowerAttackAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;

/**
 * 第四段轻攻击命中后可激活的一次性重击/终结技。
 * 本阶段负责 Ready Tag 的校验、消费和动作生命周期，目标命中由后续战斗 Trace 提供。
 */
UCLASS()
class ESCAPEGAME_API UEscapePowerAttackAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapePowerAttackAbility();

	/** 重击 Montage，具体攻击窗口由动画 Notify 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack")
	TSoftObjectPtr<UAnimMontage> PowerAttackMontage;

	/** 重击基础生命伤害，交由后续 Trace/Effect 层使用。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack")
	float Damage = 60.f;

	/** 重击基础架势伤害，交由后续 Trace/Effect 层使用。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack")
	float PostureDamage = 35.f;

	/** 重击判定距离，单位为 Unreal Units。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (ClampMin = "0.0"))
	float TraceDistance = 120.f;

	/** 重击判定半径，单位为 Unreal Units。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|PowerAttack", meta = (ClampMin = "0.01"))
	float TraceRadius = 70.f;

	/** 判断玩家是否拥有一次性 PowerAttackReady 资格。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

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
	void UnbindCombatDelegates();

	UFUNCTION()
	void HandleMontageCompleted();

	UFUNCTION()
	void HandleMontageBlendOut();

	UFUNCTION()
	void HandleMontageInterrupted();

	UFUNCTION()
	void HandleMontageCancelled();

	UFUNCTION()
	void HandleCombatWindowBegin(FGameplayTag WindowTag);

	UFUNCTION()
	void HandleCombatWindowEnd(FGameplayTag WindowTag);

	UFUNCTION()
	void HandleCombatTraceRequested(FName DamageSourceBone);

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 当前是否处于重击攻击判定窗口。 */
	bool bAttackTraceWindowActive = false;
};

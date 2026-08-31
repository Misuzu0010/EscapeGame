#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeBossAttackAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;

/**
 * Boss 近战攻击 Ability。
 * Boss 行为树决定激活时机；该 Ability 只执行复用的 Montage 和攻击窗口。
 */
UCLASS()
class ESCAPEGAME_API UEscapeBossAttackAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeBossAttackAbility();

	/** Boss 复用的近战动作 Montage。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss")
	TSoftObjectPtr<UAnimMontage> AttackMontage;

	/** Boss 当前攻击生命伤害。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss")
	float Damage = 25.f;

	/** Boss 当前攻击架势伤害。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss")
	float PostureDamage = 15.f;

	/** 攻击动画播放速率。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.1"))
	float PlayRate = 1.f;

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
	void HandleCombatTraceRequested(FName DamageSourceBone);

	UFUNCTION()
	void HandleCombatWindowBegin(FGameplayTag WindowTag);

	UFUNCTION()
	void HandleCombatWindowEnd(FGameplayTag WindowTag);

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	bool bAttackTraceWindowActive = false;
};

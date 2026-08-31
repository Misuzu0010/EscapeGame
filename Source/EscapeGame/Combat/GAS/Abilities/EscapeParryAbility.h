#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeParryAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;

/**
 * 主动弹反 Ability。
 * 只有 Parry NotifyState 打开的窗口才接受弹反；成功后由目标受击流程传入攻击者并施加架势伤害。
 */
UCLASS()
class ESCAPEGAME_API UEscapeParryAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeParryAbility();

	/** 弹反动作 Montage，动画中应配置 Window.Combat.Parry。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Parry")
	TSoftObjectPtr<UAnimMontage> ParryMontage;

	/** 弹反成功对攻击者造成的架势伤害。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Parry")
	float ParryPostureDamage = 40.f;

	/** 由受击系统调用；只有当前处于 Parry 窗口时才会成功。 */
	bool NotifyParrySuccess(AActor* AttackerActor);

	/** 查询本次弹反是否已成功。 */
	bool WasParrySuccessful() const { return bParrySucceeded; }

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

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 当前是否处于动画定义的弹反窗口。 */
	bool bParryWindowActive = false;

	/** 当前这次弹反是否已成功命中攻击者。 */
	bool bParrySucceeded = false;
};

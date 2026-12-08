#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffectTypes.h"
#include "TimerManager.h"
#include "EscapeStunAbility.generated.h"

/**
 * GAS 被动独立眩晕能力。
 * 严格校验 Duration > 0 后施加 UEscapeStunEffect（唯一授予 State.Debuff.Stun，直接驱动 AnimBP::bIsStunned）。
 * 取消所有主动战斗能力及低优先级 HitReact，但被 KnockDown / Execution / Dead 阻断或抢占。
 */
UCLASS()
class ESCAPEGAME_API UEscapeStunAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeStunAbility();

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
	/** 眩晕持续时长到期回调。 */
	void OnStunDurationElapsed();

	/** 施加到自身的 UEscapeStunEffect 句柄；提前被取消时立刻移除，确保不残留 State.Debuff.Stun。 */
	FActiveGameplayEffectHandle ActiveStunEffectHandle;
	/** 眩晕到期计时器。 */
	FTimerHandle TimerHandle_Stun;
	/** 标记正常到期（区别于被高优控制/死亡抢占取消）。 */
	bool bFinishedNormally = false;
	/** 防 EndAbility 重入守卫。 */
	bool bIsEnding = false;
};

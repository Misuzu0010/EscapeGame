#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "EscapeDeathAbility.generated.h"

/**
 * GAS 被动死亡能力。
 * 作为全项目唯一的死亡停机与死亡标签（UEscapeDeadEffect -> Action.State.Dead）写入者，
 * 取消全部主动与被动能力、执行幂等移动停机（MOVE_None / StopMovementImmediately）并播放站立或倒地死亡蒙太奇。
 */
UCLASS()
class ESCAPEGAME_API UEscapeDeathAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeDeathAbility();

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

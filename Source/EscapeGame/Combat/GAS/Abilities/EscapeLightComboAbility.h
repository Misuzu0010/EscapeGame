#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeLightComboAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UCharacterAnimData;

/**
 * 玩家四段轻攻击 Ability。
 * 本阶段负责动作段管理、Montage 播放和窗口输入缓存；命中结果由后续 Trace/Effect 层回传。
 */
UCLASS()
class ESCAPEGAME_API UEscapeLightComboAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeLightComboAbility();

	/** 轻攻击动作数据，四段动作通过 CharacterAnimData 的 GameplayTag 查表。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Combo")
	TObjectPtr<UCharacterAnimData> CombatData;

	/** 向当前连招 Ability 提交一次轻攻击输入；窗口外会被短暂缓存。 */
	void QueueLightAttackInput();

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
	/** 播放指定连击段并绑定 Montage 生命周期回调。 */
	bool StartComboSegment(int32 SegmentIndex);

	/** 结束当前段并根据缓存输入决定是否进入下一段。 */
	void FinishComboSegment();

	/** 清理 ASC 窗口与 Trace 委托，避免 Ability 结束后残留回调。 */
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

	UFUNCTION()
	void HandleCombatHitResolved(FEscapeCombatHitResolvedData HitData);

	/** 当前连击段，范围为 0 到 3。 */
	int32 CurrentSegmentIndex = 0;

	/** Combo Window 内是否缓存了下一次轻攻击输入。 */
	bool bBufferedLightInput = false;

	/** 当前段是否处于 Combo Window。 */
	bool bComboWindowActive = false;

	/** 当前段实际播放的 Montage Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** PowerAttackReady 资格持续时间，单位为秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Combo", meta = (ClampMin = "0.0"))
	float PowerAttackReadyDuration = 5.f;

	/** 当前段已命中的目标，防止同一动作重复造成伤害。 */
	TSet<TObjectKey<AActor>> HitActorsThisAction;
};

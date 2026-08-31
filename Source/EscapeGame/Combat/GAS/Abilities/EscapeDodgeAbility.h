#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeDodgeAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;

/**
 * 玩家闪避 Ability。
 * Ability 持有闪避动作生命周期；无敌帧只由动画 DodgeIFrame 窗口控制。
 */
UCLASS()
class ESCAPEGAME_API UEscapeDodgeAbility : public UEscapeGameplayAbility
{
	GENERATED_BODY()

public:
	UEscapeDodgeAbility();

	/** 闪避动作 Montage，窗口 Notify 应配置 DodgeIFrame。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge")
	TSoftObjectPtr<UAnimMontage> DodgeMontage;

	/** 闪避消耗的耐力值。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge")
	float StaminaCost = 15.f;

	/** 闪避位移强度，沿最近移动输入方向应用。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Dodge")
	float DodgeLaunchStrength = 600.f;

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
	/** 清理 ASC 委托和无敌标签，保证 Ability 中断时也能恢复状态。 */
	void UnbindCombatDelegates();

	/** 根据玩家最后移动输入计算闪避方向。 */
	void ApplyDodgeMovement();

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

	/** 当前闪避 Montage Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 是否由当前 Ability 添加了无敌标签，避免误删其他系统的同名标签。 */
	bool bAddedInvincibleTag = false;
};

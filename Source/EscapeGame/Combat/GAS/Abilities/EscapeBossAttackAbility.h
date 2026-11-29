#pragma once

#include "CoreMinimal.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "Combat/EscapeCombatType.h"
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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "攻击蒙太奇"))
	TSoftObjectPtr<UAnimMontage> AttackMontage;

	/** Boss 动作倍率；基础攻击力统一来自 Boss 属性集。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "伤害倍率"))
	float DamageMultiplier = 1.f;

	/** Boss 当前攻击架势伤害。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "架势伤害"))
	float PostureDamage = 15.f;

	/** Boss 攻击显式提供的受击分档。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (DisplayName = "受击分档"))
	ECombatHitSize HitSize = ECombatHitSize::Normal;

	/** 攻击动画播放速率。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.1", DisplayName = "播放速率"))
	float PlayRate = 1.f;

	/** Boss 攻击判定的最大目标距离；为 0 时沿用当前 Blackboard 目标位置，不额外限制距离。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "检测距离"))
	float TraceDistance = 0.f;

	/** Boss 攻击 Sweep 的半径，单位为 Unreal Units。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", DisplayName = "检测半径"))
	float TraceRadius = 70.f;

	/** Boss 允许攻击目标处于前方的最大夹角；180 度表示不额外限制角度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Boss", meta = (ClampMin = "0.0", ClampMax = "180.0", DisplayName = "最大目标夹角"))
	float MaxTargetAngle = 180.f;

protected:
	/** 绑定动画判定事件并播放行为树选中的 Boss 攻击动作。 */
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 解绑动画判定事件并结束 Montage Task。 */
	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 解除当前 Ability 对 ASC 战斗窗口与 Trace 事件的绑定。 */
	void UnbindCombatDelegates();

	/** Montage 正常播放完成时结束 Ability。 */
	UFUNCTION()
	void HandleMontageCompleted();

	/** Montage 开始淡出回调；实际结束统一由完成或中断回调处理。 */
	UFUNCTION()
	void HandleMontageBlendOut();

	/** Montage 被其他动作打断时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage Task 被取消时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageCancelled();

	/** 响应攻击判定 Notify，命中行为树当前目标并提交伤害。 */
	UFUNCTION()
	void HandleCombatTraceRequested(FName DamageSourceBone);

	/** 在 AttackTrace 动画窗口开始时允许处理攻击判定。 */
	UFUNCTION()
	void HandleCombatWindowBegin(FGameplayTag WindowTag);

	/** 在 AttackTrace 动画窗口结束时关闭攻击判定。 */
	UFUNCTION()
	void HandleCombatWindowEnd(FGameplayTag WindowTag);

	/** 当前负责播放 Boss 攻击 Montage 的异步 Ability Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 当前动画是否处于允许响应攻击 Trace Notify 的窗口。 */
	bool bAttackTraceWindowActive = false;
};

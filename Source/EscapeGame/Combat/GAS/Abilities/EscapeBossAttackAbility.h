#pragma once

#include "CoreMinimal.h"
#include "Combat/Attack/EscapeAttackTypes.h"
#include "Combat/EscapeCombatType.h"
#include "Combat/GAS/EscapeGameplayAbility.h"
#include "EscapeBossAttackAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UEscapeAttackRuntimeComponent;

/**
 * Boss 近战攻击 Ability。
 * 接入仲裁器主状态与 BlendOut 同步，命中结算统一经 UEscapeAttackRuntimeComponent + FEscapeAttackHitResolver；
 * 保留 OnCombatTraceRequested 作为现有 Boss 蒙太奇的候选喂入器以兼容已落盘 .uasset。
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

	/** 预检 Boss 攻击前置条件（要求已配置有效 AttackMontage），避免空配置资产反复进入激活并同步自取消。 */
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		OUT FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	/** 收集 Boss 软引用攻击 Montage 供授予时异步预加载。 */
	virtual void GatherPreloadMontagePaths(TArray<FSoftObjectPath>& OutPaths) const override;

	/** 绑定动画判定事件、同步仲裁器并播放行为树选中的 Boss 攻击动作。 */
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 基类统一收尾钩子：解绑动画判定事件、关闭攻击实例并经 TaskOwnerEnded 停播 Montage。 */
	virtual void OnEscapeAbilityEnd(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

private:
	/** 解除当前 Ability 对 ASC 战斗窗口与 Trace 事件的绑定。 */
	void UnbindCombatDelegates();

	/** 结束当前窗口持有的 AttackRuntime 攻击实例。 */
	void EndActiveWindowAttack();

	/** 获取 Boss 持有的攻击运行时组件（若存在）。 */
	UEscapeAttackRuntimeComponent* GetBossAttackRuntime() const;

	/** Montage 正常播放完成时结束 Ability。 */
	UFUNCTION()
	void HandleMontageCompleted();

	/** Montage 开始淡出时通知仲裁器提前解锁后摇。 */
	UFUNCTION()
	void HandleMontageBlendOut();

	/** Montage 被其他动作打断时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageInterrupted();

	/** Montage Task 被取消时按取消状态结束 Ability。 */
	UFUNCTION()
	void HandleMontageCancelled();

	/** 响应现存 Boss 蒙太奇的 AN_CombatTrace，将命中候选喂入统一攻击运行时/HitResolver 结算管线。 */
	UFUNCTION()
	void HandleCombatTraceRequested(FName DamageSourceBone);

	/** 在 AttackTrace 动画窗口开始时开启判定窗口，不因无关窗口覆写状态。 */
	UFUNCTION()
	void HandleCombatWindowBegin(FGameplayTag WindowTag);

	/** 在 AttackTrace 动画窗口结束时关闭判定窗口并终结本段攻击实例。 */
	UFUNCTION()
	void HandleCombatWindowEnd(FGameplayTag WindowTag);

	/** 当前负责播放 Boss 攻击 Montage 的异步 Ability Task。 */
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	/** 当前攻击判定窗口对应的攻击运行时实例句柄（每个 AttackTrace 窗口独立去重，支持多段 Boss 招式）。 */
	FEscapeAttackHandle ActiveWindowAttackHandle;

	/** 当前已开启的判定窗口序号，作为 CreateAttack 的段号标记。 */
	int32 AttackWindowSegmentIndex = 0;

	/** 当前动画是否处于允许响应攻击 Trace Notify 的窗口。 */
	bool bAttackTraceWindowActive = false;
};
